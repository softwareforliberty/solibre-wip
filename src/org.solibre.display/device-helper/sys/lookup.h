// What the helper learns about a path: the links on the way and the facts
// about a device, read beneath one root folder descriptor.
#ifndef SOLIBRE_DISPLAY_DEVICE_HELPER_SYS_LOOKUP_H_
#define SOLIBRE_DISPLAY_DEVICE_HELPER_SYS_LOOKUP_H_

#include <expected>
#include <optional>
#include <string>
#include <string_view>

#include "core/policy.h"

namespace solibre::display {

class Lookup : public LinkReader {
 public:
  /// Reads beneath `root_fd`, which the caller keeps open for as long as the
  /// lookup is used. `kernel_folder` is the kernel's folder (sysfs) relative
  /// to the root, with no leading slash.
  Lookup(int root_fd, std::string_view kernel_folder);

  /// The link at `path`, an absolute path read beneath the root: its target;
  /// `nullopt` for an entry that is not a link; or the errno.
  [[nodiscard]] std::expected<std::optional<std::string>, int> ReadLink(
      std::string_view path) const override;

  /// The facts about the entry at `path`, which is not followed if it is a
  /// link: whether it is a character device, its `st_rdev`, and, for one, the
  /// subsystem and name its `dev/char/<major>:<minor>` link in the kernel's
  /// folder leads to (nothing when it has none).
  [[nodiscard]] std::expected<DeviceFacts, int> Describe(
      std::string_view path) const;

 private:
  int root_fd_;
  std::string kernel_folder_;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DEVICE_HELPER_SYS_LOOKUP_H_
