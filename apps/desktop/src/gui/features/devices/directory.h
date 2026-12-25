#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace crossdesk::directory {

inline bool ValidDeviceId(std::string_view id) {
  return id.size() == 9 && id.find_first_not_of("0123456789") == id.npos;
}

struct Device {
  std::string id, name, group, platform;
  int presence;  // -1 unknown, 0 offline, 1 online
  bool operator==(const Device&) const = default;
};

struct Snapshot {
  uint64_t epoch, revision;
  std::string account;
  std::vector<Device> devices;
};

using Current = std::shared_ptr<const Snapshot>;
// UI thread. Return the same object until a change, nullptr on loss of source.
using Poll = std::function<Current()>;

}  // namespace crossdesk::directory
