// Covers: seat-helper-split R4, R13
//
// SIGTERM is blocked and read from a descriptor, and does not end the
// process; SIGCHLD is left alone, since only the process helper watches it.
#include "helper-common/sys/signals.h"

#include <fcntl.h>
#include <sys/signalfd.h>
#include <unistd.h>

// The POSIX signal calls are not in <csignal>.
#include <signal.h>  // NOLINT(modernize-deprecated-headers)
#include <cerrno>

#include "../../../../../../tests/support/check.h"
#include "kit/unique_fd.h"

namespace {

using solibre::display::TakeStop;
using solibre::display::WatchStop;

bool IsBlocked(int signal_number) {
  sigset_t current;
  sigemptyset(&current);
  pthread_sigmask(SIG_BLOCK, nullptr, &current);
  return sigismember(&current, signal_number) == 1;
}

void TestTheDescriptorIsNonBlockingAndCloseOnExec() {
  const auto stop = WatchStop();
  CHECK(stop.has_value());
  if (!stop) {
    return;
  }
  CHECK(stop->Valid());
  CHECK((::fcntl(stop->Get(), F_GETFD) & FD_CLOEXEC) != 0);
  signalfd_siginfo info{};
  CHECK(::read(stop->Get(), &info, sizeof info) == -1);
  CHECK(errno == EAGAIN);
}

void TestSigtermIsBlockedAndSigchldIsNot() {
  const auto stop = WatchStop();
  CHECK(stop.has_value());
  CHECK(IsBlocked(SIGTERM));
  CHECK(!IsBlocked(SIGCHLD));
  CHECK(!IsBlocked(SIGINT));
}

void TestNothingPendingIsNoStop() {
  const auto stop = WatchStop();
  CHECK(stop.has_value());
  if (stop) {
    CHECK(!TakeStop(stop->Get()));
  }
}

void TestSigtermIsTakenOnceAndLeavesTheProcessRunning() {
  const auto stop = WatchStop();
  CHECK(stop.has_value());
  if (!stop) {
    return;
  }
  CHECK(::raise(SIGTERM) == 0);
  CHECK(TakeStop(stop->Get()));
  CHECK(!TakeStop(stop->Get()));
}

}  // namespace

int main() {
  TestNothingPendingIsNoStop();
  TestTheDescriptorIsNonBlockingAndCloseOnExec();
  TestSigtermIsBlockedAndSigchldIsNot();
  TestSigtermIsTakenOnceAndLeavesTheProcessRunning();
  return check_status();
}
