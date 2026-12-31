// Covers: steadier-speed-checks R19
//
// The settle request's descriptor: not readable until SIGUSR1 is raised,
// readable after it, and not readable once drained, whatever the number of
// requests that were waiting.
#include "sys/settle_signal.h"

#include <poll.h>

#include <csignal>
#include <utility>

#include "../../../../../../tests/support/check.h"
#include "../../../../../../tests/support/cxx/expect.h"

// The poll names and the signal come from the headers behind <poll.h> and
// <csignal>; the times are the cases' own, in milliseconds.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-include-cleaner)
namespace {

using solibre::display::BlockSettleRequests;
using solibre::display::SettleSignal;
using solibre::testing::Expect;

bool ReadableWithin(int fd, int within_ms) {
  pollfd waiting{.fd = fd, .events = POLLIN, .revents = 0};
  return ::poll(&waiting, 1, within_ms) > 0;
}

SettleSignal Make() {
  Expect(BlockSettleRequests().has_value());
  auto signal = SettleSignal::Open();
  Expect(signal.has_value());
  return *std::move(signal);
}

void TestARaisedRequestMakesTheDescriptorReadable() {
  const SettleSignal signal = Make();
  Expect(!ReadableWithin(signal.Fd(), 0));
  Expect(::raise(SIGUSR1) == 0);
  Expect(ReadableWithin(signal.Fd(), 1000));
  // Leaves no request pending for the next case.
  signal.Drain();
}

void TestDrainLeavesTheDescriptorUnreadable() {
  const SettleSignal signal = Make();
  Expect(::raise(SIGUSR1) == 0);
  Expect(ReadableWithin(signal.Fd(), 1000));
  signal.Drain();
  Expect(!ReadableWithin(signal.Fd(), 30));
}

void TestTwoRequestsBeforeAReadDrainAsOne() {
  const SettleSignal signal = Make();
  Expect(::raise(SIGUSR1) == 0);
  Expect(::raise(SIGUSR1) == 0);
  signal.Drain();
  Expect(!ReadableWithin(signal.Fd(), 30));
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-include-cleaner)

int main() {
  TestARaisedRequestMakesTheDescriptorReadable();
  TestDrainLeavesTheDescriptorUnreadable();
  TestTwoRequestsBeforeAReadDrainAsOne();
  return check_status();
}
