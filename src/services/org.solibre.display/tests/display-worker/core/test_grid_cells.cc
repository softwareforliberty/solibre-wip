// Covers: spreadsheet R33
//
// A grid's cells in the worker: a group of cell sets kept as they arrive, and
// applied to the table whole or not at all, the table's growth the only
// allocation of the apply.
#include "core/grid_cells.h"

#include <cstddef>
#include <cstdint>
#include <string>

#include "../../../../../../tests/support/check.h"
#include "../../../../../../tests/support/cxx/expect.h"
#include "protocol/app.h"
#include "scene/grid_geometry.h"
#include "tracking_allocator.h"

// The numbers are the cases' cells and sizes.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::GridCells;
using solibre::display::GridGroup;
using solibre::display::IsNumberText;
using solibre::display::scene::CellPos;
using solibre::display::testing::TrackingAllocator;
using solibre::testing::Expect;
namespace app = solibre::display::protocol::app;

constexpr app::CellKind kStart = app::CellKind::kStart;
constexpr app::CellKind kEnd = app::CellKind::kEnd;
constexpr app::CellKind kNumber = app::CellKind::kNumber;

// The text and kind of a cell as held, or `none` for an unset one.
std::string Held(const GridCells &cells, std::uint32_t row,
                 std::uint32_t column) {
  const auto held = cells.At(CellPos{.row = row, .column = column});
  if (!held) {
    return "none";
  }
  return std::string(held->text) + "/" +
         std::to_string(static_cast<int>(held->kind));
}

void TestAGroupSetsEachOfItsCells() {
  TrackingAllocator allocator;
  GridCells cells(allocator);
  GridGroup group(allocator);
  Expect(group.Add({.row = 0, .column = 0, .kind = kStart, .text = "one"}));
  Expect(group.Add({.row = 3, .column = 2, .kind = kNumber, .text = "2.5"}));
  Expect(group.Size() == 2);
  Expect(cells.Apply(group));
  Expect(Held(cells, 0, 0) == "one/0");
  Expect(Held(cells, 3, 2) == "2.5/2");
  Expect(Held(cells, 1, 1) == "none");
  Expect(cells.Size() == 2);
}

void TestAppliedTextsMoveOutOfTheGroupAndNothingIsCopied() {
  TrackingAllocator allocator;
  GridCells cells(allocator);
  GridGroup group(allocator);
  Expect(group.Add({.row = 0, .column = 0, .kind = kStart, .text = "text"}));
  const std::size_t before = allocator.Live();
  Expect(cells.Apply(group));
  // The table is the one new block; the text and the group's array are
  // given back or kept, never copied.
  Expect(group.Size() == 0);
  Expect(allocator.Live() <= before + 1);
}

void TestALaterSetOfACellWinsWithinAGroup() {
  TrackingAllocator allocator;
  GridCells cells(allocator);
  GridGroup group(allocator);
  Expect(group.Add({.row = 1, .column = 1, .kind = kStart, .text = "a"}));
  Expect(group.Add({.row = 1, .column = 1, .kind = kEnd, .text = "b"}));
  Expect(cells.Apply(group));
  Expect(Held(cells, 1, 1) == "b/1");
  Expect(cells.Size() == 1);
}

void TestAnEmptyTextClearsTheCell() {
  TrackingAllocator allocator;
  GridCells cells(allocator);
  GridGroup first(allocator);
  Expect(first.Add({.row = 2, .column = 2, .kind = kStart, .text = "x"}));
  Expect(cells.Apply(first));
  GridGroup second(allocator);
  Expect(second.Add({.row = 2, .column = 2, .kind = kStart, .text = ""}));
  Expect(cells.Apply(second));
  Expect(Held(cells, 2, 2) == "none");
  Expect(cells.Size() == 0);
  Expect(cells.Bytes() == 0);
}

void TestASetOverAHeldCellReplacesItsTextAndKind() {
  TrackingAllocator allocator;
  GridCells cells(allocator);
  GridGroup first(allocator);
  Expect(
      first.Add({.row = 0, .column = 5, .kind = kStart, .text = "long text"}));
  Expect(cells.Apply(first));
  GridGroup second(allocator);
  Expect(second.Add({.row = 0, .column = 5, .kind = kNumber, .text = "7"}));
  Expect(cells.Apply(second));
  Expect(Held(cells, 0, 5) == "7/2");
  Expect(cells.Bytes() == 1);
  Expect(cells.Size() == 1);
}

void TestTheTableGrowsWithManyCells() {
  TrackingAllocator allocator;
  GridCells cells(allocator);
  for (std::uint32_t batch = 0; batch < 10; ++batch) {
    GridGroup group(allocator);
    for (std::uint32_t i = 0; i < 100; ++i) {
      Expect(group.Add({.row = batch * 100 + i,
                        .column = i % 26,
                        .kind = kStart,
                        .text = "c"}));
    }
    Expect(cells.Apply(group));
  }
  Expect(cells.Size() == 1000);
  Expect(Held(cells, 999, 99 % 26) == "c/0");
  Expect(Held(cells, 500, 0) == "c/0");
}

void TestAGroupWhoseAddFailedIsRefusedAndChangesNothing() {
  TrackingAllocator allocator;
  GridCells cells(allocator);
  GridGroup base(allocator);
  Expect(base.Add({.row = 0, .column = 0, .kind = kStart, .text = "keep"}));
  Expect(cells.Apply(base));
  GridGroup group(allocator);
  Expect(group.Add({.row = 1, .column = 1, .kind = kStart, .text = "x"}));
  allocator.FailFrom(0);
  Expect(!group.Add({.row = 2, .column = 2, .kind = kStart, .text = "y"}));
  allocator.FailNone();
  Expect(group.Refused());
  // Once refused, a group takes no more, and never applies.
  Expect(!group.Add({.row = 3, .column = 3, .kind = kStart, .text = "z"}));
  Expect(!cells.Apply(group));
  Expect(Held(cells, 0, 0) == "keep/0");
  Expect(Held(cells, 1, 1) == "none");
  group.Clear();
  Expect(!group.Refused());
  Expect(group.Size() == 0);
}

// Every allocation of building a group failing in turn leaves the group
// refused and gives all it took back.
void TestEveryAllocationOfAddFailingInTurnFreesAll() {
  for (std::size_t failing = 0; failing < 40; ++failing) {
    TrackingAllocator allocator;
    {
      GridGroup group(allocator);
      allocator.FailAt(failing);
      bool all = true;
      for (std::uint32_t i = 0; i < 20; ++i) {
        all = group.Add(
                  {.row = i, .column = 0, .kind = kStart, .text = "text"}) &&
              all;
      }
      allocator.FailNone();
      Expect(all == !group.Refused());
    }
    Expect(allocator.Live() == 0);
  }
}

// Every allocation of an apply failing in turn changes no cell and leaks
// nothing, and the group still holds its cells for the next try.
void TestEveryAllocationOfApplyFailingInTurnChangesNothing() {
  for (std::size_t failing = 0; failing < 4; ++failing) {
    TrackingAllocator allocator;
    {
      GridCells cells(allocator);
      GridGroup old(allocator);
      for (std::uint32_t i = 0; i < 5; ++i) {
        Expect(old.Add({.row = i, .column = 0, .kind = kStart, .text = "old"}));
      }
      Expect(cells.Apply(old));
      GridGroup group(allocator);
      for (std::uint32_t i = 0; i < 40; ++i) {
        Expect(group.Add({.row = i, .column = 0, .kind = kEnd, .text = "new"}));
      }
      allocator.FailAt(failing);
      const bool applied = cells.Apply(group);
      allocator.FailNone();
      if (!applied) {
        Expect(Held(cells, 0, 0) == "old/0");
        Expect(Held(cells, 39, 0) == "none");
        Expect(cells.Size() == 5);
        Expect(group.Size() == 40);
        Expect(cells.Apply(group));
      }
      Expect(Held(cells, 39, 0) == "new/1");
      Expect(cells.Size() == 40);
    }
    Expect(allocator.Live() == 0);
  }
}

void TestAnApplyAllocatesOnlyTheTablesGrowth() {
  TrackingAllocator allocator;
  GridCells cells(allocator);
  GridGroup group(allocator);
  for (std::uint32_t i = 0; i < 30; ++i) {
    Expect(group.Add({.row = i, .column = 0, .kind = kStart, .text = "t"}));
  }
  allocator.FailNone();
  Expect(cells.Apply(group));
  // One block for the table, none for a text.
  Expect(allocator.Allocations() == 1);
  GridGroup again(allocator);
  for (std::uint32_t i = 0; i < 30; ++i) {
    Expect(again.Add({.row = i, .column = 0, .kind = kStart, .text = "u"}));
  }
  allocator.FailNone();
  Expect(cells.Apply(again));
  // Over cells already held, the table has room and no block is made.
  Expect(allocator.Allocations() == 0);
}

void TestDropPastRemovesTheGroupsCellsOutsideTheNewSize() {
  TrackingAllocator allocator;
  GridCells cells(allocator);
  GridGroup group(allocator);
  Expect(group.Add({.row = 0, .column = 0, .kind = kStart, .text = "in"}));
  Expect(group.Add({.row = 5, .column = 0, .kind = kStart, .text = "row out"}));
  Expect(
      group.Add({.row = 0, .column = 5, .kind = kStart, .text = "column out"}));
  Expect(group.Add({.row = 4, .column = 4, .kind = kStart, .text = "edge"}));
  group.DropPast(5, 5);
  Expect(group.Size() == 2);
  Expect(cells.Apply(group));
  Expect(Held(cells, 0, 0) == "in/0");
  Expect(Held(cells, 4, 4) == "edge/0");
  Expect(Held(cells, 5, 0) == "none");
  Expect(Held(cells, 0, 5) == "none");
}

void TestResizeDropsHeldCellsPastTheSizeAndAllocatesNothing() {
  TrackingAllocator allocator;
  GridCells cells(allocator);
  GridGroup group(allocator);
  for (std::uint32_t row = 0; row < 10; ++row) {
    Expect(group.Add({.row = row, .column = row, .kind = kStart, .text = "d"}));
  }
  Expect(cells.Apply(group));
  allocator.FailFrom(0);
  cells.Resize(4, 7);
  allocator.FailNone();
  Expect(cells.Size() == 4);
  Expect(Held(cells, 3, 3) == "d/0");
  Expect(Held(cells, 4, 4) == "none");
  Expect(cells.Bytes() == 4);
}

void TestAShrinkOfAFullTableThenAGroupStillApplies() {
  TrackingAllocator allocator;
  {
    GridCells cells(allocator);
    for (std::uint32_t batch = 0; batch < 20; ++batch) {
      GridGroup group(allocator);
      for (std::uint32_t i = 0; i < 100; ++i) {
        Expect(group.Add({.row = batch * 100 + i,
                          .column = 0,
                          .kind = kStart,
                          .text = "full"}));
      }
      Expect(cells.Apply(group));
    }
    Expect(cells.Size() == 2000);
    cells.Resize(10, 1);
    Expect(cells.Size() == 10);
    GridGroup group(allocator);
    for (std::uint32_t i = 0; i < 10; ++i) {
      Expect(group.Add({.row = i, .column = 0, .kind = kEnd, .text = "after"}));
    }
    Expect(cells.Apply(group));
    Expect(Held(cells, 9, 0) == "after/1");
    Expect(cells.Size() == 10);
    Expect(Held(cells, 10, 0) == "none");
  }
  Expect(allocator.Live() == 0);
}

void TestAGroupAndATableGiveEverythingBack() {
  TrackingAllocator allocator;
  {
    GridCells cells(allocator);
    GridGroup group(allocator);
    Expect(
        group.Add({.row = 0, .column = 0, .kind = kStart, .text = "applied"}));
    Expect(cells.Apply(group));
    GridGroup unapplied(allocator);
    Expect(unapplied.Add(
        {.row = 1, .column = 1, .kind = kStart, .text = "never applied"}));
  }
  Expect(allocator.Live() == 0);
  Expect(allocator.LiveBytes() == 0);
}

void TestAGroupListsItsCellsInOrder() {
  TrackingAllocator allocator;
  GridGroup group(allocator);
  Expect(group.Add({.row = 4, .column = 1, .kind = kStart, .text = "a"}));
  Expect(group.Add({.row = 0, .column = 9, .kind = kEnd, .text = ""}));
  const auto cells = group.Cells();
  Expect(cells.size() == 2);
  Expect(cells.at(0) == CellPos{.row = 4, .column = 1} &&
         cells.at(1) == CellPos{.row = 0, .column = 9});
}

void TestNumberSyntaxIsAFiniteNumberAndNothingElse() {
  for (const char *good :
       {"0", "-1", "+1.5", ".5", "5.", "1e10", "-1.5E-3", "1e308", "1E+2",
        "00012", "123456789012345678901234567890"}) {
    Expect(IsNumberText(good));
  }
  for (const char *bad :
       {"", "abc", "1e999", "-1e999", "1.2.3", "e5", "--1", " 1", "1 ", "0x10",
        "inf", "nan", "1e", "1e+", ".", "-", "+", "1,5", "1_0"}) {
    Expect(!IsNumberText(bad));
  }
  Expect(!IsNumberText(std::string(300, '1')));
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestAGroupSetsEachOfItsCells();
  TestAppliedTextsMoveOutOfTheGroupAndNothingIsCopied();
  TestALaterSetOfACellWinsWithinAGroup();
  TestAnEmptyTextClearsTheCell();
  TestASetOverAHeldCellReplacesItsTextAndKind();
  TestTheTableGrowsWithManyCells();
  TestAGroupWhoseAddFailedIsRefusedAndChangesNothing();
  TestEveryAllocationOfAddFailingInTurnFreesAll();
  TestEveryAllocationOfApplyFailingInTurnChangesNothing();
  TestAnApplyAllocatesOnlyTheTablesGrowth();
  TestDropPastRemovesTheGroupsCellsOutsideTheNewSize();
  TestResizeDropsHeldCellsPastTheSizeAndAllocatesNothing();
  TestAShrinkOfAFullTableThenAGroupStillApplies();
  TestAGroupAndATableGiveEverythingBack();
  TestAGroupListsItsCellsInOrder();
  TestNumberSyntaxIsAFiniteNumberAndNothingElse();
  return check_status();
}
