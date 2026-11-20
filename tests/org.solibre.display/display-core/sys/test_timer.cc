// Covers: seat-helper-split R15, R17
//
// The timerfd of a helper link: not readable until armed and the time is up,
// armed again to move its time, disarmed, and cleared once it has fired.
#include "sys/timer.h"

#include <poll.h>

#include <utility>

#include "../../../support/check.h"
#include "../../expect.h"

// The times are the cases' own, in milliseconds; the poll names come from
// the headers behind <poll.h>.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-include-cleaner)
namespace {

using solibre::display::Timer;
using solibre::display::testing::Expect;

// Whether the descriptor is readable within `within_ms`.
bool ReadableWithin(int fd, int within_ms) {
  pollfd waiting{fd, POLLIN, 0};
  return ::poll(&waiting, 1, within_ms) > 0;
}

Timer Make() {
  auto timer = Timer::Create();
  Expect(timer.has_value());
  return *std::move(timer);
}

void TestATimerThatIsNotArmedIsNeverReadable() {
  const Timer timer = Make();
  Expect(timer.Fd() >= 0);
  Expect(!ReadableWithin(timer.Fd(), 30));
}

void TestAnArmedTimerFiresOnceItsTimeIsUp() {
  const Timer timer = Make();
  timer.Arm(20);
  Expect(!ReadableWithin(timer.Fd(), 0));
  Expect(ReadableWithin(timer.Fd(), 1000));
}

void TestATimeBelowOneMillisecondIsOneMillisecond() {
  const Timer timer = Make();
  timer.Arm(-5);
  Expect(ReadableWithin(timer.Fd(), 1000));
}

void TestArmingAgainMovesTheTime() {
  const Timer timer = Make();
  timer.Arm(20);
  timer.Arm(2000);
  Expect(!ReadableWithin(timer.Fd(), 100));
}

void TestATimeOfSecondsIsKept() {
  const Timer timer = Make();
  timer.Arm(2500);
  Expect(!ReadableWithin(timer.Fd(), 200));
  timer.Arm(1);
  Expect(ReadableWithin(timer.Fd(), 1000));
}

void TestDisarmingCancelsAnArmedTimer() {
  const Timer timer = Make();
  timer.Arm(20);
  timer.Disarm();
  Expect(!ReadableWithin(timer.Fd(), 100));
}

void TestClearMakesAFiredTimerUnreadable() {
  const Timer timer = Make();
  timer.Arm(1);
  Expect(ReadableWithin(timer.Fd(), 1000));
  timer.Clear();
  Expect(!ReadableWithin(timer.Fd(), 30));
  // Clearing one that has not fired is not an error.
  timer.Clear();
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-include-cleaner)

int main() {
  TestATimerThatIsNotArmedIsNeverReadable();
  TestAnArmedTimerFiresOnceItsTimeIsUp();
  TestATimeBelowOneMillisecondIsOneMillisecond();
  TestArmingAgainMovesTheTime();
  TestATimeOfSecondsIsKept();
  TestDisarmingCancelsAnArmedTimer();
  TestClearMakesAFiredTimerUnreadable();
  return check_status();
}
