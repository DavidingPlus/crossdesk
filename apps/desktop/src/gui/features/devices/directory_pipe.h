#pragma once

#include "directory_protocol.h"
#include "platform/windows/service/named_pipe_deadline.h"

#include <sddl.h>

namespace crossdesk::directory {

class Pipe {
  using Handle = pipe_deadline_detail::Handle;

  static std::wstring Logon(HANDLE process) {
    Handle token;
    if (!OpenProcessToken(process, TOKEN_QUERY, &token.value)) return {};
    DWORD size = 0;
    GetTokenInformation(token.value, TokenLogonSid, nullptr, 0, &size);
    std::vector<BYTE> buffer(size);
    if (!size || !GetTokenInformation(token.value, TokenLogonSid, buffer.data(), size, &size))
      return {};
    const auto groups = reinterpret_cast<const TOKEN_GROUPS*>(buffer.data());
    LPWSTR text = nullptr;
    if (groups->GroupCount != 1 || !ConvertSidToStringSidW(groups->Groups[0].Sid, &text)) return {};
    std::wstring result(text);
    LocalFree(text);
    return result;
  }

 public:
  explicit Pipe(std::wstring image) : image_(std::move(image)) {
    if (logon_.empty() || image_.empty()) return;
    const auto acl = L"D:P(A;;GA;;;" + logon_ + L")";
    PSECURITY_DESCRIPTOR descriptor = nullptr;
    if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(
            acl.c_str(), SDDL_REVISION_1, &descriptor, nullptr)) return;
    SECURITY_ATTRIBUTES security{sizeof(security), descriptor, FALSE};
    const auto name = L"\\\\.\\pipe\\CrossDesk.Directory.v1." + std::to_wstring(GetCurrentProcessId());
    pipe_.value = CreateNamedPipeW(name.c_str(), PIPE_ACCESS_DUPLEX | FILE_FLAG_FIRST_PIPE_INSTANCE,
        PIPE_TYPE_MESSAGE | PIPE_READMODE_MESSAGE | PIPE_NOWAIT | PIPE_REJECT_REMOTE_CLIENTS,
        1, 128, kFrameLimit + 1, 0, &security);
    LocalFree(descriptor);
  }

  bool Ready() const { return pipe_.value != INVALID_HANDLE_VALUE; }

  Current Poll() {
    if (!Ready()) return {};
    if (!peer_.value) {
      if (ConnectNamedPipe(pipe_.value, nullptr)) return {};
      const auto error = GetLastError();
      if (error == ERROR_PIPE_LISTENING) return {};
      if (error != ERROR_PIPE_CONNECTED || !Identify()) return Drop();
    }
    const auto now = GetTickCount64();
    if (WaitForSingleObject(peer_.value, 0) != WAIT_TIMEOUT ||
        (expires_ && now >= expires_)) return Drop();

    DWORD available = 0, count = 0;
    if (!PeekNamedPipe(pipe_.value, nullptr, 0, nullptr, &available, nullptr)) return Drop();
    if (available) {
      char frame[kFrameLimit];
      if (!pending_ || available > sizeof(frame) ||
          !ReadFile(pipe_.value, frame, sizeof(frame), &count, nullptr) || count != available)
        return Drop();
      auto next = Decode({frame, count}, pending_, current_);
      if (!next) return Drop();
      current_ = std::move(next);
      pending_ = 0;
      expires_ = now + 2000;
    }
    if (!pending_ && now >= query_at_) {
      // UI-thread sequence survives reconnects and window rebindings.
      static uint64_t sequence = 0;
      pending_ = ++sequence;
      const auto request = "CD1 " + std::to_string(pending_);
      if (!WriteFile(pipe_.value, request.data(), static_cast<DWORD>(request.size()),
                     &count, nullptr) || count != request.size()) return Drop();
      if (!expires_) expires_ = now + 2000;
      query_at_ = now + 250;
    }
    return current_;
  }

 private:
  bool Identify() {
    ULONG pid = 0;
    DWORD session = 0, own = 0;
    if (!GetNamedPipeClientProcessId(pipe_.value, &pid) ||
        !GetNamedPipeClientSessionId(pipe_.value, &session) ||
        !ProcessIdToSessionId(GetCurrentProcessId(), &own) || session != own) return false;
    peer_.value = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | SYNCHRONIZE, FALSE, pid);
    if (!peer_.value || Logon(peer_.value) != logon_) return false;
    std::wstring path(32768, L'\0');
    DWORD size = static_cast<DWORD>(path.size());
    return QueryFullProcessImageNameW(peer_.value, 0, path.data(), &size) &&
           image_ == std::wstring_view(path.data(), size);
  }

  Current Drop() {
    DisconnectNamedPipe(pipe_.value);
    // A disconnected instance must enter listening state before the next open.
    ConnectNamedPipe(pipe_.value, nullptr);
    if (peer_.value) CloseHandle(peer_.value);
    peer_.value = nullptr;
    pending_ = expires_ = query_at_ = 0;
    current_.reset();
    return {};
  }

  const std::wstring logon_ = Logon(GetCurrentProcess()), image_;
  Handle pipe_, peer_{nullptr};
  uint64_t pending_ = 0, expires_ = 0, query_at_ = 0;
  Current current_;
};

}  // namespace crossdesk::directory
