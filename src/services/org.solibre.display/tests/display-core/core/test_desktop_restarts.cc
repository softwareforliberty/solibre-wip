// Covers: desktop R33; scene-workers R47
//
// The ends of a failing process: four within 60 seconds is "keeps failing",
// and the desktop starts again 1 second after each end until then.
#include "core/crash_count.h"
#include "core/desktop_restarts.h"

#include "../../../../../../tests/support/check.h"
#include "../../../../../../tests/support/cxx/expect.h"

// The times are the cases' own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::CrashCount;
using solibre::display::DesktopRestarts;
using solibre::testing::Expect;

void TestTheFourthEndWithin60SecondsOfTheFirstIsTheOneThatCounts() {
  CrashCount count;
  Expect(!count.Record(1000));
  Expect(!count.Record(20000));
  Expect(!count.Record(40000));
  Expect(count.Record(61000));
}

void TestTheFourthEndAfterTheWindowDoesNotCount() {
  CrashCount count;
  Expect(!count.Record(1000));
  Expect(!count.Record(20000));
  Expect(!count.Record(40000));
  Expect(!count.Record(61001));
  // The window now runs from the second end.
  Expect(count.Record(70000));
}

void TestOnlyTheLastFourEndsAreKept() {
  CrashCount count;
  for (CrashCount::Millis at = 0; at < 10; ++at) {
    Expect(!count.Record(at * 100000));
  }
  Expect(!count.Record(1000000));
  Expect(!count.Record(1000001));
  Expect(!count.Record(1000002));
  Expect(count.Record(1000003));
}

void TestClearForgetsTheEnds() {
  CrashCount count;
  Expect(!count.Record(1));
  Expect(!count.Record(2));
  Expect(!count.Record(3));
  count.Clear();
  Expect(!count.Record(4));
}

void TestTheDesktopStartsAgainOneSecondAfterAnEnd() {
  DesktopRestarts restarts;
  Expect(!restarts.Deadline().has_value() && !restarts.Due(5000));
  Expect(restarts.Ended(5000) == DesktopRestarts::End::kRestart);
  Expect(restarts.Deadline() == 6000);
  Expect(!restarts.Due(5999) && restarts.Due(6000) && restarts.Due(9000));
  restarts.Restarted();
  Expect(!restarts.Deadline().has_value() && !restarts.Due(9000));
}

void TestTheFourthEndInAMinuteSaysItKeepsFailingOnceAndStartsNothing() {
  DesktopRestarts restarts;
  Expect(restarts.Ended(1000) == DesktopRestarts::End::kRestart);
  restarts.Restarted();
  Expect(restarts.Ended(3000) == DesktopRestarts::End::kRestart);
  restarts.Restarted();
  Expect(restarts.Ended(5000) == DesktopRestarts::End::kRestart);
  restarts.Restarted();
  Expect(restarts.Ended(7000) == DesktopRestarts::End::kKeepsFailing);
  Expect(!restarts.Deadline().has_value() && !restarts.Due(100000));
  Expect(restarts.GivenUp());
  Expect(restarts.Ended(9000) == DesktopRestarts::End::kGivenUp);
  Expect(!restarts.Deadline().has_value());
}

void TestEndsHalfAMinuteApartNeverGiveUp() {
  DesktopRestarts restarts;
  for (DesktopRestarts::Millis at = 0; at < 8; ++at) {
    Expect(restarts.Ended(at * 30000) == DesktopRestarts::End::kRestart);
    restarts.Restarted();
  }
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestTheFourthEndWithin60SecondsOfTheFirstIsTheOneThatCounts();
  TestTheFourthEndAfterTheWindowDoesNotCount();
  TestOnlyTheLastFourEndsAreKept();
  TestClearForgetsTheEnds();
  TestTheDesktopStartsAgainOneSecondAfterAnEnd();
  TestTheFourthEndInAMinuteSaysItKeepsFailingOnceAndStartsNothing();
  TestEndsHalfAMinuteApartNeverGiveUp();
  return check_status();
}
