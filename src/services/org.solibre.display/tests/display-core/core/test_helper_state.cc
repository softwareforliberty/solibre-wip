// Covers: seat-helper-split R15, R16, R17
//
// What the core does when a helper's connection ends: the rule that tells a
// stop from a crash, an end judged undecided once a crash is survived, the 10
// seconds a link has from the core's start, and the 5 seconds it has from a
// crash.
#include "core/helper_state.h"

#include <cerrno>
#include <optional>

#include "../../../../../../tests/support/check.h"
#include "../../../../../../tests/support/cxx/expect.h"

// The times are in milliseconds and the cases' own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::HelperEnd;
using solibre::display::HelperState;
using solibre::display::JudgeEnd;
using solibre::testing::Expect;
using Ended = solibre::display::HelperState::EndedAs;

void TestAnEndAfterStoppingIsAStopWhateverTheProcessDid() {
  Expect(JudgeEnd(true, true) == HelperEnd::kStop);
  Expect(JudgeEnd(true, false) == HelperEnd::kStop);
}

void TestAnEndWithoutStoppingIsACrashOnlyWhenTheProcessEnded() {
  Expect(JudgeEnd(false, true) == HelperEnd::kCrash);
  Expect(JudgeEnd(false, false) == HelperEnd::kStop);
}

void TestAnEndBeforeSurviveIsAlwaysAStop() {
  HelperState state;
  Expect(state.Ended(false, 100) == Ended::kStop);
  Expect(state.Ended(true, 100) == Ended::kStop);
}

void TestAnEndWithStoppingIsAStopAfterSurviveToo() {
  HelperState state;
  state.Survive();
  Expect(state.Ended(true, 100) == Ended::kStop);
}

void TestAnEndWithoutStoppingAfterSurviveIsUndecided() {
  HelperState state;
  state.Survive();
  Expect(state.Ended(false, 100) == Ended::kUndecided);
}

void TestAnUndecidedEndGivesItsSecondFromWhenItWasFound() {
  HelperState state;
  state.Survive();
  Expect(state.Ended(false, 4000) == Ended::kUndecided);
  Expect(state.UndecidedUntil() == std::optional<double>(5000));
  static_cast<void>(state.Judged(false, 5000));
  Expect(!state.UndecidedUntil().has_value());
}

void TestAProcessThatEndedIsACrashAndOpensTheFiveSeconds() {
  HelperState state;
  state.Survive();
  static_cast<void>(state.Ended(false, 0));
  Expect(state.Judged(true, 0) == HelperEnd::kCrash);
  Expect(state.NextTry() == std::optional<double>(0));
  Expect(!state.TryFailed(4800, ENOENT).has_value());
  Expect(!state.TryFailed(4900, ENOENT).has_value());
  Expect(state.NextTry() == std::optional<double>(5000));
  const std::optional<int> gave_up = state.TryFailed(5000, ECONNREFUSED);
  Expect(gave_up == std::optional<int>(ECONNREFUSED));
  Expect(!state.NextTry().has_value());
}

void TestASecondThatRanOutWithTheProcessRunningIsAStopWithNoTries() {
  HelperState state;
  state.Survive();
  static_cast<void>(state.Ended(false, 100));
  Expect(state.Judged(false, 1100) == HelperEnd::kStop);
  Expect(!state.NextTry().has_value());
}

void TestTheCoreHasTenSecondsFromItsStartToConnect() {
  HelperState state;
  state.Start(1000);
  Expect(state.NextTry() == std::optional<double>(1000));
  Expect(!state.TryFailed(1000, ENOENT).has_value());
  Expect(state.NextTry() == std::optional<double>(1100));
  Expect(!state.TryFailed(10899, ENOENT).has_value());
  Expect(!state.TryFailed(10900, ENOENT).has_value());
  Expect(state.TryFailed(11000, ENOENT) == std::optional<int>(ENOENT));
  Expect(!state.NextTry().has_value());
}

void TestALinkThatStartsLateHasOnlyWhatIsLeftOfTheTenSeconds() {
  HelperState state;
  state.Start(0);
  // The first link took 9.95 seconds: the second gets one try and no wait.
  Expect(state.TryFailed(9950, ETIMEDOUT) == std::optional<int>(ETIMEDOUT));
}

void TestConnectedEndsTheTries() {
  HelperState state;
  state.Start(0);
  Expect(!state.TryFailed(100, ENOENT).has_value());
  state.Connected();
  Expect(!state.NextTry().has_value());
}

void TestACrashAfterAnotherCountsItsFiveSecondsFromItself() {
  HelperState state;
  state.Survive();
  static_cast<void>(state.Ended(false, 0));
  Expect(state.Judged(true, 100) == HelperEnd::kCrash);
  state.Connected();
  static_cast<void>(state.Ended(false, 19000));
  Expect(state.Judged(true, 20000) == HelperEnd::kCrash);
  Expect(!state.TryFailed(24900, ENOENT).has_value());
  Expect(state.TryFailed(25000, ENOENT) == std::optional<int>(ENOENT));
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestAnEndAfterStoppingIsAStopWhateverTheProcessDid();
  TestAnEndWithoutStoppingIsACrashOnlyWhenTheProcessEnded();
  TestAnEndBeforeSurviveIsAlwaysAStop();
  TestAnEndWithStoppingIsAStopAfterSurviveToo();
  TestAnEndWithoutStoppingAfterSurviveIsUndecided();
  TestAnUndecidedEndGivesItsSecondFromWhenItWasFound();
  TestAProcessThatEndedIsACrashAndOpensTheFiveSeconds();
  TestASecondThatRanOutWithTheProcessRunningIsAStopWithNoTries();
  TestTheCoreHasTenSecondsFromItsStartToConnect();
  TestALinkThatStartsLateHasOnlyWhatIsLeftOfTheTenSeconds();
  TestConnectedEndsTheTries();
  TestACrashAfterAnotherCountsItsFiveSecondsFromItself();
  return check_status();
}
