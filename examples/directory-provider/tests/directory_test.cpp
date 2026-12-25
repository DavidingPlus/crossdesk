#ifdef NDEBUG
#error This test requires assertions
#endif
#include "features/devices/directory_pipe.h"

#include <cassert>
#include <iostream>
#include <process.h>

using namespace crossdesk::directory;
using Json = nlohmann::json;
using crossdesk::pipe_deadline_detail::Handle;

static void Protocol() {
  const Json a = {1, 1, "public", 1, "A", 3, {{"012345678", "Name", "Office", "windows", -1}}};
  const auto first = Decode(a.dump(), 1, {});
  assert(first && first->devices.at(0).id == "012345678");
  assert(Decode(a.dump(), 1, first) == first);
  assert(!Decode(a.dump(), 2, first));
  for (const auto& bad : {"", "[]", "[", "{\"connect\":true}", "[1,2] garbage"})
    assert(!Decode(bad, 1, first));
  assert(!Decode(std::string(6000, '[') + std::string(6000, ']'), 1, first));
  assert(!Decode(std::string(kFrameLimit + 1, ' '), 1, first));
  assert(!Decode(a.dump() + '\0', 1, first));
  auto reject = [&](Json m) { assert(!Decode(m.dump(), 1, first)); };
  for (const auto& field : std::vector<Json>{0, -1, 2, 1.0, "1", true}) {
    auto m = a;
    m[0] = field;
    reject(m);
  }
  auto m = a;
  m[2] = "other";
  reject(m);
  m = a;
  m.push_back("password");
  reject(m);
  m = a;
  m[4] = "B";
  reject(m);
  m[3] = 2;
  m[5] = 1;
  const auto second = Decode(m.dump(), 1, first);
  assert(second && second->account == "B" && !Decode(a.dump(), 1, second));
  m = a;
  m[5] = 2;
  reject(m);
  m[5] = 3;
  m[6][0][4] = 1;
  reject(m);
  m[5] = 4;
  assert(Decode(m.dump(), 1, first)->devices.at(0).presence == 1);
  for (const auto& id : {"lan-12345", "１２３４５６７８９", "12345678", "012345678:pass", "012 345 678"}) {
    auto bad = m;
    bad[6][0][0] = id;
    reject(bad);
  }
  for (const auto& value : std::vector<Json>{true, 1.0, 2, -2, UINT64_MAX}) {
    auto bad = m;
    bad[6][0][4] = value;
    reject(bad);
  }
  auto bad = m;
  bad[6][0].push_back("connect");
  reject(bad);
  bad = m;
  bad[6][0][1] = "foo\nbar";
  reject(bad);
  bad = m;
  bad[6].push_back(m[6][0]);
  reject(bad);
  m[6] = Json::array();
  assert(Decode(m.dump(), 1, first)->devices.empty());
  for (int i = 0; i < 65; ++i)
    m[6].push_back({std::to_string(100000000 + i), "X", "G", "linux", 0});
  reject(m);
  std::cout << "PASS protocol shape, limits, IDs, versions, account epoch, replay and fields\n";
}

static void Faults(const std::wstring& self) {
  Pipe host(self);
  assert(host.Ready() && !host.Poll());
  assert(!Pipe(self).Ready());
  const auto name = L"\\\\.\\pipe\\CrossDesk.Directory.v1." + std::to_wstring(GetCurrentProcessId());
  uint64_t last = 0;
  for (int fault = 0; fault < 5; ++fault) {
    Handle peer(CreateFileW(name.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING,
                            SECURITY_SQOS_PRESENT | SECURITY_IDENTIFICATION, nullptr));
    assert(peer.value != INVALID_HANDLE_VALUE);
    assert(!host.Poll());
    DWORD size = 0;
    assert(PeekNamedPipe(peer.value, nullptr, 0, nullptr, &size, nullptr) && size > 4);
    char query[32];
    assert(ReadFile(peer.value, query, sizeof(query), &size, nullptr));
    const auto seq = std::stoull(std::string(query + 4, size - 4));
    assert(seq > last);
    const Json frame = {1, fault == 1 ? last : seq, "public", 1, "A", 1, Json::array()};
    last = seq;
    const auto payload = fault == 2 ? std::string(kFrameLimit + 1, 'x') : frame.dump();
    if (fault == 2) {
      // A blocking oversized write must not hold up the test's reader.
      DWORD mode = PIPE_NOWAIT;
      assert(SetNamedPipeHandleState(peer.value, &mode, nullptr, nullptr));
    }
    assert(WriteFile(peer.value, payload.data(), static_cast<DWORD>(payload.size()), &size, nullptr));
    assert(size == payload.size());
    auto result = host.Poll();
    if (fault == 0 || fault >= 3) {
      assert(result && result->account == "A");
      if (fault == 0) Sleep(2100);
      else if (fault == 4) {
        CloseHandle(peer.value);
        peer.value = INVALID_HANDLE_VALUE;
      }
      else assert(WriteFile(peer.value, payload.data(), static_cast<DWORD>(payload.size()), &size, nullptr));
      assert(!host.Poll());
    } else {
      assert(!result);
    }
    std::cout << "fault=" << fault << " bytes=" << size << std::endl;
  }
  std::cout << "PASS first instance, timeout, old channel, oversized frame, unsolicited reply and live peer close\n";
}

static void Processes(const std::wstring& provider) {
  const auto pid = std::to_wstring(GetCurrentProcessId());
  auto start = [&] {
    return reinterpret_cast<HANDLE>(_wspawnl(_P_NOWAIT, provider.c_str(), L"provider",
                                              pid.c_str(), L"--once", nullptr));
  };
  {
    Pipe wrong(provider + L".other");
    Handle child(start());
    assert(child.value != INVALID_HANDLE_VALUE);
    for (int i = 0; i < 100 && WaitForSingleObject(child.value, 20) == WAIT_TIMEOUT; ++i)
      assert(!wrong.Poll());
    assert(WaitForSingleObject(child.value, 0) == WAIT_OBJECT_0);
    std::cout << "PASS unexpected executable rejected\n";
  }
  Pipe host(provider);
  assert(host.Ready() && !host.Poll());
  for (int run = 0; run < 3; ++run) {
    Handle child(start());
    assert(child.value != INVALID_HANDLE_VALUE);
    Current last;
    int changes = 0;
    const auto until = GetTickCount64() + 12000;
    while (GetTickCount64() < until && WaitForSingleObject(child.value, 20) == WAIT_TIMEOUT) {
      const auto next = host.Poll();
      if (!next || last == next) continue;
      ++changes;
      last = next;
      std::cout << "run=" << run << " " << next->account << " epoch=" << next->epoch
                << " revision=" << next->revision << " rows=" << next->devices.size()
                << " first=" << next->devices.at(0).presence << std::endl;
      assert(next->devices.at(0).presence == (changes == 1 || changes == 5));
      assert(next->devices.size() == (changes == 5 ? 1 : changes == 3 ? 4 : 3));
      if (run == 1) {
        assert(TerminateProcess(child.value, 37));
        break;
      }
    }
    DWORD code = 0;
    assert(WaitForSingleObject(child.value, 1000) == WAIT_OBJECT_0 &&
           GetExitCodeProcess(child.value, &code) && code == (run == 1 ? 37 : 0));
    assert(changes == (run == 1 ? 1 : 5) && !host.Poll());
    std::cout << "provider exit=" << code << " cleared\n";
  }
  std::cout << "PASS real provider updates, normal exit, killed child and reconnect\n";
}

int wmain(int argc, wchar_t** argv) {
  assert(argc == 2);
  Protocol();
  wchar_t self[32768];
  DWORD size = 32768;
  assert(QueryFullProcessImageNameW(GetCurrentProcess(), 0, self, &size));
  Faults(self);
  Processes(argv[1]);
}
