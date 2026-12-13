// Receiving kernel events (R23, R24).
#ifndef SOLIBRE_UDEV_DEVICE_MONITOR_H_
#define SOLIBRE_UDEV_DEVICE_MONITOR_H_

#include <expected>
#include <memory>
#include <optional>
#include <string>
#include <utility>

#include "core/match.h"
#include "core/ports.h"
#include "device/context.h"
#include "device/device.h"

namespace solibre::udev {

/// A monitor over an event source, holding its filters.
class Monitor {
 public:
  explicit Monitor(std::unique_ptr<UeventSource> source)
      : source_(std::move(source)) {}

  /// Adds a subsystem, and optionally a devtype, an event may have.
  void AddFilter(std::string subsystem, std::optional<std::string> devtype) {
    filter_.Add(std::move(subsystem), std::move(devtype));
  }

  /// The descriptor to poll for readability.
  [[nodiscard]] int Fd() const { return source_->Fd(); }

  /// Gives the next event that is a kernel uevent (R24) and passes the
  /// filters, as a device whose R21 properties are worked out now. Gives
  /// `nullopt` when no event is pending, or the source's errno.
  [[nodiscard]] std::expected<std::optional<Device>, int> Receive(
      const Context &context);

 private:
  std::unique_ptr<UeventSource> source_;
  MonitorFilter filter_;
};

}  // namespace solibre::udev

#endif  // SOLIBRE_UDEV_DEVICE_MONITOR_H_
