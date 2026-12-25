#pragma once

#include "directory.h"

#include <nlohmann/json.hpp>

#include <set>
#include <stdexcept>
#include <utility>

namespace crossdesk::directory {

inline constexpr size_t kFrameLimit = 16384;

inline Current Decode(std::string_view frame, uint64_t request, const Current& previous) {
  if (frame.empty() || frame.size() > kFrameLimit || frame.find('\0') != frame.npos) return {};
  using Json = nlohmann::json;
  Json message;
  try {
    message = Json::parse(frame, [](int depth, Json::parse_event_t event, Json&) {
      if (depth > 3 || event == Json::parse_event_t::object_start)
        throw std::invalid_argument("directory shape");
      return true;
    });
  } catch (const std::exception&) {
    return {};
  }
  auto positive = [](const Json& n) { return n.is_number_unsigned() && n != 0; };
  auto label = [](const Json& value, size_t limit) {
    if (!value.is_string()) return false;
    const auto& s = value.get_ref<const std::string&>();
    return !s.empty() && s.size() <= limit && s.front() != ' ' && s.back() != ' ' &&
           s.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789 _-") ==
               std::string::npos;
  };
  if (!message.is_array() || message.size() != 7 ||
      !positive(message[0]) || message[0] != 1 ||
      !positive(message[1]) || message[1] != request || message[2] != "public" ||
      !positive(message[3]) || !label(message[4], 32) || !positive(message[5]) ||
      !message[6].is_array() || message[6].size() > 64) return {};

  Snapshot next{message[3].get<uint64_t>(), message[5].get<uint64_t>(),
                message[4].get<std::string>(), {}};
  if (previous && (next.epoch < previous->epoch ||
      (next.epoch == previous->epoch && (next.account != previous->account ||
                                        next.revision < previous->revision)))) return {};
  std::set<std::string> ids;
  for (const auto& row : message[6]) {
    if (!row.is_array() || row.size() != 5 || !row[0].is_string() ||
        !label(row[1], 48) || !label(row[2], 16) ||
        (row[3] != "windows" && row[3] != "linux" && row[3] != "macos") ||
        !row[4].is_number_integer() ||
        (row[4] != 0 && row[4] != 1 && (row[4].is_number_unsigned() || row[4] != -1))) return {};
    const auto& id = row[0].get_ref<const std::string&>();
    if (!ValidDeviceId(id) || !ids.insert(id).second) return {};
    next.devices.push_back({id, row[1].get<std::string>(), row[2].get<std::string>(),
                            row[3].get<std::string>(), row[4].get<int>()});
  }
  if (previous && next.epoch == previous->epoch && next.revision == previous->revision)
    return next.devices == previous->devices ? previous : nullptr;
  return std::make_shared<const Snapshot>(std::move(next));
}

}  // namespace crossdesk::directory
