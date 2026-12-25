#pragma once
#include "directory_install.h"
#ifndef CROSSDESK_DIRECTORY_TEST_HASH
#include "common/private_file.h"
#endif
#include <map>
#include <mutex>
#include <thread>

namespace crossdesk::directory::v2 {
struct Transport {
  Handle pipe, process, event{CreateEventW(nullptr, TRUE, FALSE, nullptr)};
  HANDLE stop;
  std::string sid = Random();
  uint64_t sequence = 0;
  explicit Transport(HANDLE cancel) : stop(cancel) {}
  ~Transport() {
    if (pipe.value != INVALID_HANDLE_VALUE) {
      CloseHandle(pipe.value);
      pipe.value = INVALID_HANDLE_VALUE;
    }
    if (process.value != INVALID_HANDLE_VALUE &&
        WaitForSingleObject(process.value, 800) == WAIT_TIMEOUT) {
      TerminateProcess(process.value, ERROR_TIMEOUT);
      WaitForSingleObject(process.value, 500);
    }
  }
  void Wait(OVERLAPPED& io, ULONGLONG until, DWORD& bytes) {
    HANDLE wait[]{stop, process.value, event.value};
    if (WaitForMultipleObjects(3, wait, FALSE,
                               pipe_deadline_detail::Remaining(until)) !=
        WAIT_OBJECT_0 + 2) {
      CancelIoEx(pipe.value, &io);
      GetOverlappedResult(pipe.value, &io, &bytes, TRUE);
      throw std::runtime_error("pipe closed");
    }
    if (!GetOverlappedResult(pipe.value, &io, &bytes, FALSE)) {
      if (GetLastError() == ERROR_MORE_DATA) Require(false);
      throw std::runtime_error("transfer");
    }
  }
  void Open(const Installation& source) {
    auto instance = Random();
    auto pid = GetCurrentProcessId();
    auto name = PipeName(pid, instance);
    auto acl = L"D:P(A;;GA;;;" + Logon(GetCurrentProcess()) + L")";
    PSECURITY_DESCRIPTOR descriptor = nullptr;
    Require(event.value &&
            ConvertStringSecurityDescriptorToSecurityDescriptorW(
                acl.c_str(), SDDL_REVISION_1, &descriptor, nullptr));
    SECURITY_ATTRIBUTES security{sizeof(security), descriptor, FALSE};
    pipe.value = CreateNamedPipeW(
        name.c_str(),
        PIPE_ACCESS_DUPLEX | FILE_FLAG_FIRST_PIPE_INSTANCE |
            FILE_FLAG_OVERLAPPED,
        PIPE_TYPE_MESSAGE | PIPE_READMODE_MESSAGE | PIPE_REJECT_REMOTE_CLIENTS,
        1, request_limit, response_limit, 0, &security);
    LocalFree(descriptor);
    Require(pipe.value != INVALID_HANDLE_VALUE);
    Require(source == Discover());
    Handle image(CreateFileW(source.exe.c_str(), GENERIC_READ, FILE_SHARE_READ,
                             nullptr, OPEN_EXISTING,
                             FILE_FLAG_OPEN_REPARSE_POINT, nullptr));
    Require(FileHash(image.value) == source.hash);
    auto cmd = L"\"" + source.exe.wstring() +
               (source.test ? L"\" --directory-test " : L"\" --directory-v2 ") +
               std::to_wstring(pid) + L" " +
               std::wstring(instance.begin(), instance.end());
    wchar_t system[MAX_PATH]{};
    auto count = GetWindowsDirectoryW(system, MAX_PATH);
    Require(count && count < MAX_PATH);
    std::wstring env = std::wstring(L"SystemRoot=") + system;
    env.push_back(0);
    env += std::wstring(L"WINDIR=") + system;
    env.push_back(0);
    STARTUPINFOW si{};
    si.cb = sizeof si;
    PROCESS_INFORMATION pi{};
    Require(WaitForSingleObject(stop, 0) == WAIT_TIMEOUT);
    Require(
        CreateProcessW(
            source.exe.c_str(), cmd.data(), nullptr, nullptr, FALSE,
            CREATE_UNICODE_ENVIRONMENT | (source.test ? CREATE_NEW_CONSOLE : 0),
            env.data(), source.exe.parent_path().c_str(), &si, &pi) != 0);
    process.value = pi.hProcess;
    CloseHandle(pi.hThread);
    OVERLAPPED io{};
    io.hEvent = event.value;
    DWORD bytes = 0;
    if (!ConnectNamedPipe(pipe.value, &io)) {
      DWORD error = GetLastError();
      if (error == ERROR_IO_PENDING)
        Wait(io, GetTickCount64() + (source.test ? 10000 : 120000), bytes);
      else
        Require(error == ERROR_PIPE_CONNECTED);
    }
    ULONG peer = 0;
    Require(GetNamedPipeClientProcessId(pipe.value, &peer) != 0);
    Peer(process.value, peer, source.exe);
    Require(source == Discover());
  }
  Json Call(std::string method, Json args) {
    DWORD waiting = 0;
    if (!PeekNamedPipe(pipe.value, nullptr, 0, nullptr, &waiting, nullptr))
      throw std::runtime_error("closed");
    Require(!waiting && sequence < limit);
    auto wire = Json::array({2, 0, sid, ++sequence, method, args}).dump();
    Require(wire.size() <= request_limit);
    auto until = GetTickCount64() + 2000;
    for (bool send : {true, false}) {
      if (!send) wire.resize(response_limit);
      OVERLAPPED io{};
      ResetEvent(event.value);
      io.hEvent = event.value;
      DWORD count = 0;
      if (!(send ? WriteFile(pipe.value, wire.data(), DWORD(wire.size()),
                             &count, &io)
                 : ReadFile(pipe.value, wire.data(), DWORD(wire.size()), &count,
                            &io))) {
        if (GetLastError() == ERROR_MORE_DATA) Require(false);
        if (GetLastError() != ERROR_IO_PENDING) throw std::runtime_error("io");
        Wait(io, until, count);
      }
      Require(count && (!send || count == wire.size()));
      wire.resize(count);
    }
    return Frame(wire, response_limit, sid, sequence);
  }
};

struct State {
  Json data;
  Keys caps;
  uint64_t version = 0, expires = 0, invalidations = 0;
  int notice = 0;
  bool busy = false;
  std::string login;
  Json unresolved;
};
class Session {
 public:
  explicit Session(fs::path storage = {}) : storage_(std::move(storage)) {}
  ~Session() { Close(); }
  void Stop() { SetEvent(stop_.value); }
  void Close() {
    Stop();
    if (thread_.joinable()) thread_.join();
    std::lock_guard lock(mutex_);
    Clear(0);
  }
  void Start(Installation source) {
    Close();
    Require(stop_.value && ResetEvent(stop_.value));
    thread_ = std::thread([this, source] {
      try {
        Load(source);
        Run(source);
      } catch (...) {
        std::lock_guard lock(mutex_);
        Clear(374);
      }
    });
  }
  State Read() {
    std::lock_guard lock(mutex_);
    if (state_.expires && GetTickCount64() >= state_.expires) Clear(374);
    return state_;
  }
  bool Submit(uint64_t version, const std::string& verb, const Json& payload) {
    std::lock_guard lock(mutex_);
    auto& a = state_.data;
    if (version != state_.version) return false;
    if (verb == "cancel" && !state_.login.empty()) {
      auto op = state_.login;
      Clear(355);
      queued_ = Json::array({op, 0, "", 0, "cancel"});
      state_.busy = true;
      return true;
    }
    if (a.empty() ||
        GetTickCount64() >= state_.expires ||
        (state_.busy && verb != "logout") ||
        (verb != "result" && !state_.caps.count(Capability(verb))) ||
        (verb == "login" ? a[0] != "signed_out" : a[0] != "ready") ||
        (verb != "login" && verb != "logout" && verb != "result" &&
         !Set(a[6]).count(Capability(verb))))
      return false;
    if (verb == "result") {
      if (state_.unresolved.empty()) return false;
      queued_ = state_.unresolved;
      queued_[4] = "result";
      state_.busy = true;
      state_.notice = 355;
      return true;
    }
    if (!state_.unresolved.empty() && verb != "logout") return false;
    Json action = Json::array({Random(), a[1], a[2], a[4], verb, payload});
    Action(action);
    if (verb == "logout") Clear(355);
    state_.busy = true;
    if (verb == "login") state_.login = Str(action[0]);
    state_.notice = verb == "login" ? 380 : 355;
    queued_ = std::move(action);
    return true;
  }
  void Forget() {
    Close();
#ifndef CROSSDESK_DIRECTORY_TEST_HASH
    if (!storage_.empty()) fs::remove(storage_ / "pair.json");
#endif
    marks_.clear();
  }

 private:
  fs::path storage_;
  Json pairing_;
  void Load(const Installation& source) {
#ifndef CROSSDESK_DIRECTORY_TEST_HASH
    private_file::EnsureDirectory(storage_);
    if (fs::exists(storage_ / "pair.json")) {
      auto record = Json::parse(private_file::Read(storage_ / "pair.json"));
      Require(record.at("provider") == source.provider &&
              record.at("install") == source.install &&
              record.at("signer") == source.signer &&
              record.at("build") <= source.build &&
              (record.at("build") != source.build ||
               record.at("hash") == source.hash));
      marks_ = record.at("marks").get<decltype(marks_)>();
    }
    pairing_ = {{"provider", source.provider},
                {"install", source.install},
                {"signer", source.signer},
                {"build", source.build},
                {"hash", source.hash}};
#else
    (void)source;
#endif
  }
  void Save() {
#ifndef CROSSDESK_DIRECTORY_TEST_HASH
    pairing_["marks"] = marks_;
    auto text = pairing_.dump();
    Require(text.size() <= 65536);
    private_file::Write(storage_ / "pair.json", text);
#endif
  }
  Handle stop_{CreateEventW(nullptr, TRUE, FALSE, nullptr)};
  std::mutex mutex_;
  State state_;
  Json queued_;
  std::thread thread_;
  std::map<std::string, std::pair<uint64_t, std::string>> marks_;
  void Clear(int notice) {
    auto version = state_.version + 1;
    auto invalidations = state_.invalidations + 1;
    state_ = {};
    state_.invalidations = invalidations;
    state_.version = version;
    state_.notice = notice;
    queued_ = nullptr;
  }
  void Run(const Installation& source) {
    unsigned retries = 0;
    while (WaitForSingleObject(stop_.value, 0) == WAIT_TIMEOUT) {
      auto start = GetTickCount64();
      try {
        Transport t(stop_.value);
        t.Open(source);
        auto reply = t.Call(
            "hello", {0, 0, source.provider, source.install, source.caps});
        auto& h = reply[5];
        Require(reply[4] == "ok" && Array(h, 4) && !Number(h[0]) &&
                h[1] == source.provider && h[2] == source.install);
        Keys caps;
        for (auto& k : Set(h[3]))
          if (source.caps.count(k)) caps.insert(k);
        Require(caps.count("read") && caps.count("session"));
        Save();
        Serve(t, caps);
        return;
      } catch (const std::runtime_error&) {
        std::lock_guard lock(mutex_);
        Clear(state_.busy ? 328 : 374);
      } catch (...) {
        std::lock_guard lock(mutex_);
        Clear(332);
        return;
      }
      if (GetTickCount64() - start >= 60000) retries = 0;
      if (retries == 3 ||
          WaitForSingleObject(stop_.value, 1000u << retries++) != WAIT_TIMEOUT)
        return;
    }
  }
  void Serve(Transport& t, const Keys& caps) {
    uint64_t epoch = 0, next_read = 0, next_result = 0, deadline = 0;
    std::string subject;
    Json pending;
    int outcome = 0;
    bool authorized = false;
    uint64_t granted_epoch = 0;
    Json unresolved;
    while (WaitForSingleObject(stop_.value, 25) == WAIT_TIMEOUT) {
      auto now = GetTickCount64();
      if (WaitForSingleObject(t.process.value, 0) != WAIT_TIMEOUT)
        throw std::runtime_error("exit");
      Json action;
      {
        std::lock_guard lock(mutex_);
        if (queued_ != nullptr) {
          if (queued_[4] != "logout" && queued_[4] != "cancel" &&
              now >= state_.expires)
            Clear(374);
          else
            action.swap(queued_);
        }
      }
      if (!action.empty() && action[4] == "cancel") {
        authorized = false;
        pending = nullptr;
        auto reply = t.Call("cancel", Json::array({action[0]}));
        if (reply[4] != "ok" || reply[5] != Json::array({action[0]})) {
          std::lock_guard lock(mutex_);
          Clear(328);
          return;
        }
        action = nullptr;
        outcome = 378;
        next_read = 0;
      }
      if (!action.empty() ||
          (!pending.empty() && now >= next_result &&
           (now < next_read || pending[4] == "logout"))) {
        bool submit = !action.empty();
        if (submit) {
          pending = action;
          if (action[4] == "result") submit = false;
          if (action[4] == "logout") {
            authorized = false;
            unresolved = nullptr;
          }
          deadline = now + (action[4] == "login" ? 180000 : 15000);
        }
        if (now >= deadline)
          outcome = 328;
        else {
          auto f = submit ? t.Call("act", action)
                          : t.Call("result", Json::array({pending[0]}));
          auto code = Str(f[4]);
          auto& data = f[5];
          if (code == (submit ? "accepted" : "pending")) {
            Require(Array(data, 1) && data[0] == pending[0]);
            next_result = now + 500;
            continue;
          }
          if (code == "ok") {
            Require(Array(data, 2) && data[0] == pending[0]);
            auto committed = Number(data[1]);
            if (Capability(Str(pending[4])) == "session")
              Require(!committed);
            else {
              Require(committed > Number(pending[3]));
              auto& mark = marks_[Str(pending[2])];
              if (committed > mark.first) mark = {committed, {}};
              Save();
            }
            outcome = 372;
          } else {
            Require(data.empty() &&
                    Keys{"invalid", "forbidden", "unsupported", "not_found",
                         "already_exists", "conflict", "too_large",
                         "unauthorized", "revoked", "busy", "unavailable",
                         "unknown"}
                        .count(code));
            if (code == "revoked" || code == "unauthorized") {
              std::lock_guard lock(mutex_);
              Clear(368);
              return;
            }
            outcome = code == "conflict"  ? 367
                      : code == "unknown" ? 328
                      : code == "already_exists"
                          ? (pending[4] == "enroll" ? 349 : 376)
                          : 219;
          }
        }
        bool logout = pending[4] == "logout";
        if (pending[4] == "login") {
          authorized = outcome == 372;
          if (authorized) {
            granted_epoch = Number(pending[1]) + 1;
            outcome = 375;
          }
          if (outcome == 328) {
            std::lock_guard lock(mutex_);
            Clear(328);
            return;
          }
        } else if (!logout) {
          unresolved = outcome == 328 ? pending : Json();
          if (!unresolved.empty()) unresolved[5] = Json::array();
        }
        pending = nullptr;
        if (logout && outcome != 372) {
          std::lock_guard lock(mutex_);
          Clear(328);
          return;
        }
        if (logout) outcome = 379;
        next_read = 0;
      }
      if (now < next_read || (!pending.empty() && pending[4] == "logout")) continue;
      auto sent = GetTickCount64();
      auto f = t.Call("read", Json::array());
      if ((f[4] == "unauthorized" || f[4] == "revoked") && f[5].empty()) {
        std::lock_guard lock(mutex_);
        Clear(368);
        return;
      }
      Require(f[4] == "ok");
      auto& a = f[5];
      Snapshot(a);
      {
        std::lock_guard lock(mutex_);
        if (!queued_.empty() &&
            (queued_[4] == "logout" || queued_[4] == "cancel")) continue;
      }
      auto e = Number(a[1]);
      if (a[0] == "signed_out") authorized = false;
      if (a[0] == "ready") Require(authorized && e >= granted_epoch);
      if (a[0] == "revoked") {
        std::lock_guard lock(mutex_);
        Clear(368);
        return;
      }
      if (outcome == 375) Require(a[0] == "ready" || a[0] == "syncing");
      if (outcome == 379 || outcome == 378) Require(a[0] == "signed_out");
      if (a[0] == "authorizing")
        Require(!pending.empty() && pending[4] == "login");
      if (e == epoch && !subject.empty() && a[0] == "signed_out")
        Require(false);
      Require(e >= epoch);
      if (e != epoch) subject.clear();
      epoch = e;
      auto expires =
          sent + (std::min)(uint64_t(4000),
                            a[0] == "ready" ? Number(a[5]) : uint64_t(4000));
      Require(expires > GetTickCount64());
      if (a[0] == "ready") {
        Require(subject.empty() || subject == a[2]);
        subject = Str(a[2]);
        auto& mark = marks_[subject];
        auto rev = Number(a[4]);
        auto digest =
            Digest(Json::array({a[2], a[3], a[4], a[6], a[7], a[8]}).dump());
        Require(rev > mark.first ||
                (rev == mark.first &&
                 (mark.second.empty() || mark.second == digest)));
        if (mark.first != rev || mark.second != digest) {
          mark = {rev, digest};
          Save();
        }
      }
      if (!pending.empty() && pending[4] != "login" &&
          (pending[1] != a[1] || pending[2] != a[2])) {
        pending = nullptr;
        outcome = 328;
      }
      if (!unresolved.empty() &&
          (unresolved[1] != a[1] || unresolved[2] != a[2]))
        unresolved = nullptr;
      a[5] = 0;
      {
        std::lock_guard lock(mutex_);
        if (!queued_.empty()) {
          if (queued_[4] == "logout" || queued_[4] == "cancel") continue;
          if (a != state_.data) {
            queued_ = nullptr;
            outcome = 367;
          }
        }
        if (state_.expires && GetTickCount64() >= state_.expires) Clear(374);
        Require(expires > GetTickCount64());
        if (state_.data != a || outcome || sent >= state_.expires) {
          ++state_.version;
          if (state_.data != a) state_.notice = 0;
          state_.data = a;
          state_.caps = caps;
        }
        if (outcome) {
          state_.notice = outcome;
          outcome = 0;
        }
        state_.unresolved = unresolved;
        if (pending.empty() && queued_.empty()) state_.login.clear();
        if (!state_.login.empty()) state_.notice = 380;
        state_.busy = !pending.empty() || !queued_.empty();
        state_.expires = expires;
      }
      next_read = sent + 1000;
    }
  }
};
}  // namespace crossdesk::directory::v2
