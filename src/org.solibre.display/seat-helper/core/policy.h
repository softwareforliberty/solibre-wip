// The checks of the helper's `open` request, one function for each row of the
// spec's table: the flags, the path with its links resolved, and which device
// is allowed. Pure: the links come through a port.
#ifndef SOLIBRE_DISPLAY_SEAT_HELPER_CORE_POLICY_H_
#define SOLIBRE_DISPLAY_SEAT_HELPER_CORE_POLICY_H_

#include <cstdint>
#include <expected>
#include <optional>
#include <string>
#include <string_view>

#include "shared/devices.h"

namespace solibre::display {

/// Reads symbolic links by absolute path. The system edge implements it.
class LinkReader {
 public:
  LinkReader() = default;
  virtual ~LinkReader() = default;
  LinkReader(const LinkReader &) = delete;
  LinkReader &operator=(const LinkReader &) = delete;
  LinkReader(LinkReader &&) = delete;
  LinkReader &operator=(LinkReader &&) = delete;

  /// The target of the link at `path`; `nullopt` when `path` exists and is not
  /// a link; or an errno, `ENOENT` or `ENOTDIR` when nothing is there.
  [[nodiscard]] virtual std::expected<std::optional<std::string>, int> ReadLink(
      std::string_view path) const = 0;
};

/// What a device's char link says it is: the subsystem and the name of the
/// device that `<kernel>/dev/char/<major>:<minor>` resolves to.
struct DeviceLink {
  std::string subsystem;
  std::string sysname;
};

/// What the kernel says about a path, enough for the allow check.
struct DeviceFacts {
  std::string path;
  bool character_device = false;
  std::uint64_t rdev = 0;
  /// Nothing when the device has no char link.
  std::optional<DeviceLink> link;
};

/// Row 1: only an access mode and `O_NONBLOCK`. Gives `EINVAL` for any other
/// flag, and for both access mode bits.
[[nodiscard]] std::optional<int> CheckFlags(std::uint32_t flags);

/// Rows 2 and 3: the path with its links resolved, following at most 40.
/// Gives `EACCES` when the longest prefix of the path that exists is not in
/// `devices_folder` (an absolute path) or when the path is not absolute,
/// `ENOENT` when something after that prefix is missing, and the errno of a
/// read that fails for another reason.
[[nodiscard]] std::expected<std::string, int> ResolveDevicePath(
    std::string_view path, std::string_view devices_folder,
    const LinkReader &links);

/// Row 4: a character device whose char link names a screen or an event
/// device, and which of the two.
[[nodiscard]] std::optional<DeviceKind> IsAllowedDevice(
    const DeviceFacts &facts);

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_SEAT_HELPER_CORE_POLICY_H_
