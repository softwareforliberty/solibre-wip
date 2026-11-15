#include "processes.h"

#include <array>
#include <cerrno>
#include <csignal>
#include <cstdint>
#include <optional>
#include <set>
#include <span>
#include <string_view>

#include "protocol/seat.h"

namespace solibre::display {

namespace {

namespace seat = protocol::seat;

seat::Reply Refused(int error) {
  return seat::Reply{seat::ReplyStatus::kError,
                     static_cast<std::uint32_t>(error)};
}

seat::Reply Started(std::int32_t pid) {
  return seat::Reply{seat::ReplyStatus::kOk, static_cast<std::uint32_t>(pid)};
}

// Starts `program` unless `held` is full, and holds its pid.
seat::Reply StartInto(ProcessOps &ops, std::set<std::int32_t> &held,
                      Program program, std::span<const int> fds,
                      std::string_view argument) {
  if (held.size() >= Processes::kMaxEach) {
    return Refused(EAGAIN);
  }
  const auto pid = ops.Start(program, fds, argument);
  if (!pid) {
    return Refused(pid.error());
  }
  held.insert(*pid);
  return Started(*pid);
}

}  // namespace

seat::Reply Processes::Handle(seat::StartWorker request) {
  const std::array<int, 2> fds{request.app.Get(), request.channel.Get()};
  if (!ops_->IsConnectedSeqpacket(fds.at(0)) ||
      !ops_->IsConnectedSeqpacket(fds.at(1))) {
    return Refused(EINVAL);
  }
  return StartInto(*ops_, workers_, Program::kWorker, fds, {});
}

seat::Reply Processes::Handle(const seat::StartApp &request) {
  return StartInto(*ops_, apps_, Program::kTestClient, {}, request.title);
}

seat::Reply Processes::Handle(const seat::Signal &request) {
  if (!workers_.contains(request.pid) && !apps_.contains(request.pid)) {
    return Refused(ESRCH);
  }
  // <csignal> gives the macro; include-cleaner cannot see through it.
  // NOLINTNEXTLINE(misc-include-cleaner)
  if (request.signal != SIGTERM && request.signal != SIGKILL) {
    return Refused(EINVAL);
  }
  const auto sent = ops_->Signal(request.pid, request.signal);
  return sent ? seat::Reply{} : Refused(sent.error());
}

std::optional<seat::Ended> Processes::Ended(std::int32_t pid,
                                            seat::EndedHow how,
                                            std::int32_t value) {
  if (workers_.erase(pid) == 0 && apps_.erase(pid) == 0) {
    return std::nullopt;
  }
  return seat::Ended{pid, how, value};
}

}  // namespace solibre::display
