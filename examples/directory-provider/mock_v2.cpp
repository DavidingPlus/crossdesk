// Windows acceptance fixture. No networking or CrossDesk account credentials.
#include <conio.h>

#include <ctime>
#include <iostream>
#include <map>

#include "directory_peer.h"

using namespace crossdesk::directory::v2;
namespace {
const auto empty = Json::array();
const auto sandbox = "self/" + std::string(64, '0');
struct Account {
  std::string subject = Random();
  uint64_t revision = 1;
  Json groups = Json::array({Json::array({Random(), "研发 👩‍💻"})});
  Json rows = empty;
  Account() {
    #ifdef DIRECTORY_BUILD_B
    Add("000000001", "Studio B");
#else
    Add("000000001", "工作站 A");
#endif
    Add("000000002", "Laptop");
    Add("000000003", "测试设备");
    rows[0][5].push_back(groups[0][0]);
  }
  void Add(std::string id, std::string name) {
    rows.push_back(Json::array({Random(), sandbox, id, name, "windows", empty,
                                uint64_t(time(nullptr)), false}));
  }
};
struct Mock {
  Account accounts[2];
  int active = -1, next = 0;
  uint64_t epoch = 1;
  bool uncertain = false;
  bool conflict = false, restricted = false, revoked = false, syncing = false;
  std::map<std::string, std::pair<Json, Json>> receipts;
  std::string pending;
  int polls = 0;
  void Switch(int i) {
    ++epoch;
    active = i;
    pending.clear();
    revoked = restricted = syncing = false;
    std::cout << "Session changed\n" << std::flush;
  }
  void Key(int k) {
    if (k == 'q') ExitProcess(0);
    if (k == 'a' || k == 'b') Switch(k - 'a');
    if (k == 'r') {
      Switch(-1);
      revoked = true;
    }
    if (k == 'o') Switch(-1);
    if (active < 0) return;
    auto& a = accounts[active];
    if (k == 'u') uncertain = true;
    if (k == 'c') conflict = true;
    if (k == 's') syncing = !syncing;
    if (k == 'p') {
      restricted = !restricted;
      ++a.revision;
    }
    if (k == '+' && a.rows.size() < 128) {
      a.Add(std::to_string(100000000 + a.revision),
            "Desktop " + std::to_string(a.revision));
      ++a.revision;
    }
    if (k == '-' && !a.rows.empty()) {
      a.rows.erase(a.rows.end() - 1);
      ++a.revision;
    }
  }
  Json Read() {
    if (active < 0 || syncing)
      return {!pending.empty() ? "authorizing"
              : revoked   ? "revoked"
              : syncing ? "syncing"
                        : "signed_out",
              epoch,
              "",
              "",
              0,
              0,
              empty,
              empty,
              empty};
    auto& a = accounts[active];
    return {"ready",
            epoch,
            a.subject,
            active ? "B · Bob" : "A · 小林",
            a.revision,
            30000,
            restricted ? Keys{"read", "session"} : capabilities,
            a.groups,
            a.rows};
  }
  Json Reply(const std::string& code, Json data = Json::array()) {
    return Json::array({code, data});
  }
  Json Act(const Json& x) {
    Action(x);
    auto op = Str(x[0]), verb = Str(x[4]);
    auto& p = x[5];
    if (revoked || syncing || x[1] != epoch || x[2] != Read()[2])
      return Reply("unauthorized");
    if (auto it = receipts.find(op); it != receipts.end())
      return it->second.first == x ? it->second.second : Reply("invalid");
    if (verb == "login") {
      if (active >= 0 || !pending.empty()) return Reply("busy");
      pending = op;
      polls = 0;
      return Reply("accepted", {op});
    }
    if (active < 0) return Reply("unauthorized");
    if (verb == "logout") {
      Switch(-1);
      return Reply("ok", {op, 0});
    }
    if (restricted) return Reply("forbidden");
    auto& a = accounts[active];
    if (conflict) {
      conflict = false;
      ++a.revision;
    }
    if (x[3] != a.revision) return Reply("conflict");
    auto copy = a;
    auto& rows = copy.rows;
    auto& groups = copy.groups;
    auto find = [](Json& items, const Json& id) {
      return std::find_if(items.begin(), items.end(),
                          [&](auto& item) { return item[0] == id; });
    };
    if (verb == "enroll") {
      for (auto& r : rows)
        if (r[1] == p[0] && r[2] == p[1]) return Reply("already_exists");
      if (rows.size() == 128) return Reply("too_large");
      rows.push_back(Json::array({Random(), p[0], p[1], p[2], "windows", empty,
                                  uint64_t(time(nullptr)), false}));
    } else if (verb == "group.create" || verb == "group.rename") {
      for (auto& g : groups)
        if (g[1] == p.back()) return Reply("already_exists");
      if (verb == "group.create") {
        if (groups.size() == 64) return Reply("too_large");
        groups.push_back(Json::array({Random(), p[0]}));
      } else {
        auto it = find(groups, p[0]);
        if (it == groups.end()) return Reply("not_found");
        (*it)[1] = p[1];
      }
    } else if (verb == "group.delete") {
      auto it = find(groups, p[0]);
      if (it == groups.end()) return Reply("not_found");
      groups.erase(it);
      for (auto& r : rows) {
        auto ids = Set(r[5], true);
        ids.erase(Str(p[0]));
        r[5] = ids;
      }
    } else {
      auto it = find(rows, p[0]);
      if (it == rows.end()) return Reply("not_found");
      if (verb == "unbind")
        rows.erase(it);
      else if (verb == "rename")
        (*it)[3] = p[1];
      else {
        for (auto& id : p[1])
          if (find(groups, id) == groups.end()) return Reply("not_found");
        (*it)[5] = p[1];
      }
    }
    ++copy.revision;
    a = std::move(copy);
    auto result = Reply("ok", {op, a.revision});
    receipts.emplace(op, std::make_pair(x, result));
    if (uncertain) {
      uncertain = false;
      return Reply("unknown");
    }
    return result;
  }
  Json Call(const std::string& method, const Json& args) {
    if (method == "read" && args.empty()) return Reply("ok", Read());
    if (method == "act") return Act(args);
    if (method == "cancel" && Array(args, 1) && Id(Str(args[0]))) {
      if (args[0] != pending) return Reply("unknown");
      Switch(-1);
      return Reply("ok", args);
    }
    if (method == "result" && Array(args, 1) && Id(Str(args[0]))) {
      if (args[0] == pending) {
        if (++polls < 8) return Reply("pending", args);
        Switch(next);
        next ^= 1;
        return Reply("ok", {args[0], 0});
      }
      auto it = receipts.find(Str(args[0]));
      if (it != receipts.end() && it->second.first[1] == epoch &&
          it->second.first[2] == Read()[2])
        return it->second.second;
      return Reply("unknown");
    }
    return Reply("invalid");
  }
};
}  // namespace

#ifndef DIRECTORY_UNIT_TEST
int main(int argc, char** argv) try {
  Require(argc == 4 && std::string(argv[1]) == "--directory-test");
  DWORD pid = std::stoul(argv[2]);
  Handle host(
      OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | SYNCHRONIZE, FALSE, pid));
  Handle pipe(CreateFileW(
      PipeName(pid, argv[3]).c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr,
      OPEN_EXISTING, SECURITY_SQOS_PRESENT | SECURITY_IDENTIFICATION, nullptr));
  ULONG actual = 0;
  Require(GetNamedPipeServerProcessId(pipe.value, &actual) && actual == pid);
  auto path = Image(GetCurrentProcess()).parent_path();
  Peer(host.value, actual, path / L"crossdesk.exe");
  DWORD mode = PIPE_READMODE_MESSAGE;
  Require(SetNamedPipeHandleState(pipe.value, &mode, nullptr, nullptr) != 0);
#ifdef DIRECTORY_BUILD_B
  SetConsoleTitleW(L"CrossDesk | Directory v2 TEST B");
#else
  SetConsoleTitleW(L"CrossDesk | Directory v2 TEST A");
#endif
  std::cout
      << "TEST ONLY | a/b: account  o: sign out  +/-: add/remove\n"
         "u: uncertain write  p: permissions  c: conflict next write  s: sync  r: revoke  q: quit\n"
      << std::flush;
  Mock mock;
  std::string sid;
  for (uint64_t seq = 1; seq <= limit; ++seq) {
    char buffer[request_limit];
    DWORD size = 0;
    if (!ReadFile(pipe.value, buffer, sizeof buffer, &size, nullptr)) return 0;
    std::string wire(buffer, size);
    if (seq == 1) sid = Str(Parse(wire, request_limit).at(2));
    auto f = Frame(wire, request_limit, sid, seq);
    while (_kbhit()) mock.Key(_getch());
    Json response;
    if (seq == 1) {
      auto& hello = f[5];
      Require(f[4] == "hello" && Array(hello, 5) && hello[0] == 0 &&
              hello[1] == 0 && hello[2] == "test.crossdesk.mock" &&
              hello[3] == std::string(32, 'a') &&
              Set(hello[4]) == capabilities);
      response = mock.Reply("ok", {0, hello[2], hello[3], capabilities});
    } else
      response = mock.Call(Str(f[4]), f[5]);
    f[4] = response[0];
    f[5] = response[1];
    auto answer = f.dump();
    if (answer.size() > response_limit ||
        !WriteFile(pipe.value, answer.data(), DWORD(answer.size()), &size,
                   nullptr) ||
        size != answer.size())
      return 2;
  }
  return 0;
} catch (...) {
  return 1;
}
#endif
