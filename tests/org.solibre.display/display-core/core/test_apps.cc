// Covers: scene-workers R17, R23, R47
//
// The app connections the core holds: the limit of 16, the session number of
// each next worker, the crashes that count, and the windows awaited again.
#include "core/apps.h"

#include <cstddef>
#include <cstdint>
#include <vector>

#include "../../../support/check.h"
#include "../../../support/cxx/expect.h"
#include "core/windows.h"

// The times and counts are the cases' own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::AppId;
using solibre::display::AppTable;
using solibre::testing::Expect;

// A new app, which the table must have room for.
AppId NewApp(AppTable &table) {
  const auto app = table.Add(100);
  Expect(app.has_value());
  return app.value_or(0);
}

void TestTheSeventeenthAppIsRefusedAndARemovedOneMakesRoom() {
  AppTable table;
  AppId first = 0;
  for (std::size_t count = 0; count < 16; ++count) {
    const AppId app = NewApp(table);
    if (count == 0) {
      first = app;
    }
  }
  Expect(!table.Add(100).has_value());
  Expect(table.Size() == 16);
  table.Remove(first);
  Expect(table.Find(first) == nullptr);
  Expect(table.Add(100).has_value());
}

void TestAnAppKeepsThePidOfItsPeer() {
  AppTable table;
  const auto first = table.Add(321);
  const auto second = table.Add(654);
  Expect(table.Find(first.value_or(0))->peer_pid == 321);
  Expect(table.Find(second.value_or(0))->peer_pid == 654);
}

void TestTheSessionNumberCountsTheWorkersStarted() {
  AppTable table;
  const auto app = NewApp(table);
  const auto other = NewApp(table);
  Expect(table.NextSession(app) == 0);
  Expect(table.NextSession(app) == 1);
  Expect(table.NextSession(other) == 0);
  Expect(table.NextSession(99) == 0);
}

// An app that has crashed three times, at 1, 20 and 40 seconds.
AppId CrashedThreeTimes(AppTable &table) {
  const AppId app = NewApp(table);
  Expect(!table.RecordCrash(app, 1000));
  Expect(!table.RecordCrash(app, 20000));
  Expect(!table.RecordCrash(app, 40000));
  return app;
}

void TestAFourthCrashWithinAMinuteOfTheFirstOfThreeIsTheLast() {
  AppTable table;
  const AppId app = CrashedThreeTimes(table);
  Expect(table.RecordCrash(app, 61000));
}

void TestACrashMoreThanAMinuteAfterTheFirstOfThreeIsNotTheLast() {
  AppTable table;
  const AppId app = CrashedThreeTimes(table);
  Expect(!table.RecordCrash(app, 61001));
  // The oldest is dropped, so the next four are judged from the second.
  Expect(table.RecordCrash(app, 70000));
}

void TestOnlyTheLastFourCrashesAreKept() {
  AppTable table;
  const auto app = NewApp(table);
  for (std::int64_t at = 0; at < 100; ++at) {
    (void)table.RecordCrash(app, at * 100000);
  }
  // The old crashes are far behind: three recent ones are not too many, and a
  // fourth within the minute is.
  const std::int64_t recent = std::int64_t{100} * 100000;
  Expect(!table.RecordCrash(app, recent));
  Expect(!table.RecordCrash(app, recent + 1));
  Expect(!table.RecordCrash(app, recent + 2));
  Expect(table.RecordCrash(app, recent + 3));
}

void TestACrashOfAnAppTheTableDoesNotHoldIsNoCrashTooMany() {
  AppTable table;
  Expect(!table.RecordCrash(99, 5));
}

void TestAwaitedWindowsExpireTogetherAndOneCreatedAgainDoesNot() {
  AppTable table;
  const auto app = NewApp(table);
  Expect(!table.NextDeadline().has_value());
  table.AwaitWindows(app, {1, 2, 3}, 1000);
  Expect(table.NextDeadline() == 6000);
  table.Recreated(app, 2);
  Expect(table.TakeExpired(5999).empty());
  const auto expired = table.TakeExpired(6000);
  Expect(expired.size() == 2);
  Expect(expired.at(0).app == app && expired.at(0).window == 1);
  Expect(expired.at(1).window == 3);
  Expect(!table.NextDeadline().has_value());
  Expect(table.TakeExpired(99999).empty());
}

void TestAwaitingAgainReplacesTheWindowsAwaitedBefore() {
  AppTable table;
  const auto app = NewApp(table);
  table.AwaitWindows(app, {1, 2}, 0);
  table.AwaitWindows(app, {3}, 1000);
  const auto expired = table.TakeExpired(6000);
  Expect(expired.size() == 1);
  Expect(expired.at(0).window == 3);
}

void TestTheNextDeadlineIsTheEarliestOfEveryAppsWindows() {
  AppTable table;
  const auto first = NewApp(table);
  const auto second = NewApp(table);
  table.AwaitWindows(first, {1}, 3000);
  table.AwaitWindows(second, {1, 2}, 1000);
  Expect(table.NextDeadline() == 6000);
  table.Recreated(second, 1);
  table.Recreated(second, 2);
  Expect(table.NextDeadline() == 8000);
}

void TestAwaitingForAnAppThatIsGoneChangesNothing() {
  AppTable table;
  table.AwaitWindows(5, {1}, 0);
  table.Recreated(5, 1);
  Expect(!table.NextDeadline().has_value());
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestTheSeventeenthAppIsRefusedAndARemovedOneMakesRoom();
  TestAnAppKeepsThePidOfItsPeer();
  TestTheSessionNumberCountsTheWorkersStarted();
  TestAFourthCrashWithinAMinuteOfTheFirstOfThreeIsTheLast();
  TestACrashMoreThanAMinuteAfterTheFirstOfThreeIsNotTheLast();
  TestOnlyTheLastFourCrashesAreKept();
  TestACrashOfAnAppTheTableDoesNotHoldIsNoCrashTooMany();
  TestAwaitedWindowsExpireTogetherAndOneCreatedAgainDoesNot();
  TestAwaitingAgainReplacesTheWindowsAwaitedBefore();
  TestTheNextDeadlineIsTheEarliestOfEveryAppsWindows();
  TestAwaitingForAnAppThatIsGoneChangesNothing();
  return check_status();
}
