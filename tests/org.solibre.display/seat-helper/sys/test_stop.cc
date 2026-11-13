// Covers: display-core R7
//
// SIGTERM is blocked and read from a descriptor, and it does not end the
// process.
#include "sys/stop.h"

#include <fcntl.h>
#include <sys/signalfd.h>
#include <unistd.h>

// The POSIX signal calls are not in <csignal>.
#include <signal.h>  // NOLINT(modernize-deprecated-headers)
#include <cerrno>

#include "../../../support/check.h"
#include "shared/unique_fd.h"

namespace {

using solibre::display::StopOnSigterm;

bool IsBlocked(int signal_number) {
  sigset_t current;
  sigemptyset(&current);
  pthread_sigmask(SIG_BLOCK, nullptr, &current);
  return sigismember(&current, signal_number) == 1;
}

void TestTheDescriptorIsNonBlockingAndCloseOnExec() {
  const auto stop = StopOnSigterm();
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

void TestSigtermIsBlocked() {
  const auto stop = StopOnSigterm();
  CHECK(stop.has_value());
  CHECK(IsBlocked(SIGTERM));
  CHECK(!IsBlocked(SIGINT));
}

void TestSigtermMakesTheDescriptorReadableAndLeavesTheProcessRunning() {
  const auto stop = StopOnSigterm();
  CHECK(stop.has_value());
  if (!stop) {
    return;
  }
  CHECK(::raise(SIGTERM) == 0);
  signalfd_siginfo info{};
  CHECK(::read(stop->Get(), &info, sizeof info) ==
        static_cast<ssize_t>(sizeof info));
  CHECK(info.ssi_signo == static_cast<unsigned>(SIGTERM));
}

}  // namespace

int main() {
  TestTheDescriptorIsNonBlockingAndCloseOnExec();
  TestSigtermIsBlocked();
  TestSigtermMakesTheDescriptorReadableAndLeavesTheProcessRunning();
  return check_status();
}
