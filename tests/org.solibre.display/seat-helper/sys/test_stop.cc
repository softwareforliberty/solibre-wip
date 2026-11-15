// Covers: display-core R7; scene-workers R12, R13
//
// SIGTERM and SIGCHLD are blocked and read from a descriptor, and neither ends
// the process; the records read give what arrived.
#include "sys/stop.h"

#include <fcntl.h>
#include <sys/signalfd.h>
#include <unistd.h>

// The POSIX signal calls are not in <csignal>.
#include <signal.h>  // NOLINT(modernize-deprecated-headers)
#include <cerrno>
#include <initializer_list>

#include "../../../support/check.h"
#include "shared/unique_fd.h"

namespace {

using solibre::display::TakeSignals;
using solibre::display::WatchSignals;

bool IsBlocked(int signal_number) {
  sigset_t current;
  sigemptyset(&current);
  pthread_sigmask(SIG_BLOCK, nullptr, &current);
  return sigismember(&current, signal_number) == 1;
}

void TestTheDescriptorIsNonBlockingAndCloseOnExec() {
  const auto stop = WatchSignals();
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

void TestSigtermAndSigchldAreBlocked() {
  const auto stop = WatchSignals();
  CHECK(stop.has_value());
  CHECK(IsBlocked(SIGTERM));
  CHECK(IsBlocked(SIGCHLD));
  CHECK(!IsBlocked(SIGINT));
}

void TestSigtermMakesTheDescriptorReadableAndLeavesTheProcessRunning() {
  const auto stop = WatchSignals();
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

// What `TakeSignals` says is waiting on `signals` after the test raised
// `raised`.
solibre::display::Signals TakeAfterRaising(
    const solibre::display::UniqueFd &signals,
    std::initializer_list<int> raised) {
  for (const int number : raised) {
    CHECK(::raise(number) == 0);
  }
  return TakeSignals(signals.Get());
}

void TestNothingPendingGivesNothing() {
  const auto signals = WatchSignals();
  CHECK(signals.has_value());
  if (signals) {
    const auto taken = TakeAfterRaising(*signals, {});
    CHECK(!taken.terminate);
    CHECK(!taken.child_ended);
  }
}

void TestEachSignalIsTakenOnItsOwn() {
  const auto signals = WatchSignals();
  CHECK(signals.has_value());
  if (signals) {
    const auto child = TakeAfterRaising(*signals, {SIGCHLD});
    CHECK(!child.terminate);
    CHECK(child.child_ended);
    const auto stop = TakeAfterRaising(*signals, {SIGTERM});
    CHECK(stop.terminate);
    CHECK(!stop.child_ended);
  }
}

void TestBothSignalsAreTakenTogetherAndOnlyOnce() {
  const auto signals = WatchSignals();
  CHECK(signals.has_value());
  if (signals) {
    const auto both = TakeAfterRaising(*signals, {SIGTERM, SIGCHLD});
    CHECK(both.terminate);
    CHECK(both.child_ended);
    const auto none = TakeAfterRaising(*signals, {});
    CHECK(!none.terminate);
    CHECK(!none.child_ended);
  }
}

}  // namespace

int main() {
  TestNothingPendingGivesNothing();
  TestEachSignalIsTakenOnItsOwn();
  TestBothSignalsAreTakenTogetherAndOnlyOnce();
  TestTheDescriptorIsNonBlockingAndCloseOnExec();
  TestSigtermAndSigchldAreBlocked();
  TestSigtermMakesTheDescriptorReadableAndLeavesTheProcessRunning();
  return check_status();
}
