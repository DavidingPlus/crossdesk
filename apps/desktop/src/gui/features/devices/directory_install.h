#pragma once
#include "directory_peer.h"

#include <aclapi.h>
#include <shlobj.h>
#include <softpub.h>
#include <wintrust.h>

#include <memory>

#include "common/filesystem_utf8.h"
#pragma comment(lib, "wintrust.lib")
#pragma comment(lib, "crypt32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "ole32.lib")

namespace crossdesk::directory::v2 {
struct Installation {
  std::string provider, install;
  fs::path exe;
  Keys caps;
  bool test = false;
  std::string signer, label, hash;
  uint64_t build = 0;
  bool operator==(const Installation&) const = default;
};

inline std::string FileHash(HANDLE file) {
  BY_HANDLE_FILE_INFORMATION info{};
  Require(GetFileInformationByHandle(file, &info) &&
          !(info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) &&
          !info.nFileSizeHigh && info.nFileSizeLow &&
          info.nFileSizeLow <= 128 * 1024 * 1024 && info.nNumberOfLinks == 1);
  std::string bytes(info.nFileSizeLow, 0);
  DWORD size = 0;
  Require(ReadFile(file, bytes.data(), info.nFileSizeLow, &size, nullptr) &&
          size == bytes.size());
  return Digest(bytes);
}
#ifndef CROSSDESK_DIRECTORY_TEST_HASH
inline std::string Signer(const fs::path& path) {
  WINTRUST_FILE_INFO file{};
  file.cbStruct = sizeof file;
  file.pcwszFilePath = path.c_str();
  WINTRUST_DATA trust{};
  trust.cbStruct = sizeof trust;
  trust.dwUIChoice = WTD_UI_NONE;
  trust.fdwRevocationChecks = WTD_REVOKE_WHOLECHAIN;
  trust.dwUnionChoice = WTD_CHOICE_FILE;
  trust.pFile = &file;
  trust.dwStateAction = WTD_STATEACTION_VERIFY;
  trust.dwProvFlags =
      WTD_REVOCATION_CHECK_CHAIN_EXCLUDE_ROOT | WTD_DISABLE_MD2_MD4;
  GUID policy = WINTRUST_ACTION_GENERIC_VERIFY_V2;
  LONG status = WinVerifyTrust(nullptr, &policy, &trust);
  BYTE digest[32]{};
  DWORD size = sizeof digest;
  auto* data = WTHelperProvDataFromStateData(trust.hWVTStateData);
  auto* signer =
      data ? WTHelperGetProvSignerFromChain(data, 0, FALSE, 0) : nullptr;
  auto* cert = signer ? WTHelperGetProvCertFromChain(signer, 0) : nullptr;
  bool valid =
      status == ERROR_SUCCESS && cert && cert->pCert &&
      CryptHashPublicKeyInfo(0, CALG_SHA_256, 0, X509_ASN_ENCODING,
                             &cert->pCert->pCertInfo->SubjectPublicKeyInfo,
                             digest, &size);
  trust.dwStateAction = WTD_STATEACTION_CLOSE;
  WinVerifyTrust(nullptr, &policy, &trust);
  Require(valid && size == sizeof digest);
  return Hex(digest, size);
}

// Reject user-controlled parents and nonstandard ACLs, even for a signed
// executable.
inline void ProtectedPath(const fs::path& path) {
  DWORD attr = GetFileAttributesW(path.c_str());
  Require(attr != INVALID_FILE_ATTRIBUTES &&
          !(attr & FILE_ATTRIBUTE_REPARSE_POINT));
  PACL acl = nullptr;
  PSID owner = nullptr;
  PSECURITY_DESCRIPTOR raw = nullptr;
  Require(GetNamedSecurityInfoW(
              path.c_str(), SE_FILE_OBJECT,
              OWNER_SECURITY_INFORMATION | DACL_SECURITY_INFORMATION, &owner,
              nullptr, &acl, nullptr, &raw) == ERROR_SUCCESS);
  std::unique_ptr<void, decltype(&LocalFree)> descriptor(raw, LocalFree);
  auto trusted = [](PSID sid) {
    if (IsWellKnownSid(sid, WinLocalSystemSid) ||
        IsWellKnownSid(sid, WinBuiltinAdministratorsSid))
      return true;
    LPWSTR value = nullptr;
    Require(ConvertSidToStringSidW(sid, &value) != 0);
    bool installer =
        std::wstring_view(value) ==
        L"S-1-5-80-956008885-3418522649-1831038044-1853292631-2271478464";
    LocalFree(value);
    return installer;
  };
  Require(owner && trusted(owner) && acl && IsValidAcl(acl));
  for (DWORD i = 0; i < acl->AceCount; ++i) {
    void* ace = nullptr;
    Require(GetAce(acl, i, &ace) != 0);
    auto* allow = static_cast<ACCESS_ALLOWED_ACE*>(ace);
    if (allow->Header.AceFlags & INHERIT_ONLY_ACE ||
        allow->Header.AceType == ACCESS_DENIED_ACE_TYPE)
      continue;
    Require(allow->Header.AceType == ACCESS_ALLOWED_ACE_TYPE);
    if (allow->Mask &
        (GENERIC_ALL | GENERIC_WRITE | DELETE | WRITE_DAC | WRITE_OWNER |
         FILE_WRITE_DATA | FILE_APPEND_DATA | FILE_WRITE_ATTRIBUTES |
         FILE_WRITE_EA | FILE_DELETE_CHILD))
      Require(trusted(&allow->SidStart));
  }
}
inline std::wstring Field(HKEY root, const wchar_t* key, const wchar_t* field) {
  wchar_t data[1024]{};
  DWORD size = sizeof data;
  Require(RegGetValueW(root, key, field, RRF_RT_REG_SZ, nullptr, data, &size) ==
              ERROR_SUCCESS &&
          size == (wcslen(data) + 1) * sizeof(wchar_t));
  return data;
}
inline Installation Candidate(HKEY root, const wchar_t* key) {
  Installation item;
  item.provider = PathToUtf8(key);
  auto& id = item.provider;
  Require(!id.empty() && id.size() <= 64 &&
          id.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789.-") ==
              id.npos &&
          id.front() != '.' && id.back() != '.' && id.find("..") == id.npos);
  item.install = PathToUtf8(Field(root, key, L"InstallId"));
  Require(Id(item.install));
  item.exe = Field(root, key, L"Executable");
  PWSTR base = nullptr;
  Require(SUCCEEDED(
      SHGetKnownFolderPath(FOLDERID_ProgramFiles, 0, nullptr, &base)));
  fs::path program(base);
  CoTaskMemFree(base);
  auto folder = program / L"CrossDesk Directory Providers" / key;
  Require(GetDriveTypeW(program.root_path().c_str()) == DRIVE_FIXED &&
          item.exe.parent_path().parent_path() == folder &&
          item.exe.filename() == L"provider.exe");
  auto version = item.exe.parent_path().filename().wstring();
  Require(!version.empty() && version.size() <= 16 &&
          version.find_first_not_of(L"0123456789") == version.npos);
  for (auto path = item.exe; path != program.root_path();
       path = path.parent_path())
    ProtectedPath(path);
  Handle image(CreateFileW(item.exe.c_str(), GENERIC_READ, FILE_SHARE_READ,
                           nullptr, OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT,
                           nullptr));
  item.hash = FileHash(image.value);
  item.signer = Signer(item.exe);
  HMODULE module = LoadLibraryExW(
      item.exe.c_str(), nullptr,
      LOAD_LIBRARY_AS_DATAFILE_EXCLUSIVE | LOAD_LIBRARY_AS_IMAGE_RESOURCE);
  Require(module != nullptr);
  std::unique_ptr<std::remove_pointer_t<HMODULE>, decltype(&FreeLibrary)>
      release(module, FreeLibrary);
  auto res = FindResourceW(module, MAKEINTRESOURCEW(201), MAKEINTRESOURCEW(10));
  Require(res != nullptr);
  auto size = SizeofResource(module, res);
  Require(size && size <= 8192);
  auto ptr = LockResource(LoadResource(module, res));
  Require(ptr != nullptr);
  auto manifest = Parse(std::string(static_cast<char*>(ptr), size), 8192);
  Require(Array(manifest, 7) && Number(manifest[0]) == 1 && manifest[1] == id &&
          Name(Str(manifest[2]), 128) == manifest[2] && Number(manifest[3]) &&
          Number(manifest[4]) == 2 && !Number(manifest[5]));
  item.build = Number(manifest[3]);
  Require(std::to_wstring(item.build) == version);
  item.label = Str(manifest[2]);
  item.caps = Set(manifest[6]);
  Require(item.caps.count("read") != 0);
  return item;
}
#endif
inline Installation Discover() {
#ifdef CROSSDESK_DIRECTORY_TEST_HASH
  auto exe = Image(GetCurrentProcess()).parent_path() / L"mock_v2.exe";
  if (!fs::is_regular_file(exe)) return {};
  Handle image(CreateFileW(exe.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                           OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT, nullptr));
  auto hash = FileHash(image.value);
  Handle signature(CreateFileW((exe.wstring() + L".sig").c_str(), GENERIC_READ,
                               FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                               FILE_FLAG_OPEN_REPARSE_POINT, nullptr));
  // Test-only RSA-2048 public blob, one build digit and detached signature.
  BYTE bytes[541]{};
  DWORD n = 0;
  Require(ReadFile(signature.value, bytes, sizeof bytes, &n, nullptr) &&
          n == 540 && bytes[283] >= '1' && bytes[283] <= '9');
  auto pin = Digest(std::string(reinterpret_cast<char*>(bytes), 283));
  Require(pin == CROSSDESK_DIRECTORY_TEST_HASH);
  auto build = uint64_t(bytes[283] - '0');
  auto digest = DigestBytes(std::to_string(build) + ":" + hash);
  BCRYPT_ALG_HANDLE alg{};
  BCRYPT_KEY_HANDLE key{};
  Require(BCryptOpenAlgorithmProvider(&alg, BCRYPT_RSA_ALGORITHM, nullptr, 0) == 0);
  BCRYPT_PKCS1_PADDING_INFO padding{BCRYPT_SHA256_ALGORITHM};
  bool ok = BCryptImportKeyPair(alg, nullptr, BCRYPT_RSAPUBLIC_BLOB, &key,
                                bytes, 283, 0) == 0 &&
            BCryptVerifySignature(key, &padding, (PUCHAR)digest.data(), 32,
                                  bytes + 284, 256, BCRYPT_PAD_PKCS1) == 0;
  if (key) BCryptDestroyKey(key);
  BCryptCloseAlgorithmProvider(alg, 0);
  Require(ok);
  return {"test.crossdesk.mock", std::string(32, 'a'), exe, capabilities,
          true, pin, "CrossDesk TEST", hash, build};
#else
  HKEY root = nullptr;
  if (RegOpenKeyExW(HKEY_LOCAL_MACHINE,
                    L"Software\\CrossDesk\\DirectoryProviders", 0,
                    KEY_READ | KEY_WOW64_64KEY, &root) == ERROR_SUCCESS) {
    std::unique_ptr<std::remove_pointer_t<HKEY>, decltype(&RegCloseKey)> close(
        root, RegCloseKey);
    Installation selected;
    for (DWORD i = 0; i < 16; ++i) {
      wchar_t key[65]{};
      DWORD n = 65;
      auto rc =
          RegEnumKeyExW(root, i, key, &n, nullptr, nullptr, nullptr, nullptr);
      if (rc == ERROR_NO_MORE_ITEMS) break;
      if (rc != ERROR_SUCCESS) continue;
      Installation item;
      try {
        item = Candidate(root, key);
      } catch (...) {
        continue;
      }
      if (!selected.exe.empty()) return {};
      selected = item;
    }
    if (!selected.exe.empty()) Signer(Image(GetCurrentProcess()));
    return selected;
  }
#endif
  return {};
}
}  // namespace crossdesk::directory::v2
