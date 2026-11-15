#include "seat_session.h"

#include <cstdint>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <variant>

#include "connection.h"
#include "messages.h"
#include "processes.h"
#include "protocol/seat.h"

namespace solibre::display {

namespace {

namespace seat = protocol::seat;

Step Ends() {
  Step step;
  step.end = true;
  return step;
}

Step Sends(const HelperMessage &message) {
  Step step;
  step.send.push_back(message);
  return step;
}

}  // namespace

SeatSession::SeatSession(DeviceOps &devices, ProcessOps &processes,
                         std::string_view devices_folder, ErrorText reason)
    : devices_(devices, devices_folder),
      processes_(processes),
      process_ops_(&processes),
      reason_(reason) {}

Step SeatSession::Begin() {
  return Sends(seat::Hello{seat::kMinVersion, seat::kMaxVersion});
}

Step SeatSession::Receive(seat::FromCore &&message) {
  if (ended_) {
    return Ends();
  }
  Step step = Dispatch(std::move(message));
  ended_ = step.end;
  return step;
}

Step SeatSession::Dispatch(seat::FromCore &&message) {
  if (const auto *hello = std::get_if<seat::Hello>(&message)) {
    greeted_ = !greeted_ && seat::Agree(*hello).has_value();
    return greeted_ ? Step{} : Ends();
  }
  if (!greeted_) {
    return Ends();
  }
  return std::visit(
      [this](auto &&request) -> Step {
        using Request = std::decay_t<decltype(request)>;
        if constexpr (std::is_same_v<Request, seat::Hello>) {
          return Ends();
        } else if constexpr (std::is_same_v<Request, seat::Open> ||
                             std::is_same_v<Request, seat::Close>) {
          return Answer(devices_.Handle(request));
        } else {
          return Sends(processes_.Handle(std::forward<Request>(request)));
        }
      },
      std::move(message));
}

// The reply to an `open` or a `close`: `opened` with the borrowed descriptor
// when an `open` is granted, and the line for a take-back that failed.
Step SeatSession::Answer(const Handled &handled) {
  Step step =
      Sends(handled.descriptor ? HelperMessage(seat::OpenedOut{
                                     handled.reply.value, *handled.descriptor})
                               : HelperMessage(handled.reply));
  if (handled.take_back_failure) {
    step.lines.push_back(TakeBackLine(*handled.take_back_failure));
  }
  return step;
}

Step SeatSession::Reaped(std::int32_t pid, seat::EndedHow how,
                         std::int32_t value) {
  if (auto ended = processes_.Ended(pid, how, value)) {
    return Sends(*ended);
  }
  return {};
}

Step SeatSession::Finish() {
  Step step;
  if (process_ops_->EndDisplayProcesses()) {
    step.lines.push_back(ProcessesRemainMessage());
  }
  for (const TakeBackFailure &failure : devices_.TakeBackAll()) {
    step.lines.push_back(TakeBackLine(failure));
  }
  return step;
}

std::string SeatSession::TakeBackLine(const TakeBackFailure &failure) const {
  return CannotTakeBackMessage(failure.path, reason_(failure.error));
}

}  // namespace solibre::display
