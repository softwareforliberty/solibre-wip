// Lists the devices under the devices folder that match a filter.
#include "device/scan.h"

#include <algorithm>
#include <expected>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "core/match.h"
#include "core/syspath.h"
#include "device/context.h"
#include "device/device.h"
#include "sys/sysfs.h"

namespace solibre::udev {
namespace {

constexpr std::string_view kDevicesFolder = "devices";
constexpr std::string_view kUeventFile = "uevent";

bool HoldsUevent(const std::vector<DirEntry> &entries) {
  return std::ranges::any_of(entries, [](const DirEntry &entry) {
    return !entry.is_directory && entry.name == kUeventFile;
  });
}

// What a walk has found, and the folders it has yet to visit.
struct Walk {
  std::vector<std::string> found;
  std::vector<std::string> pending;
};

// Lists the folder at `relative`: adds it to the walk's found when it is a
// device that `filter` matches, and its subfolders to the walk's pending.
// Gives the errno of listing the folder, or 0.
int Visit(const Context &context, const DeviceFilter &filter,
          std::string_view relative, Walk &walk) {
  const auto entries = context.Files().ListDirectory(relative);
  if (!entries) {
    return entries.error();
  }
  if (HoldsUevent(*entries)) {
    const auto device =
        LoadDevice(context, JoinPath({context.Files().Root(), relative}));
    if (device && filter.Matches(device->subsystem, device->sysname)) {
      walk.found.push_back(device->syspath);
    }
  }
  for (const DirEntry &entry : *entries) {
    if (entry.is_directory) {
      walk.pending.push_back(JoinPath({relative, entry.name}));
    }
  }
  return 0;
}

}  // namespace

std::expected<std::vector<std::string>, int> ScanDevices(
    const Context &context, const DeviceFilter &filter) {
  Walk walk;
  if (const int error = Visit(context, filter, kDevicesFolder, walk)) {
    return std::unexpected(error);
  }
  while (!walk.pending.empty()) {
    const std::string relative = std::move(walk.pending.back());
    walk.pending.pop_back();
    // A folder that went away since its parent was listed is left out.
    Visit(context, filter, relative, walk);
  }
  std::ranges::sort(walk.found);
  return std::move(walk.found);
}

}  // namespace solibre::udev
