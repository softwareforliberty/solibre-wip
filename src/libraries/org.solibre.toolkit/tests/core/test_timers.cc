// Covers: toolkit-demo R55
//
// `After`'s queue: a function runs once its delay has passed, never before, in
// the order of their deadlines and, for equal ones, of their calls.
#include "core/timers.h"

#include <chrono>
#include <functional>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../fake_platform.h"

// The numbers are milliseconds.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::testing::Expect;
using solibre::toolkit::detail::Timers;
using solibre::toolkit::testing::FakePlatform;
using std::chrono::milliseconds;

void TestNothingWaitingHasNoDeadline() {
  FakePlatform platform;
  const Timers timers(platform.Time());

  Expect(!timers.Next().has_value());
}

void TestAFunctionIsDueOnceItsDelayHasPassedAndNotBefore() {
  FakePlatform platform;
  Timers timers(platform.Time());
  int ran = 0;
  timers.After(milliseconds{100}, [&] { ++ran; });

  Expect(timers.Next() == platform.Now() + milliseconds{100});
  platform.Advance(milliseconds{99});
  Expect(timers.TakeDue().empty());
  platform.Advance(milliseconds{1});
  auto due = timers.TakeDue();
  Expect(due.size() == 1);
  due.at(0)();
  Expect(ran == 1);
  Expect(!timers.Next().has_value());
  Expect(timers.TakeDue().empty());
}

void TestDueFunctionsComeInTheOrderOfTheirDeadlinesThenTheirCalls() {
  FakePlatform platform;
  Timers timers(platform.Time());
  std::vector<int> order;
  timers.After(milliseconds{50}, [&] { order.push_back(3); });
  timers.After(milliseconds{10}, [&] { order.push_back(1); });
  timers.After(milliseconds{10}, [&] { order.push_back(2); });
  timers.After(milliseconds{500}, [&] { order.push_back(9); });
  platform.Advance(milliseconds{60});

  Expect(timers.Next() == platform.Now() - milliseconds{50});
  for (const auto &function : timers.TakeDue()) {
    function();
  }
  Expect((order == std::vector<int>{1, 2, 3}));
  Expect(timers.Next() == platform.Now() + milliseconds{440});
}

void TestADelayIsFromTheTimeOfTheCall() {
  FakePlatform platform;
  Timers timers(platform.Time());
  platform.Advance(milliseconds{1000});
  timers.After(milliseconds{5}, [] {});

  Expect(timers.Next() == platform.Now() + milliseconds{5});
}

// Covers: status-bar-timer-cancel R1
void TestACancelledTimerNeverRunsAndNextStopsCountingIt() {
  FakePlatform platform;
  Timers timers(platform.Time());
  int ran = 0;
  const auto early = timers.After(milliseconds{10}, [&] { ++ran; });
  timers.After(milliseconds{50}, [] {});

  timers.Cancel(early);

  Expect(timers.Next() == platform.Now() + milliseconds{50});
  platform.Advance(milliseconds{20});
  Expect(timers.TakeDue().empty());
  Expect(ran == 0);
}

// Covers: status-bar-timer-cancel R1
void TestTheOthersKeepTheirOrderAndDeadlinesTiesIncluded() {
  FakePlatform platform;
  Timers timers(platform.Time());
  std::vector<int> order;
  timers.After(milliseconds{10}, [&] { order.push_back(1); });
  const auto middle =
      timers.After(milliseconds{10}, [&] { order.push_back(2); });
  timers.After(milliseconds{10}, [&] { order.push_back(3); });
  timers.After(milliseconds{5}, [&] { order.push_back(0); });

  timers.Cancel(middle);

  Expect(timers.Next() == platform.Now() + milliseconds{5});
  platform.Advance(milliseconds{10});
  for (const auto &function : timers.TakeDue()) {
    function();
  }
  Expect((order == std::vector<int>{0, 1, 3}));
}

// Covers: status-bar-timer-cancel R2
void TestCancellingATimerThatHasGoneCancelsNoOther() {
  FakePlatform platform;
  Timers timers(platform.Time());
  int ran = 0;
  const auto first = timers.After(milliseconds{10}, [&] { ++ran; });
  const auto second = timers.After(milliseconds{20}, [&] { ++ran; });
  timers.After(milliseconds{30}, [&] { ++ran; });
  platform.Advance(milliseconds{10});
  const auto taken = timers.TakeDue();
  Expect(taken.size() == 1);

  timers.Cancel(first);
  timers.Cancel(second);
  timers.Cancel(second);

  Expect(timers.Next() == platform.Now() + milliseconds{20});
  platform.Advance(milliseconds{20});
  Expect(timers.TakeDue().size() == 1);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestNothingWaitingHasNoDeadline();
  TestAFunctionIsDueOnceItsDelayHasPassedAndNotBefore();
  TestDueFunctionsComeInTheOrderOfTheirDeadlinesThenTheirCalls();
  TestADelayIsFromTheTimeOfTheCall();
  TestACancelledTimerNeverRunsAndNextStopsCountingIt();
  TestTheOthersKeepTheirOrderAndDeadlinesTiesIncluded();
  TestCancellingATimerThatHasGoneCancelsNoOther();
  return check_status();
}
