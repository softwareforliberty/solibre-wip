// The helper's table of opened devices: the system edge of the `DeviceOps`
// port. It owns each descriptor until its take-back, and never makes itself
// DRM master: the first opener of a screen is master already, and a later one
// could not become it without CAP_SYS_ADMIN.
#ifndef SOLIBRE_DISPLAY_DEVICE_HELPER_SYS_DEVICE_OPS_H_
#define SOLIBRE_DISPLAY_DEVICE_HELPER_SYS_DEVICE_OPS_H_

#include <cstdint>
#include <expected>
#include <map>
#include <optional>
#include <string>
#include <string_view>

#include "core/connection.h"
#include "core/policy.h"
#include "kit/unique_fd.h"
#include "shared/devices.h"
#include "sys/lookup.h"
#include "sys/sandbox_folders.h"

namespace solibre::display {

/// The ioctl request that takes a device of the kind back: `EVIOCREVOKE` for an
/// input device, `DRM_IOCTL_DROP_MASTER` for a screen. Public so that a test
/// can see which request each kind gets.
[[nodiscard]] std::uint32_t TakeBackRequest(DeviceKind kind);

class DeviceTable : public DeviceOps {
 public:
  /// Reads and opens beneath `root_fd`, which the caller keeps open for as long
  /// as the table is used; `kernel_folder` is as `Lookup` takes it, and a
  /// device is opened only beneath `devices_folder` (an absolute path).
  /// `folders`, which the caller also keeps, says when an open that the kernel
  /// refuses with `EACCES` was in a folder made after the start (R35).
  DeviceTable(int root_fd, std::string_view kernel_folder,
              std::string_view devices_folder, const SandboxFolders &folders);
  /// Closes what it holds and takes nothing back: only an explicit take-back
  /// revokes (R4), so a fatal exit leaves the core its devices.
  ~DeviceTable() override = default;
  DeviceTable(const DeviceTable &) = delete;
  DeviceTable &operator=(const DeviceTable &) = delete;
  DeviceTable(DeviceTable &&) = delete;
  DeviceTable &operator=(DeviceTable &&) = delete;

  [[nodiscard]] std::expected<std::optional<std::string>, int> ReadLink(
      std::string_view path) const override;
  [[nodiscard]] std::expected<DeviceFacts, int> Describe(
      std::string_view path) override;

  /// Opens the device with the flags, `O_CLOEXEC` and `O_NOCTTY` through
  /// `openat2` beneath the devices folder, which the kernel keeps it inside
  /// (`EXDEV` for a path that leaves it, `ELOOP` for any link on the way),
  /// then checks that it is the character device the facts
  /// describe (`st_rdev`), so a swap since `Describe` is caught. Gives the
  /// descriptor, which the table keeps, or why it was refused: the errno, and
  /// for `EACCES` the folder of the device when it was made after the start.
  [[nodiscard]] std::expected<int, OpenRefused> Open(
      DeviceHandle handle, const DeviceFacts &facts, DeviceKind kind,
      std::uint32_t flags) override;

  /// Revokes an input device (`EVIOCREVOKE`) or drops master on a screen
  /// (`DRM_IOCTL_DROP_MASTER`), checks the result and closes the descriptor
  /// either way. `DROP_MASTER` passes without CAP_SYS_ADMIN only because this
  /// process opened the file, which the kernel keys a file that was master
  /// to. Gives the failure, if the take-back did not work.
  [[nodiscard]] std::optional<TakeBackFailure> TakeBack(
      DeviceHandle handle) override;

 private:
  std::optional<TakeBackFailure> TakeBackOne(DeviceHandle handle);

  struct Held {
    kit::UniqueFd fd;
    DeviceKind kind;
    std::string path;
  };

  int root_fd_;
  std::string devices_folder_;
  const SandboxFolders *folders_;
  Lookup lookup_;
  std::map<DeviceHandle, Held> held_;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DEVICE_HELPER_SYS_DEVICE_OPS_H_
