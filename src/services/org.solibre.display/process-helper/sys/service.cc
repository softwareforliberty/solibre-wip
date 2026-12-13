#include "sys/service.h"

#include <signal.h>  // NOLINT(modernize-deprecated-headers)
#include <sys/signalfd.h>
#include <unistd.h>

#include <cerrno>
#include <expected>
#include <string>
#include <utility>
#include <vector>

#include "core/process_session.h"
#include "core/processes.h"
#include "helper-common/core/step.h"
#include "helper-common/sys/carry.h"
#include "helper-common/sys/serve.h"
#include "kit/unique_fd.h"
#include "protocol/processes.h"
#include "shared/transport.h"
#include "sys/process_ops.h"

namespace solibre::display {

namespace {

// The processes interface's generated encoder, for `CarryStep`.
const auto kEncode = [](const auto &message) {
  return protocol::processes::Encode(message);
};

// Takes every signal that waits on `fd`, which says no more than that a child
// ended: `Reap` finds which.
void TakeChildSignals(int fd) {
  signalfd_siginfo info{};
  while (::read(fd, &info, sizeof info) == static_cast<ssize_t>(sizeof info)) {
  }
}

}  // namespace

std::expected<kit::UniqueFd, int> WatchChildren() {
  sigset_t children;
  sigemptyset(&children);
  sigaddset(&children, SIGCHLD);
  if (::pthread_sigmask(SIG_BLOCK, &children, nullptr) != 0) {
    return std::unexpected(errno);
  }
  kit::UniqueFd fd(::signalfd(-1, &children, SFD_NONBLOCK | SFD_CLOEXEC));
  if (!fd.Valid()) {
    return std::unexpected(errno);
  }
  return fd;
}

ProcessService::ProcessService(ProcessTable &table, kit::UniqueFd children)
    : table_(&table), children_(std::move(children)) {}

Reaction ProcessService::Hello() {
  session_.emplace(*table_);
  return CarryStep(ProcessSession::Begin(), kEncode);
}

// jscpd:ignore-start (both helpers carry a received message alike through the
// shared CarryStep: a template in helper-common would count in both budgets for
// one line saved in each)
Reaction ProcessService::Receive(Incoming &&incoming) {
  auto message = protocol::processes::DecodeFromCore(std::move(incoming));
  if (!message || !session_) {
    return Reaction::Ends();
  }
  return CarryStep(session_->Receive(*std::move(message)), kEncode);
}
// jscpd:ignore-end

void ProcessService::Delivered(bool sent) {
  if (session_) {
    session_->Delivered(sent);
  }
}

std::vector<int> ProcessService::Watched() {
  std::vector<int> fds = table_->PidFds();
  fds.push_back(children_.Get());
  return fds;
}

Reaction ProcessService::OnWatched(int fd) {
  if (fd == children_.Get()) {
    return OnChildren();
  }
  // A claimed process that ended is `gone` (R11); with no connection it is
  // dropped and not reported.
  if (!session_) {
    static_cast<void>(table_->Gone());
    return {};
  }
  return CarryStep(session_->GoneClaims(), kEncode);
}

// Every child that ended is reaped, and the connection hears of those it
// started (R12). With no connection they are reaped and not reported.
Reaction ProcessService::OnChildren() {
  TakeChildSignals(children_.Get());
  Step<ProcessMessage> step;
  for (const ReapedProcess &ended : table_->Reap()) {
    if (!session_) {
      continue;
    }
    const auto one = session_->Reaped(ended.pid, ended.how, ended.value);
    step.send.insert(step.send.end(), one.send.begin(), one.send.end());
  }
  return CarryStep(step, kEncode);
}

Reaction ProcessService::Stopping() {
  if (!session_) {
    return {};
  }
  return CarryStep(session_->Stopping(), kEncode);
}

std::vector<std::string> ProcessService::Ended() {
  if (!session_) {
    return Sweep(*table_);
  }
  auto lines = session_->Finish().lines;
  session_.reset();
  return lines;
}

}  // namespace solibre::display
