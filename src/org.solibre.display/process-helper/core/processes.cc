#include "core/processes.h"

#include <array>
#include <cerrno>
#include <csignal>
#include <cstdint>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "core/messages.h"
#include "protocol/processes.h"

namespace solibre::display {

namespace {

namespace processes = protocol::processes;

processes::Reply Refused(int error) {
  return processes::Reply{processes::ReplyStatus::kError,
                          static_cast<std::uint32_t>(error)};
}

Started NotStarted(int error) { return Started{Refused(error), std::nullopt}; }

// Starts `program` unless `held` is full, and holds its pid, which waits at
// its gate.
Started StartInto(ProcessOps &ops, std::set<std::int32_t> &held,
                  Program program, std::span<const int> fds,
                  std::string_view argument) {
  if (held.size() >= Processes::kMaxEach) {
    return NotStarted(EAGAIN);
  }
  const auto pid = ops.Start(program, fds, argument);
  if (!pid) {
    return NotStarted(pid.error());
  }
  held.insert(*pid);
  return Started{processes::Reply{processes::ReplyStatus::kOk,
                                  static_cast<std::uint32_t>(*pid)},
                 *pid};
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
  return StartInto(*ops_, workers_, Program::kWorker, fds, {});
}

Started Processes::Handle(const processes::StartApp &request) {
  // The test client takes its title as its argument and the demo none (R6).
  const bool demo = request.program == processes::AppProgram::kDemo;
  if (request.title.empty() == !demo) {
    return NotStarted(EINVAL);
  }
  return StartInto(*ops_, apps_, demo ? Program::kDemo : Program::kTestClient,
                   {}, request.title);
}

processes::Reply Processes::Handle(const processes::Signal &request) {
  if (!workers_.contains(request.pid) && !apps_.contains(request.pid)) {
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
  if (request.workers.empty() && request.apps.empty()) {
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
  take(request.apps, Program::kTestClient, apps_);
  return claimed;
}

std::optional<processes::Ended> Processes::Ended(std::int32_t pid,
                                                 processes::EndedHow how,
                                                 std::int32_t value) {
  if (workers_.erase(pid) == 0 && apps_.erase(pid) == 0) {
    return std::nullopt;
  }
  return processes::Ended{pid, how, value};
}

}  // namespace solibre::display
