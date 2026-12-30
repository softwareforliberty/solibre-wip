// Covers: toolkit-demo R42
//
// The rows a list wants from its app: the shown rows, the range from one list
// height above them to one below, and the tracker that sends a range only
// when it holds a row the worker does not and has not been sent already.
#include "core/rows.h"

#include <cstdint>
#include <optional>
#include <set>

#include "../../../../../../tests/support/check.h"
#include "../../../../../../tests/support/cxx/expect.h"
#include "core/scene_tree.h"
#include "protocol/app.h"

// The numbers are the rows and heights of a list.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::HeldRows;
using solibre::display::ListProps;
using solibre::display::RowRange;
using solibre::display::RowsTracker;
using solibre::display::SceneTrees;
using solibre::display::ShownRows;
using solibre::display::WantedRows;
using solibre::testing::Expect;
namespace app = solibre::display::protocol::app;
using Held = std::set<std::uint32_t>;

// A list of `rows` rows of `height` units each.
ListProps ListOf(std::uint32_t rows, int height) {
  ListProps list;
  list.rows = rows;
  list.row_height = height;
  return list;
}

constexpr RowRange kTenRows{.first = 0, .last = 9};
const Held kTenHeld{0, 1, 2, 3, 4, 5, 6, 7, 8, 9};

void TestTheShownRowsAreTheOnesTheListsHeightShows() {
  Expect(ShownRows(ListOf(100, 20), 0, 100) ==
         (RowRange{.first = 0, .last = 4}));
}

void TestARowThatIsOnlyPartlyShownIsShown() {
  Expect(ShownRows(ListOf(100, 20), 30, 100) ==
         (RowRange{.first = 1, .last = 6}));
}

void TestTheShownRowsStopAtTheLastRow() {
  Expect(ShownRows(ListOf(3, 20), 0, 100) == (RowRange{.first = 0, .last = 2}));
}

void TestAListOfNoRowsOrNoHeightShowsAndWantsNothing() {
  Expect(!ShownRows(ListOf(0, 20), 0, 100).has_value());
  Expect(!WantedRows(ListOf(0, 20), 0, 100).has_value());
  Expect(!ShownRows(ListOf(10, 20), 0, 0).has_value());
  Expect(!WantedRows(ListOf(10, 20), 0, 0).has_value());
}

void TestTheWantedRowsReachOneListHeightAboveAndBelowTheShownRows() {
  // The shown rows 4 to 9 fill 80 to 200; a height of 100 more each way
  // wants -20 to 300, which is rows 0 to 14.
  Expect(WantedRows(ListOf(100, 20), 90, 100) ==
         (RowRange{.first = 0, .last = 14}));
  // The shown rows 10 to 14 fill 200 to 300: 100 to 400 is rows 5 to 19.
  Expect(WantedRows(ListOf(100, 20), 200, 100) ==
         (RowRange{.first = 5, .last = 19}));
}

void TestTheWantedRowsStartAtTheFirstRowAndStopAtTheLast() {
  Expect(WantedRows(ListOf(100, 20), 0, 100) ==
         (RowRange{.first = 0, .last = 9}));
  Expect(WantedRows(ListOf(8, 20), 0, 100) ==
         (RowRange{.first = 0, .last = 7}));
}

void TestTheRowsAListHoldsAreTheRowsOfItsChildren() {
  SceneTrees trees(1);
  Expect(trees
             .Apply(app::CreateWindow{.window = 1,
                                      .title = "t",
                                      .width = 100,
                                      .height = 100,
                                      .min_width = 64,
                                      .min_height = 64,
                                      .resizable = false})
             .has_value());
  Expect(trees
             .Apply(app::NodeAdd{.window = 1,
                                 .node = 1,
                                 .parent = 0,
                                 .kind = app::NodeKind::kList,
                                 .row = 0,
                                 .before = 0})
             .has_value());
  app::SetList set;
  set.window = 1;
  set.node = 1;
  set.rows = 10;
  set.row_height = 20;
  Expect(trees.Apply(set).has_value());
  Expect(trees
             .Apply(app::NodeAdd{.window = 1,
                                 .node = 2,
                                 .parent = 1,
                                 .kind = app::NodeKind::kText,
                                 .row = 5,
                                 .before = 0})
             .has_value());
  Expect(trees
             .Apply(app::NodeAdd{.window = 1,
                                 .node = 3,
                                 .parent = 1,
                                 .kind = app::NodeKind::kText,
                                 .row = 7,
                                 .before = 0})
             .has_value());
  (void)trees.Commit();
  Expect(HeldRows(trees.Committed(1)->tree, 1) == (Held{5, 7}));
}

void TestAFirstRangeWithARowNotHeldIsSent() {
  RowsTracker tracker;
  tracker.OnCommit(100, {});
  Expect(tracker.Due(kTenRows, {}) == kTenRows);
}

void TestARangeOfRowsAllHeldIsNeverSent() {
  RowsTracker tracker;
  tracker.OnCommit(100, kTenHeld);
  Expect(!tracker.Due(kTenRows, kTenHeld).has_value());
}

void TestTheSameRangeIsNotSentTwice() {
  RowsTracker tracker;
  tracker.OnCommit(100, {});
  Expect(tracker.Due(kTenRows, {}).has_value());
  Expect(!tracker.Due(kTenRows, {}).has_value());
}

void TestAnotherRangeIsSent() {
  RowsTracker tracker;
  tracker.OnCommit(100, {});
  Expect(tracker.Due(kTenRows, {}).has_value());
  Expect(tracker.Due(RowRange{.first = 3, .last = 12}, {}) ==
         (RowRange{.first = 3, .last = 12}));
}

void TestNothingWantedIsNeverSent() {
  RowsTracker tracker;
  tracker.OnCommit(0, {});
  Expect(!tracker.Due(std::nullopt, {}).has_value());
}

void TestACommitThatChangesTheRowCountMakesTheRangeDueAgain() {
  RowsTracker tracker;
  tracker.OnCommit(100, {});
  Expect(tracker.Due(kTenRows, {}).has_value());
  tracker.OnCommit(50, {});
  Expect(tracker.Due(kTenRows, {}) == kTenRows);
  Expect(!tracker.Due(kTenRows, {}).has_value());
}

void TestACommitThatRemovesARowMakesTheRangeDueAgain() {
  RowsTracker tracker;
  tracker.OnCommit(100, {2, 3});
  Expect(tracker.Due(kTenRows, {2, 3}).has_value());
  tracker.OnCommit(100, {2});
  Expect(tracker.Due(kTenRows, {2}) == kTenRows);
}

void TestACommitThatOnlyAddsRowsDoesNotMakeTheRangeDueAgain() {
  RowsTracker tracker;
  tracker.OnCommit(100, {});
  Expect(tracker.Due(kTenRows, {}).has_value());
  tracker.OnCommit(100, {0, 1, 2});
  Expect(!tracker.Due(kTenRows, {0, 1, 2}).has_value());
}

void TestADueAgainRangeWaitsForARowTheWorkerDoesNotHold() {
  RowsTracker tracker;
  tracker.OnCommit(100, {});
  Expect(tracker.Due(kTenRows, {}).has_value());
  tracker.OnCommit(50, kTenHeld);
  Expect(!tracker.Due(kTenRows, kTenHeld).has_value());
  Held missing = kTenHeld;
  missing.erase(9);
  tracker.OnCommit(50, missing);
  Expect(tracker.Due(kTenRows, missing) == kTenRows);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestTheShownRowsAreTheOnesTheListsHeightShows();
  TestARowThatIsOnlyPartlyShownIsShown();
  TestTheShownRowsStopAtTheLastRow();
  TestAListOfNoRowsOrNoHeightShowsAndWantsNothing();
  TestTheWantedRowsReachOneListHeightAboveAndBelowTheShownRows();
  TestTheWantedRowsStartAtTheFirstRowAndStopAtTheLast();
  TestTheRowsAListHoldsAreTheRowsOfItsChildren();
  TestAFirstRangeWithARowNotHeldIsSent();
  TestARangeOfRowsAllHeldIsNeverSent();
  TestTheSameRangeIsNotSentTwice();
  TestAnotherRangeIsSent();
  TestNothingWantedIsNeverSent();
  TestACommitThatChangesTheRowCountMakesTheRangeDueAgain();
  TestACommitThatRemovesARowMakesTheRangeDueAgain();
  TestACommitThatOnlyAddsRowsDoesNotMakeTheRangeDueAgain();
  TestADueAgainRangeWaitsForARowTheWorkerDoesNotHold();
  return check_status();
}
