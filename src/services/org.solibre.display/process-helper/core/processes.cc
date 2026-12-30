#include "core/processes.h"

#include <array>
#include <cerrno>
#include <csignal>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "core/messages.h"
#include "kit/unique_fd.h"
#include "protocol/processes.h"

namespace solibre::display {

namespace {

namespace processes = protocol::processes;

processes::Reply Refused(int error) {
  return processes::Reply{.status = processes::ReplyStatus::kError,
                          .value = static_cast<std::uint32_t>(error)};
}

Started NotStarted(int error) {
  return Started{.reply = Refused(error), .waiting = std::nullopt};
}

// A name that is one path segment (desktop R10).
bool IsSegment(std::string_view name) {
  return name != "." && name != ".." && !name.contains('/');
}

// Starts `program` unless `held` has `most`, and holds its pid, which waits
// at its gate.
Started StartInto(ProcessOps &ops, std::set<std::int32_t> &held,
                  std::size_t most, Program program, const kit::UniqueFd &image,
                  std::span<const int> fds, std::string_view argument) {
  if (held.size() >= most) {
    return NotStarted(EAGAIN);
  }
  const auto pid = ops.Start(program, image, fds, argument);
  if (!pid) {
    return NotStarted(pid.error());
  }
  held.insert(*pid);
  return Started{
      .reply = processes::Reply{.status = processes::ReplyStatus::kOk,
                                .value = static_cast<std::uint32_t>(*pid)},
      .waiting = *pid};
}

}  // namespace

std::vector<std::string> Sweep(ProcessOps &ops) {
  if (ops.EndDisplayProcesses()) {
    return {ProcessesRemainMessage()};
  }
  return {};
}

Started Processes::Handle(processes::StartWorker request) {
  const std::array<int, 2> fds{request.app.Get(), request.channel.Get()};
  if (!ops_->IsConnectedSeqpacket(fds.at(0)) ||
      !ops_->IsConnectedSeqpacket(fds.at(1))) {
    return NotStarted(EINVAL);
  }
  return StartInto(*ops_, workers_, kMaxWorkers, Program::kWorker, {}, fds, {});
}

Started Processes::Handle(const processes::StartTestClient &request) {
  return StartInto(*ops_, apps_, kMaxApps, Program::kTestClient, {}, {},
                   request.title);
}

Started Processes::Handle(processes::StartBundle request) {
  if (!request.folder.ends_with(".app") || !IsSegment(request.folder) ||
      !IsSegment(request.entry)) {
    return NotStarted(EINVAL);
  }
  const std::array<int, 1> fds{request.app.Get()};
  if (!ops_->IsConnectedSeqpacket(fds.at(0))) {
    return NotStarted(EINVAL);
  }
  const auto image =
      ops_->OpenEntry(request.root, request.folder, request.entry);
  if (!image) {
    return NotStarted(image.error());
  }
  return StartInto(*ops_, apps_, kMaxApps, Program::kApp, *image, fds, {});
}

Started Processes::Handle(processes::StartDesktop request) {
  const std::array<int, 1> fds{request.app.Get()};
  if (!desktop_.empty()) {
    return NotStarted(EBUSY);
  }
  if (!ops_->IsConnectedSeqpacket(fds.at(0))) {
    return NotStarted(EINVAL);
  }
  return StartInto(*ops_, desktop_, 1, Program::kDesktop, {}, fds, {});
}

processes::Reply Processes::Handle(const processes::Signal &request) {
  if (!workers_.contains(request.pid) && !apps_.contains(request.pid) &&
      !desktop_.contains(request.pid)) {
    return Refused(ESRCH);
  }
  // <csignal> gives the macro; include-cleaner cannot see through it.
  // NOLINTNEXTLINE(misc-include-cleaner)
  if (request.signal != SIGTERM && request.signal != SIGKILL) {
    return Refused(EINVAL);
  }
  const auto sent = ops_->Signal(request.pid, request.signal);
  return sent ? processes::Reply{} : Refused(sent.error());
}

Claimed Processes::Handle(const processes::Claim &request) {
  Claimed claimed;
  if (request.workers.empty() && request.apps.empty() &&
      request.desktop.empty()) {
    claimed.lines = Sweep(*ops_);
    return claimed;
  }
  std::set<std::int32_t> listed;
  const auto take = [&](const std::vector<processes::Process> &pids,
                        Program program, std::set<std::int32_t> &held) {
    for (const processes::Process &process : pids) {
      if (!listed.insert(process.pid).second) {
        claimed.invalid = true;
      } else if (ops_->Claim(process.pid, program)) {
        held.insert(process.pid);
      } else {
        claimed.gone.push_back(process.pid);
      }
    }
  };
  take(request.workers, Program::kWorker, workers_);
  take(request.apps, Program::kApp, apps_);
  take(request.desktop, Program::kDesktop, desktop_);
  return claimed;
}

std::optional<processes::Ended> Processes::Ended(std::int32_t pid,
                                                 processes::EndedHow how,
                                                 std::int32_t value) {
  if (workers_.erase(pid) + apps_.erase(pid) + desktop_.erase(pid) == 0) {
    return std::nullopt;
  }
  return processes::Ended{.pid = pid, .how = how, .value = value};
}

}  // namespace solibre::display
