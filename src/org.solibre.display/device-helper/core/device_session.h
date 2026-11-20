// One connection of the device helper, as a protocol: the `hello` exchange,
// `open` and `close` through `Connection`, `stopping`, and the take-back when
// the connection ends. Pure: it gives the messages to send and the lines to
// print, and the system edge carries them out.
#ifndef SOLIBRE_DISPLAY_DEVICE_HELPER_CORE_DEVICE_SESSION_H_
#define SOLIBRE_DISPLAY_DEVICE_HELPER_CORE_DEVICE_SESSION_H_

#include <string>
#include <string_view>
#include <variant>

#include "core/connection.h"
#include "helper-common/core/step.h"
#include "protocol/devices.h"

namespace solibre::display {

/// A message for the core, an `opened` with its descriptor borrowed from the
/// device port until its take-back.
using DeviceMessage =
    std::variant<protocol::devices::Hello, protocol::devices::Reply,
                 protocol::devices::OpenedOut, protocol::devices::Stopping>;

/// The reason text for an errno, which the edge gives (`strerror`).
using ReasonText = std::string (*)(int error);

class DeviceSession {
 public:
  DeviceSession(DeviceOps &devices, std::string_view devices_folder,
                ReasonText reason);

  /// The helper speaks first: its `hello`.
  [[nodiscard]] static Step<DeviceMessage> Begin();

  /// The first message must be `hello` with a version in common; any other
  /// first message or a second `hello` ends the connection. An `open` refused
  /// for a folder made after the start is a fatal step with R35's line and no
  /// reply.
  [[nodiscard]] Step<DeviceMessage> Receive(
      protocol::devices::FromCore &&message);

  /// `SIGTERM` came: the `stopping` message, sent before any take-back.
  [[nodiscard]] static Step<DeviceMessage> Stopping();

  /// The connection ended, or the helper was told to stop: takes every device
  /// back. The lines say each take-back that failed.
  [[nodiscard]] Step<DeviceMessage> Finish();

 private:
  [[nodiscard]] Step<DeviceMessage> Answer(const Handled &handled);
  [[nodiscard]] std::string TakeBackLine(const TakeBackFailure &failure) const;

  Connection devices_;
  ReasonText reason_;
  bool greeted_ = false;
  bool ended_ = false;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DEVICE_HELPER_CORE_DEVICE_SESSION_H_
