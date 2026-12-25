// Standalone Windows fixture. Run only against the offline test host.
#include <windows.h>

#include <nlohmann/json.hpp>

#include <charconv>
#include <iostream>
#include <string>
#include <string_view>

using Json = nlohmann::json;

static Json Snapshot(uint64_t request, uint64_t step) {
  const auto phase = step % 5;
  const bool second = phase == 4;
  Json rows = Json::array();
  rows.push_back({"012345678", second ? "B Laptop" : "A Work", "Office", "windows",
                  phase == 0 || second ? 1 : 0});
  if (!second) {
    rows.push_back({"234567890", "Home", "Home", "linux", 0});
    rows.push_back({"345678901", "Design", "Office", "macos", -1});
  }
  if (phase == 2) rows.push_back({"456789012", "Temporary", "Home", "windows", 1});
  return {1, request, "public", 1 + 2 * (step / 5) + second,
          second ? "Demo B" : "Demo A", second ? 1 : phase + 1, rows};
}

static int Serve(HANDLE pipe, DWORD host, bool once) {
  ULONG pid = 0;
  DWORD mode = PIPE_READMODE_MESSAGE;
  if (!GetNamedPipeServerProcessId(pipe, &pid) || pid != host ||
      !SetNamedPipeHandleState(pipe, &mode, nullptr, nullptr)) return 3;
  const auto start = GetTickCount64();
  uint64_t last = 0;
  for (;;) {
    char buffer[32];
    DWORD size = 0;
    if (!ReadFile(pipe, buffer, sizeof(buffer), &size, nullptr))
      return GetLastError() == ERROR_BROKEN_PIPE ? 0 : 4;
    const std::string_view query(buffer, size);
    if (!query.starts_with("CD1 ")) return 5;
    uint64_t request = 0;
    const auto [end, ec] = std::from_chars(buffer + 4, buffer + size, request);
    if (ec != std::errc{} || end != buffer + size || request <= last) return 5;
    last = request;
    const auto step = (GetTickCount64() - start) / 1500;
    if (once && step >= 5) return 0;
    const auto reply = Snapshot(request, step).dump();
    DWORD sent = 0;
    if (!WriteFile(pipe, reply.data(), static_cast<DWORD>(reply.size()), &sent, nullptr) ||
        sent != reply.size()) return 6;
  }
}

int main(int argc, char** argv) {
  if (argc < 2 || argc > 3 || (argc == 3 && std::string_view(argv[2]) != "--once")) {
    std::cerr << "usage: provider <offline-host-pid> [--once]\n";
    return 1;
  }
  DWORD host = 0;
  const auto end = argv[1] + std::char_traits<char>::length(argv[1]);
  const auto parsed = std::from_chars(argv[1], end, host);
  if (parsed.ec != std::errc{} || parsed.ptr != end || !host) return 1;
  const auto name = L"\\\\.\\pipe\\CrossDesk.Directory.v1." + std::to_wstring(host);
  HANDLE pipe = CreateFileW(name.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING,
                            SECURITY_SQOS_PRESENT | SECURITY_IDENTIFICATION, nullptr);
  if (pipe == INVALID_HANDLE_VALUE) return 2;
  const int result = Serve(pipe, host, argc == 3);
  CloseHandle(pipe);
  return result;
}
