#include "directory_session.h"

#include <tlhelp32.h>

#include <cassert>
#include <iostream>
#include <fstream>

using namespace crossdesk::directory::v2;

int main(int argc, char** argv) {
  auto reject = [](auto fn) {
    try {
      fn();
    } catch (...) {
      return;
    }
    std::abort();
  };
  assert(Name("e\xcc\x81", 96) == "é");
  assert(Name("研发👩‍💻", 96) == "研发👩‍💻");
  for (auto bad :
       {"", " x", "x ", "\xed\xa0\x80", "a\u202e", "​", "\n", "\xc0\xaf"})
    reject([&] { Name(bad, 96); });
  for (auto wire : {"CD1 2", "[{}]", "[1.0]", "[null]", "[-1]", "[-0]",
                    "[[[[[[[]]]]]]]", "[9007199254740992]", "[]x"})
    reject([&] { Parse(wire, 8192); });
  auto sid = Random();
  reject([&] { Frame("[2,0,\"" + sid + "\",2,\"ok\",[]]", 8192, sid, 1); });
  Require(argc == 2);
  auto vectors = Json::parse(std::ifstream(argv[1]));
  auto decode = [&](const Json& f, uint64_t seq) {
    return Frame(f.dump(), response_limit, std::string(32, '1'), seq);
  };
  Snapshot(decode(vectors.at("ready"), 2)[5]);
  Snapshot(decode(vectors.at("revoked"), 5)[5]);
  Action(decode(vectors.at("act"), 3)[5]);
  for (auto& f : vectors.at("reject"))
    reject([&] { Snapshot(decode(f, 2)[5]); });
  std::cout << "PASS JSON vectors" << std::endl;
  auto source = Discover();
  assert(source.test);
  Session session;
  session.Start(source);
  auto wait = [&](auto predicate) {
    for (int i = 0; i < 240; ++i) {
      auto state = session.Read();
      if (predicate(state)) return state;
      Sleep(25);
    }
    std::cerr << "timeout, notice=" << session.Read().notice << std::endl;
    std::abort();
  };
  auto s = wait(
      [](auto& x) { return !x.data.empty() && x.data[0] == "signed_out"; });
  auto act = [&](std::string verb, Json p = {}) {
    auto old = s.version;
    if (p.is_null()) p = Json::array();
    assert(session.Submit(old, verb, p));
    s = wait([&](auto& x) {
      return !x.busy && x.version != old && !x.data.empty();
    });
    assert(!session.Submit(old, verb, p));
    std::cout << verb << " " << s.notice << std::endl;
  };
  assert(session.Submit(s.version, "login", Json::array()));
  s = wait([](auto& x) { return !x.data.empty() && x.data[0] == "authorizing"; });
  assert(session.Submit(s.version, "cancel", Json::array()));
  s = wait([](auto& x) { return !x.data.empty() && x.data[0] == "signed_out" && x.notice == 378; });
  assert(!session.Submit(s.version, "result", Json::array()));
  std::cout << "PASS cancel and signed_out" << std::endl;
  act("login");
  auto a = s.data;
  assert(a[0] == "ready");
  a[5] = 1000u;
  Snapshot(a);
  auto invalid = a;
  invalid[8].push_back(a[8][0]);
  reject([&] { Snapshot(invalid); });
  invalid = a;
  invalid[8][0].push_back(true);
  reject([&] { Snapshot(invalid); });
  auto scope = "public/" + Digest("example.org:443/");
  act("enroll", {scope, "000000001", "测试机"});
  assert(s.data[8].size() == 4);
  auto rid = s.data[8].back()[0];
  act("rename", {rid, "新名称"});
  act("group.create", {"分组"});
  auto gid = s.data[7].back()[0];
  act("group.rename", {gid, "A"});
  act("group.set", {rid, Json::array({gid})});
  assert(s.data[8].back()[5][0] == gid);
  act("group.delete", Json::array({gid}));
  assert(s.data[8].back()[5].empty());
  act("unbind", Json::array({rid}));
  act("logout");
  act("login");
  assert(s.data[2] != a[2] && s.data[8].size() == 3);
  // Only terminate this test harness's own child with the pinned fixture path.
  Handle snapshot(CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0));
  PROCESSENTRY32W entry{};
  entry.dwSize = sizeof entry;
  bool killed = false;
  for (BOOL more = Process32FirstW(snapshot.value, &entry); more;
       more = Process32NextW(snapshot.value, &entry)) {
    if (entry.th32ParentProcessID != GetCurrentProcessId()) continue;
    Handle child(
        OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | PROCESS_TERMINATE,
                    FALSE, entry.th32ProcessID));
    if (child.value && Image(child.value) == source.exe) {
      killed = TerminateProcess(child.value, 7) != 0;
      break;
    }
  }
  assert(killed);
  wait([](auto& x) { return x.data.empty(); });
  wait([](auto& x) { return !x.data.empty() && x.data[0] == "signed_out"; });
  std::cout << "PASS crash and reconnect" << std::endl;
  session.Close();
  Session restarted;
  restarted.Start(source);
  Sleep(1500);
  auto fresh = restarted.Read();
  assert(!fresh.data.empty() && fresh.data[0] == "signed_out");
  restarted.Close();
  std::cout << "PASS fresh session" << std::endl;
  assert(session.Read().data.empty());
  std::cout << "PASS\n";
}
