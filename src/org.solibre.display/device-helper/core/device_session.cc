#include "core/device_session.h"

#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <variant>

#include "core/connection.h"
#include "core/messages.h"
#include "helper-common/core/step.h"
#include "protocol/devices.h"

namespace solibre::display {

namespace {

namespace devices = protocol::devices;

Step<DeviceMessage> Ends() {
  Step<DeviceMessage> step;
  step.end = true;
  return step;
}

Step<DeviceMessage> Sends(const DeviceMessage &message) {
  Step<DeviceMessage> step;
  step.send.push_back(message);
  return step;
}

}  // namespace

DeviceSession::DeviceSession(DeviceOps &devices,
                             std::string_view devices_folder, ReasonText reason)
    : devices_(devices, devices_folder), reason_(reason) {}

Step<DeviceMessage> DeviceSession::Begin() {
  return Sends(devices::Hello{devices::kMinVersion, devices::kMaxVersion});
}

Step<DeviceMessage> DeviceSession::Stopping() {
  return Sends(devices::Stopping{});
}

Step<DeviceMessage> DeviceSession::Receive(devices::FromCore &&message) {
  if (ended_) {
    return Ends();
  }
  Step<DeviceMessage> step;
  if (const auto *hello = std::get_if<devices::Hello>(&message)) {
    greeted_ = !greeted_ && devices::Agree(*hello).has_value();
    step = greeted_ ? Step<DeviceMessage>{} : Ends();
  } else if (!greeted_) {
    step = Ends();
  } else {
    step = std::visit(
        [this](auto &&request) -> Step<DeviceMessage> {
          using Request = std::decay_t<decltype(request)>;
          if constexpr (std::is_same_v<Request, devices::Hello>) {
            return Ends();
          } else {
            return Answer(devices_.Handle(request));
          }
        },
        std::move(message));
  }
  ended_ = step.end || step.fatal;
  return step;
}

// The reply to an `open` or a `close`: `opened` with the borrowed descriptor
// when an `open` is granted, the line for a take-back that failed, and for an
// open refused in a folder made after the start (R35) a fatal step with that
// line and no reply.
Step<DeviceMessage> DeviceSession::Answer(const Handled &handled) {
  if (handled.made_later) {
    Step<DeviceMessage> step;
    step.fatal = true;
    step.lines.push_back(MadeAfterStartMessage(*handled.made_later));
    return step;
  }
  Step<DeviceMessage> step =
      Sends(handled.descriptor ? DeviceMessage(devices::OpenedOut{
                                     handled.reply.value, *handled.descriptor})
                               : DeviceMessage(handled.reply));
  if (handled.take_back_failure) {
    step.lines.push_back(TakeBackLine(*handled.take_back_failure));
  }
  return step;
}

Step<DeviceMessage> DeviceSession::Finish() {
  Step<DeviceMessage> step;
  for (const TakeBackFailure &failure : devices_.TakeBackAll()) {
    step.lines.push_back(TakeBackLine(failure));
  }
  return step;
}

std::string DeviceSession::TakeBackLine(const TakeBackFailure &failure) const {
  return CannotTakeBackMessage(failure.path, reason_(failure.error));
}

}  // namespace solibre::display
