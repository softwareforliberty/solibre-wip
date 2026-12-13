// The roots a libudev context reads (R18, R19).
#ifndef SOLIBRE_UDEV_DEVICE_CONTEXT_H_
#define SOLIBRE_UDEV_DEVICE_CONTEXT_H_

#include <expected>
#include <string>
#include <string_view>
#include <utility>

#include "sys/sysfs.h"

namespace solibre::udev {

/// The sysfs root, opened, and the device root: the one holder of both.
class Context {
 public:
  /// Opens the sysfs root at `sysfs`, which must be a folder. `devices` is
  /// the device root's path, only ever put in front of a device's `DEVNAME`.
  [[nodiscard]] static std::expected<Context, int> Open(std::string_view sysfs,
                                                        std::string devices) {
    auto opened = Sysfs::Open(sysfs);
    if (!opened) {
      return std::unexpected(opened.error());
    }
    return Context(std::move(*opened), std::move(devices));
  }

  [[nodiscard]] const Sysfs &Files() const { return sysfs_; }
  [[nodiscard]] const std::string &DevicesRoot() const { return devices_; }

 private:
  Context(Sysfs sysfs, std::string devices)
      : sysfs_(std::move(sysfs)), devices_(std::move(devices)) {}

  Sysfs sysfs_;
  std::string devices_;
};

}  // namespace solibre::udev

#endif  // SOLIBRE_UDEV_DEVICE_CONTEXT_H_
