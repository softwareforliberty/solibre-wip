// Covers: spreadsheet R10, R49
//
// Which formulas read a cell: a list per cell for a reference, a segment tree
// per column for a range, so a range costs its columns and a few nodes each
// and never its cells; and that putting back what was removed can't fail.
#include "core/dependency_index.h"

#include <algorithm>
#include <cstdint>
#include <vector>

#include <solibre/memory/memory.h>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../../tests/support/cxx/failing_memory.h"
#include "core/formula.h"

// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,cppcoreguidelines-avoid-c-arrays,modernize-avoid-c-arrays,cppcoreguidelines-pro-bounds-constant-array-index,bugprone-unchecked-optional-access,misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes,google-runtime-int,modernize-raw-string-literal,readability-identifier-naming,modernize-use-nodiscard)
namespace {

using solibre::memory::HeapMemory;
using solibre::spreadsheet::CellBox;
using solibre::spreadsheet::DependencyIndex;
using solibre::testing::Expect;
using solibre::testing::FailingMemory;

// Every reader of a cell, through all the nodes on its way to the root.
std::vector<std::uint32_t> ReadersOf(const DependencyIndex &index, int row,
                                     int column) {
  std::vector<std::uint32_t> all;
  for (int level = 0; level < DependencyIndex::kLevels; ++level) {
    for (const std::uint32_t reader : index.Readers(row, column, level)) {
      all.push_back(reader);
    }
  }
  std::ranges::sort(all);
  return all;
}

CellBox Ref(int row, int column) {
  return {.row_first = row,
          .row_last = row,
          .column_first = column,
          .column_last = column,
          .range = false};
}

CellBox Range(int row_first, int row_last, int column_first, int column_last) {
  return {.row_first = row_first,
          .row_last = row_last,
          .column_first = column_first,
          .column_last = column_last,
          .range = true};
}

void TestAReferenceIsReadByItsFormulaAlone() {
  DependencyIndex index(HeapMemory());
  const CellBox reads[] = {Ref(0, 0)};
  Expect(index.Add(reads, 7));
  Expect(ReadersOf(index, 0, 0) == (std::vector<std::uint32_t>{7}));
  Expect(ReadersOf(index, 1, 0).empty());
  Expect(ReadersOf(index, 0, 1).empty());
}

void TestARangeIsReadAtEveryCellInsideItAndNoneOutside() {
  DependencyIndex index(HeapMemory());
  const CellBox reads[] = {Range(2, 998, 3, 5)};
  Expect(index.Add(reads, 9));
  for (const int row : {2, 3, 500, 997, 998}) {
    for (const int column : {3, 4, 5}) {
      Expect(ReadersOf(index, row, column) == (std::vector<std::uint32_t>{9}));
    }
  }
  for (const int row : {0, 1, 999}) {
    Expect(ReadersOf(index, row, 4).empty());
  }
  Expect(ReadersOf(index, 500, 2).empty());
  Expect(ReadersOf(index, 500, 6).empty());
}

void TestARangeCostsFewEntriesNotItsCells() {
  DependencyIndex index(HeapMemory());
  const CellBox reads[] = {Range(0, 999, 0, 25)};
  Expect(index.Add(reads, 1));
  // Every cell of the sheet sees the formula once, but the formula was
  // recorded in a few nodes a column: one cell's way to the root meets it
  // in one node.
  int meetings = 0;
  for (int level = 0; level < DependencyIndex::kLevels; ++level) {
    meetings += static_cast<int>(index.Readers(123, 7, level).size());
  }
  Expect(meetings == 1);
}

void TestTheSameFormulaTwiceIsReadTwiceAndRemovedTwice() {
  DependencyIndex index(HeapMemory());
  const CellBox reads[] = {Ref(4, 4), Ref(4, 4), Range(0, 9, 4, 4)};
  Expect(index.Add(reads, 3));
  Expect(ReadersOf(index, 4, 4).size() == 3);
  index.Remove(reads, 3);
  Expect(ReadersOf(index, 4, 4).empty());
  Expect(ReadersOf(index, 0, 4).empty());
}

void TestRemovingOneFormulaKeepsTheOthers() {
  DependencyIndex index(HeapMemory());
  const CellBox reads[] = {Ref(1, 1)};
  Expect(index.Add(reads, 1));
  Expect(index.Add(reads, 2));
  Expect(index.Add(reads, 3));
  index.Remove(reads, 2);
  Expect(ReadersOf(index, 1, 1) == (std::vector<std::uint32_t>{1, 3}));
}

void TestAnAddThatCannotBeHeldChangesNothing() {
  FailingMemory counter;
  const CellBox reads[] = {Ref(0, 0), Range(0, 40, 1, 3), Ref(5, 25)};
  {
    DependencyIndex index(counter);
    Expect(index.Add(reads, 1));
  }
  const long allocations = counter.count();
  Expect(allocations > 2);
  for (long at = 0; at < allocations; ++at) {
    FailingMemory memory;
    DependencyIndex index(memory);
    const CellBox existing[] = {Ref(0, 0)};
    Expect(index.Add(existing, 9));
    memory.FailFrom(at);
    const bool added = index.Add(reads, 1);
    if (!added) {
      // Nothing of the failed add is left.
      Expect(ReadersOf(index, 0, 0) == (std::vector<std::uint32_t>{9}));
      Expect(ReadersOf(index, 20, 2).empty());
      Expect(ReadersOf(index, 5, 25).empty());
    }
  }
}

void TestPuttingBackWhatWasRemovedNeverFails() {
  FailingMemory memory;
  DependencyIndex index(memory);
  const CellBox old_reads[] = {Ref(0, 0), Range(10, 900, 2, 6)};
  const CellBox new_reads[] = {Ref(3, 3), Range(0, 999, 0, 25)};
  Expect(index.Add(old_reads, 5));
  index.Remove(old_reads, 5);
  Expect(index.Add(new_reads, 5));
  index.Remove(new_reads, 5);
  // The lists kept their room, so putting the old entries back needs none.
  memory.FailFrom(0);
  Expect(index.Add(old_reads, 5));
  Expect(memory.count() == 0);
  Expect(ReadersOf(index, 0, 0) == (std::vector<std::uint32_t>{5}));
  Expect(ReadersOf(index, 500, 4) == (std::vector<std::uint32_t>{5}));
  Expect(ReadersOf(index, 3, 3).empty());
}

void TestAnIndexNobodyReadsCostsNoMemory() {
  FailingMemory memory;
  {
    const DependencyIndex index(memory);
    Expect(memory.count() == 0);
    Expect(index.Readers(5, 5, 0).empty());
    Expect(index.Readers(999, 25, DependencyIndex::kLevels - 1).empty());
  }
  Expect(memory.live() == 0);
}

void TestTheIndexFreesEverythingItTook() {
  FailingMemory memory;
  {
    DependencyIndex index(memory);
    const CellBox reads[] = {Range(0, 999, 0, 25), Ref(2, 2)};
    Expect(index.Add(reads, 1));
    Expect(memory.live() > 0);
  }
  Expect(memory.live() == 0);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,cppcoreguidelines-avoid-c-arrays,modernize-avoid-c-arrays,cppcoreguidelines-pro-bounds-constant-array-index,bugprone-unchecked-optional-access,misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes,google-runtime-int,modernize-raw-string-literal,readability-identifier-naming,modernize-use-nodiscard)

int main() {
  TestAReferenceIsReadByItsFormulaAlone();
  TestARangeIsReadAtEveryCellInsideItAndNoneOutside();
  TestARangeCostsFewEntriesNotItsCells();
  TestTheSameFormulaTwiceIsReadTwiceAndRemovedTwice();
  TestRemovingOneFormulaKeepsTheOthers();
  TestAnAddThatCannotBeHeldChangesNothing();
  TestPuttingBackWhatWasRemovedNeverFails();
  TestAnIndexNobodyReadsCostsNoMemory();
  TestTheIndexFreesEverythingItTook();
  return check_status();
}
