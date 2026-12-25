#pragma once
#include "directory_v2.h"

#include <sddl.h>

#include <filesystem>

#include "platform/windows/service/named_pipe_deadline.h"

namespace crossdesk::directory::v2 {
using Handle = pipe_deadline_detail::Handle;
namespace fs = std::filesystem;

inline fs::path Image(HANDLE process) {
  std::wstring path(32768, 0);
  DWORD size = DWORD(path.size());
  Require(QueryFullProcessImageNameW(process, 0, path.data(), &size) != 0);
  path.resize(size);
  return path;
}
inline std::wstring Logon(HANDLE process) {
  Handle token;
  Require(OpenProcessToken(process, TOKEN_QUERY, &token.value) != 0);
  auto info = [&](TOKEN_INFORMATION_CLASS type) {
    DWORD size = 0;
    GetTokenInformation(token.value, type, nullptr, 0, &size);
    std::vector<BYTE> data(size);
    Require(size &&
            GetTokenInformation(token.value, type, data.data(), size, &size));
    return data;
  };
  auto level = info(TokenIntegrityLevel);
  auto sid = reinterpret_cast<TOKEN_MANDATORY_LABEL*>(level.data())->Label.Sid;
  auto integrity = *GetSidSubAuthority(sid, *GetSidSubAuthorityCount(sid) - 1);
  Require(integrity >= SECURITY_MANDATORY_MEDIUM_RID &&
          integrity < SECURITY_MANDATORY_HIGH_RID);
  auto data = info(TokenLogonSid);
  auto groups = reinterpret_cast<TOKEN_GROUPS*>(data.data());
  LPWSTR value = nullptr;
  Require(groups->GroupCount == 1 &&
          ConvertSidToStringSidW(groups->Groups[0].Sid, &value));
  std::wstring result(value);
  LocalFree(value);
  return result;
}
inline std::wstring PipeName(DWORD pid, const std::string& instance) {
  Require(pid && Id(instance));
  return L"\\\\.\\pipe\\CrossDesk.Directory.v2." + std::to_wstring(pid) + L"." +
         std::wstring(instance.begin(), instance.end());
}
inline void Peer(HANDLE process, ULONG pid, const fs::path& path) {
  DWORD own = 0, other = 0;
  Require(pid && GetProcessId(process) == pid &&
          WaitForSingleObject(process, 0) == WAIT_TIMEOUT &&
          ProcessIdToSessionId(GetCurrentProcessId(), &own) &&
          ProcessIdToSessionId(pid, &other) && own && own == other &&
          Logon(process) == Logon(GetCurrentProcess()) &&
          Image(process) == path);
}
}  // namespace crossdesk::directory::v2
