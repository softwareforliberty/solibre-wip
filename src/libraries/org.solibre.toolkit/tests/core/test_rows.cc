// Covers: toolkit-demo R42
//
// Which rows of a list the app builds and which it drops, from the rows it
// holds and the range the worker wants.
#include "core/rows.h"

#include <cstdint>
#include <set>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"

// The numbers are rows of a list.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::testing::Expect;
using solibre::toolkit::detail::RowsChange;
using solibre::toolkit::detail::RowsToChange;
using Rows = std::vector<std::uint32_t>;

void TestNothingHeldBuildsTheWholeRange() {
  const RowsChange change = RowsToChange({}, 3, 6);
  Expect(change.build == (Rows{3, 4, 5, 6}));
  Expect(change.drop.empty());
  // Covers: toolkit-parts R7: the count of the rows wanted, which a list's
  // pages follow.
  Expect(change.wanted == 4);
}

void TestAHeldRowInTheRangeIsNotBuiltAgain() {
  const RowsChange change = RowsToChange({4, 5}, 3, 6);
  Expect(change.build == (Rows{3, 6}));
  Expect(change.drop.empty());
}

void TestHeldRowsOutsideTheRangeAreDropped() {
  const RowsChange change = RowsToChange({0, 1, 2, 3, 4, 5, 6, 7, 8, 9}, 5, 7);
  Expect(change.build.empty());
  Expect(change.drop == (Rows{0, 1, 2, 3, 4, 8, 9}));
}

void TestRowsAreBuiltAndDroppedAtOnce() {
  const RowsChange change = RowsToChange({0, 1, 2, 3}, 2, 5);
  Expect(change.build == (Rows{4, 5}));
  Expect(change.drop == (Rows{0, 1}));
}

void TestAFirstAfterTheLastWantsNothingAndChangesNothing() {
  const RowsChange change = RowsToChange({1, 2}, 9, 4);
  Expect(change.build.empty());
  Expect(change.drop.empty());
  Expect(change.wanted == 0);
}

void TestTheRangeNeverReachesPastTheMostRowsAListHolds() {
  const RowsChange change = RowsToChange({}, 999998, 4000000000U);
  Expect(change.build == (Rows{999998, 999999}));
}

void TestARangeOfOneRow() {
  const RowsChange change = RowsToChange({7}, 7, 7);
  Expect(change.build.empty());
  Expect(change.drop.empty());
  Expect(RowsToChange({}, 7, 7).build == (Rows{7}));
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestNothingHeldBuildsTheWholeRange();
  TestAHeldRowInTheRangeIsNotBuiltAgain();
  TestHeldRowsOutsideTheRangeAreDropped();
  TestRowsAreBuiltAndDroppedAtOnce();
  TestAFirstAfterTheLastWantsNothingAndChangesNothing();
  TestTheRangeNeverReachesPastTheMostRowsAListHolds();
  TestARangeOfOneRow();
  return check_status();
}
