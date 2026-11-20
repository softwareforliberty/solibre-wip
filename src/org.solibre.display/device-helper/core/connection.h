// One connection of the helper: the devices it has opened and the rules for
// opening and taking them back. Pure: the system edge gives the facts about
// devices and does the descriptor work, through a port.
#ifndef SOLIBRE_DISPLAY_DEVICE_HELPER_CORE_CONNECTION_H_
#define SOLIBRE_DISPLAY_DEVICE_HELPER_CORE_CONNECTION_H_

#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "policy.h"
#include "protocol/devices.h"
#include "shared/devices.h"

namespace solibre::display {

using DeviceHandle = std::uint32_t;

/// A take-back that did not work: the device's path and the errno.
struct TakeBackFailure {
  std::string path;
  int error = 0;
};

/// Why an open was refused: the errno, and the folder it was in when that was
/// made after the helper's start, so that the helper's rules don't name it
/// (R35).
struct OpenRefused {
  int error = 0;
  std::optional<std::string> made_later;
};

/// What the helper asks of the system about devices. It is a `LinkReader`, so
/// the path rows can read links through it.
class DeviceOps : public LinkReader {
 public:
  /// The facts about the device at `path`, or an errno.
  [[nodiscard]] virtual std::expected<DeviceFacts, int> Describe(
      std::string_view path) = 0;

  /// Opens the device and keeps the descriptor under `handle`, lending it to
  /// the caller until `TakeBack`. Gives the descriptor, or why it was
  /// refused.
  [[nodiscard]] virtual std::expected<int, OpenRefused> Open(
      DeviceHandle handle, const DeviceFacts &facts, DeviceKind kind,
      std::uint32_t flags) = 0;

  /// Takes the device back (revokes an input device, drops master on a
  /// screen) and closes the descriptor kept under `handle`. Gives the failure
  /// when the take-back did not work; the descriptor is closed either way.
  [[nodiscard]] virtual std::optional<TakeBackFailure> TakeBack(
      DeviceHandle handle) = 0;
};

/// The reply to a request, the descriptor that goes with it (borrowed from the
/// port until its take-back), a take-back that failed on the way, and the
/// folder an open was refused in when it was made after the start (R35).
struct Handled {
  protocol::devices::Reply reply;
  std::optional<int> descriptor;
  std::optional<TakeBackFailure> take_back_failure;
  std::optional<std::string> made_later;
};

class Connection {
 public:
  /// The most devices one connection holds.
  static constexpr std::size_t kMaxHandles = 64;

  Connection(DeviceOps &ops, std::string_view devices_folder);

  /// Applies the `open` table's rows in order.
  Handled Handle(const protocol::devices::Open &request);

  /// Applies the `close` rule.
  Handled Handle(const protocol::devices::Close &request);

  /// Takes back every device still held, in the order they were opened, and
  /// gives each failure.
  std::vector<TakeBackFailure> TakeBackAll();

 private:
  DeviceOps *ops_;
  std::string devices_folder_;
  std::set<DeviceHandle> held_;
  DeviceHandle next_ = 1;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DEVICE_HELPER_CORE_CONNECTION_H_
