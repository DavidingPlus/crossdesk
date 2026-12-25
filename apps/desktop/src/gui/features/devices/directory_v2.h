#pragma once
#include <windows.h>

#include <bcrypt.h>

#include <algorithm>
#include <nlohmann/json.hpp>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

#pragma comment(lib, "bcrypt.lib")
#pragma comment(lib, "normaliz.lib")

namespace crossdesk::directory::v2 {
using Json = nlohmann::json;
using Keys = std::set<std::string>;
constexpr uint64_t limit = 9007199254740991ULL;
constexpr DWORD request_limit = 8192, response_limit = 262144;
inline const Keys capabilities{"read",   "session", "enroll",
                               "rename", "groups",  "unbind"};

inline void Require(bool ok) {
  if (!ok) throw std::invalid_argument("directory protocol");
}
inline std::string Hex(const BYTE* bytes, size_t size) {
  std::string result;
  for (size_t i = 0; i < size; ++i) {
    constexpr char digits[] = "0123456789abcdef";
    result += digits[bytes[i] >> 4];
    result += digits[bytes[i] & 15];
  }
  return result;
}
inline std::string Random() {
  BYTE bytes[16];
  Require(BCryptGenRandom(nullptr, bytes, sizeof bytes,
                          BCRYPT_USE_SYSTEM_PREFERRED_RNG) == 0);
  return Hex(bytes, sizeof bytes);
}
inline std::string DigestBytes(const std::string& text) {
  BCRYPT_ALG_HANDLE alg{};
  BYTE bytes[32];
  Require(BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr,
                                      0) == 0);
  auto rc = BCryptHash(alg, nullptr, 0, (PUCHAR)text.data(),
                       static_cast<ULONG>(text.size()), bytes, sizeof bytes);
  BCryptCloseAlgorithmProvider(alg, 0);
  Require(rc == 0);
  return std::string(reinterpret_cast<char*>(bytes), sizeof bytes);
}
inline std::string Digest(const std::string& text) {
  auto hash = DigestBytes(text);
  return Hex(reinterpret_cast<const BYTE*>(hash.data()), hash.size());
}
inline bool Id(const std::string& s, size_t n = 32) {
  return s.size() == n && s.find_first_not_of("0123456789abcdef") == s.npos;
}
inline bool Scope(const std::string& s) {
  return (s.starts_with("public/") && Id(s.substr(7), 64)) ||
         (s.starts_with("self/") && Id(s.substr(5), 64));
}
inline bool DeviceId(const std::string& s) {
  return s.size() == 9 && s.find_first_not_of("0123456789") == s.npos;
}
inline std::string Name(const std::string& s, size_t max_bytes) {
  Require(!s.empty() && s.size() <= 1024);
  wchar_t w[1024], n[2048];
  int len = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s.data(),
                                int(s.size()), w, 1024);
  Require(len > 0);
  int count = NormalizeString(NormalizationC, w, len, n, 2048);
  Require(count > 0);
  bool visible = false;
  for (int i = 0; i < count; ++i) {
    unsigned c = n[i];
    if (c >= 0xd800 && c <= 0xdbff && i + 1 < count)
      c = 0x10000 + ((c - 0xd800) << 10) + (n[++i] - 0xdc00);
    Require(c >= 32 && !(c >= 127 && c <= 159) && c != 0x61c &&
            !(c >= 0x200e && c <= 0x200f) && !(c >= 0x2028 && c <= 0x202e) &&
            !(c >= 0x2066 && c <= 0x206f));
    bool space = c == 32 || c == 160 || c == 0x1680 ||
                 (c >= 0x2000 && c <= 0x200a) || c == 0x202f || c == 0x205f ||
                 c == 0x3000;
    Require(!space || (i > 0 && i + 1 < count));
    if (!space && c != 0xad && c != 0xfeff && c != 0x34f && c != 0x3164 &&
        !(c >= 0x200b && c <= 0x200d) && !(c >= 0x2060 && c <= 0x206f) &&
        !(c >= 0xfe00 && c <= 0xfe0f) && !(c >= 0xe0000 && c <= 0xe0fff))
      visible = true;
  }
  std::string result(max_bytes, '\0');
  int used =
      WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, n, count,
                          result.data(), int(max_bytes), nullptr, nullptr);
  Require(visible && used > 0);
  result.resize(used);
  return result;
}
inline Json Parse(const std::string& wire, size_t maximum) {
  Require(!wire.empty() && wire.size() <= maximum && wire.front() == '[' &&
          wire.back() == ']' && wire.find('\0') == wire.npos);
  bool quoted = false;
  for (size_t i = 0; i < wire.size(); ++i) {
    if (quoted && wire[i] == '\\') {
      ++i;
      continue;
    }
    if (wire[i] == '"') quoted = !quoted;
    if (!quoted) Require(wire[i] != '-');
  }
  return Json::parse(wire, [](int depth, Json::parse_event_t event, Json& v) {
    Require(depth <= 6 && event != Json::parse_event_t::object_start &&
            (event != Json::parse_event_t::array_start || depth < 6));
    if (event == Json::parse_event_t::value)
      Require(v.is_boolean() || v.is_string() ||
              (v.is_number_unsigned() && v <= limit));
    return true;
  });
}
inline bool Array(const Json& j, size_t size) {
  return j.is_array() && j.size() == size;
}
inline uint64_t Number(const Json& j) {
  Require(j.is_number_unsigned() && j <= limit);
  return j.get<uint64_t>();
}
inline std::string Str(const Json& j) { return j.get<std::string>(); }
inline Keys Set(const Json& j, bool ids = false) {
  Require(j.is_array() && j.size() <= 16);
  Keys keys;
  for (const auto& k : j) {
    auto s = Str(k);
    Require((ids ? Id(s) : !s.empty() && s.size() <= 64) &&
            (keys.empty() || *keys.rbegin() < s));
    keys.insert(s);
  }
  return keys;
}
inline Json Frame(const std::string& wire, size_t maximum,
                  const std::string& sid, uint64_t seq) {
  auto f = Parse(wire, maximum);
  Require(Array(f, 6) && Number(f[0]) == 2 && Number(f[1]) == 0 && Id(sid) &&
          f[2] == sid && seq && Number(f[3]) == seq && f[4].is_string() &&
          f[5].is_array());
  return f;
}
inline void Snapshot(const Json& a) {
  Require(Array(a, 9) && Number(a[1]) && a[6].is_array() && a[7].is_array() &&
          a[8].is_array());
  if (a[0] != "ready") {
    Require(Keys{"signed_out", "authorizing", "syncing", "revoked",
                 "unavailable", "too_large"}
                .count(Str(a[0])) &&
            a[2] == "" && a[3] == "" && !Number(a[4]) && !Number(a[5]) &&
            a[6].empty() && a[7].empty() && a[8].empty());
    return;
  }
  Require(Id(Str(a[2])) && Name(Str(a[3]), 128) == a[3] && Number(a[4]) &&
          Number(a[5]) && Number(a[5]) <= 45000 && a[7].size() <= 64 &&
          a[8].size() <= 128);
  Require(Set(a[6]).count("read") != 0);
  Keys groups, names, rows, devices;
  for (auto& g : a[7])
    Require(Array(g, 2) && Id(Str(g[0])) && groups.insert(Str(g[0])).second &&
            Name(Str(g[1]), 96) == g[1] && names.insert(Str(g[1])).second);
  for (auto& r : a[8]) {
    Require(
        Array(r, 8) && Id(Str(r[0])) && rows.insert(Str(r[0])).second &&
        Scope(Str(r[1])) && DeviceId(Str(r[2])) &&
        devices.insert(Str(r[1]) + Str(r[2])).second &&
        Name(Str(r[3]), 192) == r[3] &&
        Keys{"windows", "linux", "macos", "android", "ios", "unknown"}.count(
            Str(r[4])) &&
        r[7].is_boolean());
    Number(r[6]);
    for (auto& id : Set(r[5], true)) Require(groups.count(id) != 0);
  }
}
inline std::string Capability(const std::string& verb) {
  if (verb == "login" || verb == "logout") return "session";
  return verb.starts_with("group.") ? "groups" : verb;
}
inline void Action(const Json& a) {
  Require(Array(a, 6) && Id(Str(a[0])) && Number(a[1]) && a[5].is_array());
  auto verb = Str(a[4]);
  auto& p = a[5];
  if (verb == "login") {
    Require(a[2] == "" && !Number(a[3]) && p.empty());
    return;
  }
  Require(Id(Str(a[2])) && Number(a[3]));
  if (verb == "logout")
    Require(p.empty());
  else if (verb == "enroll")
    Require(Array(p, 3) && Scope(Str(p[0])) && DeviceId(Str(p[1])) &&
            Name(Str(p[2]), 192) == p[2]);
  else if (verb == "group.create")
    Require(Array(p, 1) && Name(Str(p[0]), 96) == p[0]);
  else if (verb == "unbind" || verb == "group.delete")
    Require(Array(p, 1) && Id(Str(p[0])));
  else {
    Require(Array(p, 2) && Id(Str(p[0])));
    if (verb == "group.set")
      Set(p[1], true);
    else
      Require((verb == "rename" || verb == "group.rename") &&
              Name(Str(p[1]), verb == "rename" ? 192 : 96) == p[1]);
  }
}
}  // namespace crossdesk::directory::v2
