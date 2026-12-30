// Covers: spreadsheet R49, R54, Q4
//
// A change prepared apart from the sheet and swapped in: the swap takes no
// memory, a second swap puts the sheet back, and a change that can't be
// prepared, or is dropped unrun, leaves the sheet as it was.
#include <expected>
#include <initializer_list>
#include <string>
#include <utility>
#include <vector>

#include <solibre/memory/memory.h>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../../tests/support/cxx/failing_memory.h"
#include "core/sheet.h"
#include "core/value.h"
#include "graph_fixtures.h"
#include "sheet_fixtures.h"

// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,cppcoreguidelines-avoid-c-arrays,modernize-avoid-c-arrays,cppcoreguidelines-pro-bounds-constant-array-index,bugprone-unchecked-optional-access,misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes,google-runtime-int,modernize-raw-string-literal,readability-identifier-naming,modernize-use-nodiscard)
namespace {

// jscpd:ignore-start (the usings of a test program)
using solibre::spreadsheet::NoMemory;
using solibre::spreadsheet::PreparedChange;
using solibre::spreadsheet::Sheet;
using solibre::spreadsheet::Swap;
using solibre::spreadsheet::testing::At;
using solibre::spreadsheet::testing::Attempt;
using solibre::spreadsheet::testing::ExpectAFailedChangeChangesNothing;
using solibre::spreadsheet::testing::ExpectTheGraphIsAsItWas;
using solibre::spreadsheet::testing::Fill;
using solibre::spreadsheet::testing::kAttempts;
using solibre::spreadsheet::testing::Snapshot;
using solibre::spreadsheet::testing::Sorted;
using solibre::spreadsheet::testing::Typed;
using solibre::testing::Expect;
using solibre::testing::FailingMemory;
// jscpd:ignore-end

void TestASwapIsTheCommitAndASecondSwapPutsTheSheetBack() {
  for (const Attempt &attempt : kAttempts) {
    Typed victim;
    Typed committed;
    Typed reference;
    Fill(victim.sheet());
    Fill(committed.sheet());
    Fill(reference.sheet());
    const std::string before = Snapshot(victim.sheet());
    Expect(committed.sheet()
               .Commit(At(attempt.address), attempt.input)
               .has_value());

    auto change = victim.sheet().Prepare(At(attempt.address), attempt.input);
    Expect(change.has_value(), attempt.input);
    Expect(Snapshot(victim.sheet()) == before, attempt.input);
    Swap(*change, victim.sheet());
    Expect(Snapshot(victim.sheet()) == Snapshot(committed.sheet()),
           attempt.input);
    Swap(*change, victim.sheet());
    Expect(Snapshot(victim.sheet()) == before, attempt.input);
    ExpectTheGraphIsAsItWas(victim.sheet(), reference.sheet());
  }
}

using Names = std::vector<std::string>;

// Commits each of the inputs, in order, to the sheet.
void Put(Typed &t,
         std::initializer_list<std::pair<const char *, const char *>> inputs) {
  for (const auto &[address, input] : inputs) {
    Expect(t.sheet().Commit(At(address), input).has_value(), input);
  }
}

// The cells whose shown text may differ, and the cells evaluated, sorted.
Names ShownBy(const PreparedChange &change) {
  return Sorted(Typed::Names(change.changed().shown));
}

Names EvaluatedBy(const PreparedChange &change) {
  return Sorted(Typed::Names(change.changed().evaluated));
}

// Covers: spreadsheet R54: a change prepared leaves the sheet as it was, and
// swapped in then back and in again has the values, the counts and the lists
// it should, which no commit made with the same code can show.
void TestAChangeSwapsTheValuesCountsAndListsItShould() {
  Typed t;
  Put(t, {{"A1", "1"},
          {"A2", "2"},
          {"A3", "3"},
          {"B1", "=SUM(A1:A3)"},
          {"B2", "=B1*2"},
          {"C1", "=IF(A1,B2,0)"}});
  Expect(t.sheet().NonEmpty() == 6);
  Expect(t.sheet().RangeCells() == 3);
  auto made = t.sheet().Prepare(At("A1"), "5");
  Expect(made.has_value());
  PreparedChange &change = *made;
  // Prepared, the sheet is as it was.
  Expect(t.Num("A1") == 1 && t.Num("B1") == 6 && t.Num("B2") == 12 &&
         t.Num("C1") == 12);
  Expect(EvaluatedBy(change) == (Names{"A1", "B1", "B2", "C1"}));
  Expect(ShownBy(change) == (Names{"A1", "B1", "B2", "C1"}));
  for (int round = 0; round < 2; ++round) {
    Swap(change, t.sheet());
    Expect(t.Num("A1") == 5 && t.Num("B1") == 10 && t.Num("B2") == 20 &&
           t.Num("C1") == 20);
    Swap(change, t.sheet());
    Expect(t.Num("A1") == 1 && t.Num("B1") == 6 && t.Num("B2") == 12 &&
           t.Num("C1") == 12);
  }
  Expect(t.sheet().NonEmpty() == 6 && t.sheet().RangeCells() == 3);
}

// Covers: spreadsheet R54, R10: a cell whose value comes out as it was is
// evaluated and not shown, whatever kind its value is.
void TestACellWhoseValueIsUnchangedIsEvaluatedButNotShown() {
  Typed t;
  Put(t, {{"A1", "1"},
          {"B1", "=IF(A1,7,7)"},
          {"B2", "=A1*0"},
          {"B3", "=IF(A1,\"p\",\"p\")"},
          {"B4", "=A1/0"},
          {"C1", "=IF(A1,\"p\",\"q\")"},
          {"C2", "=IF(A1,1,2)"},
          {"C3", "=IF(A1,A1/0,1)"}});
  Expect(t.IsError("B4", solibre::spreadsheet::ErrorCode::kDivZero));
  auto made = t.sheet().Prepare(At("A1"), "0");
  Expect(made.has_value());
  Expect(EvaluatedBy(*made) ==
         (Names{"A1", "B1", "B2", "B3", "B4", "C1", "C2", "C3"}));
  Expect(ShownBy(*made) == (Names{"A1", "C1", "C2", "C3"}));
  Swap(*made, t.sheet());
  Expect(t.Str("C1") == "q" && t.Num("C2") == 2 && t.Num("C3") == 1);
  Expect(t.Str("B3") == "p" && t.Num("B1") == 7 && t.Num("B2") == 0);
}

// Covers: spreadsheet R12: a cell that reads itself, or two that read each
// other, are `#CYCLE!`, and a cell that reads one of them has the error too.
void TestCyclesAreErrorsAndBreakingThemRestoresTheValues() {
  using solibre::spreadsheet::ErrorCode;
  Typed t;
  Put(t, {{"D1", "=D1+1"},
          {"E1", "=E2"},
          {"E2", "=E1+1"},
          {"E3", "=E1"},
          {"A1", "=B1"},
          {"B1", "4"}});
  Expect(t.IsError("D1", ErrorCode::kCycle));
  Expect(t.IsError("E1", ErrorCode::kCycle));
  Expect(t.IsError("E2", ErrorCode::kCycle));
  // A cell that only reads a cell in the cycle shows the error too.
  Expect(t.IsError("E3", ErrorCode::kCycle));
  Expect(t.Num("A1") == 4);
  auto made = t.sheet().Prepare(At("E2"), "7");
  Expect(made.has_value());
  Swap(*made, t.sheet());
  Expect(t.Num("E1") == 7 && t.Num("E2") == 7 && t.Num("E3") == 7);
  Swap(*made, t.sheet());
  Expect(t.IsError("E1", ErrorCode::kCycle));
  Expect(t.IsError("E2", ErrorCode::kCycle));
  auto closing = t.sheet().Prepare(At("B1"), "=A1");
  Expect(closing.has_value());
  Swap(*closing, t.sheet());
  Expect(t.IsError("A1", ErrorCode::kCycle));
  Expect(t.IsError("B1", ErrorCode::kCycle));
}

// Covers: spreadsheet R54: the counts of the cells that hold input and of the
// cells that ranges cover follow each change, one swapped in and back.
void TestTheCountsFollowEachChange() {
  Typed t;
  const auto counts = [&t] {
    return std::pair{t.sheet().NonEmpty(), t.sheet().RangeCells()};
  };
  Put(t, {{"A1", "1"}, {"B1", "=SUM(A1:A3)"}});
  Expect(counts() == (std::pair{2, 3}));
  auto emptied = t.sheet().Prepare(At("B1"), "");
  auto filled = t.sheet().Prepare(At("A2"), "=SUM(A1:C1)");
  Expect(emptied.has_value() && filled.has_value());
  Swap(*filled, t.sheet());
  Expect(counts() == (std::pair{3, 6}));
  Swap(*filled, t.sheet());
  Expect(counts() == (std::pair{2, 3}));
  Swap(*emptied, t.sheet());
  Expect(counts() == (std::pair{1, 0}));
  Swap(*emptied, t.sheet());
  Expect(counts() == (std::pair{2, 3}));
  auto replaced = t.sheet().Prepare(At("B1"), "text");
  Expect(replaced.has_value());
  Swap(*replaced, t.sheet());
  Expect(counts() == (std::pair{2, 0}));
}

// Covers: spreadsheet R11: the cells a file holds are evaluated once, in
// dependency order, to the values that committing them in order gives.
void TestOpeningTheRecordsEvaluatesEveryCell() {
  Typed t;
  std::vector<solibre::spreadsheet::InputRecord> records;
  for (const auto &[address, input] : {std::pair{"C1", "=B1+A1"},
                                       {"A1", "2"},
                                       {"B1", "=A1*3"},
                                       {"D1", "=\"x\""},
                                       {"D2", "=D2"},
                                       {"D3", "=A1/0"}}) {
    solibre::memory::FallibleText text(solibre::memory::HeapMemory());
    Expect(text.Assign(input));
    records.push_back({.address = At(address), .text = std::move(text)});
  }
  Expect(t.sheet().LoadAll(records).has_value());
  Expect(t.Num("A1") == 2 && t.Num("B1") == 6 && t.Num("C1") == 8);
  Expect(t.Str("D1") == "x");
  Expect(t.IsError("D2", solibre::spreadsheet::ErrorCode::kCycle));
  Expect(t.IsError("D3", solibre::spreadsheet::ErrorCode::kDivZero));
  Expect(t.sheet().NonEmpty() == 6);
}

void TestASwapForwardAgainIsTheCommitAgain() {
  for (const Attempt &attempt : kAttempts) {
    Typed again;
    Typed committed;
    Fill(again.sheet());
    Fill(committed.sheet());
    Expect(committed.sheet()
               .Commit(At(attempt.address), attempt.input)
               .has_value());
    auto change = again.sheet().Prepare(At(attempt.address), attempt.input);
    Expect(change.has_value(), attempt.input);
    Swap(*change, again.sheet());
    Swap(*change, again.sheet());
    Swap(*change, again.sheet());
    Expect(Snapshot(again.sheet()) == Snapshot(committed.sheet()),
           attempt.input);
  }
}

void TestAChangeListsTheCellsItEvaluatedAndTheOnesToShow() {
  Typed t;
  Fill(t.sheet());
  auto change = t.sheet().Prepare(At("A1"), "5");
  Expect(change.has_value());
  Expect(!change->changed().unchanged);
  const auto evaluated = Sorted(Typed::Names(change->changed().evaluated));
  Expect(evaluated.size() == 6, std::to_string(evaluated.size()));
  const auto shown = Sorted(Typed::Names(change->changed().shown));
  Expect(!shown.empty() && shown.front() == "A1");
}

void TestAChangeOfTheInputItHasIsUnchangedAndSwapsNothing() {
  Typed t;
  Fill(t.sheet());
  const std::string before = Snapshot(t.sheet());
  auto change = t.sheet().Prepare(At("A1"), "1");
  Expect(change.has_value());
  Expect(change->changed().unchanged);
  Expect(Typed::Names(change->changed().shown) ==
         std::vector<std::string>{"A1"});
  Swap(*change, t.sheet());
  Expect(Snapshot(t.sheet()) == before);
  Swap(*change, t.sheet());
  Expect(Snapshot(t.sheet()) == before);
}

void TestASwapTakesNoMemoryEvenWhenEveryAllocationFails() {
  for (const Attempt &attempt : kAttempts) {
    FailingMemory memory;
    {
      Sheet sheet = *Sheet::Create(memory);
      Fill(sheet);
      const std::string before = Snapshot(sheet);
      auto change = sheet.Prepare(At(attempt.address), attempt.input);
      Expect(change.has_value(), attempt.input);
      memory.FailFrom(0);
      Swap(*change, sheet);
      const std::string after = Snapshot(sheet);
      Swap(*change, sheet);
      Swap(*change, sheet);
      Expect(Snapshot(sheet) == after, attempt.input);
      Swap(*change, sheet);
      Expect(Snapshot(sheet) == before, attempt.input);
      Expect(memory.count() == 0, attempt.input);
      memory.FailFrom(-1);
    }
    Expect(memory.live() == 0, attempt.input);
  }
}

void TestAChangeThatCannotBePreparedChangesNothingAtAnyAllocation() {
  for (const Attempt &attempt : kAttempts) {
    ExpectAFailedChangeChangesNothing(
        attempt, [](Sheet &sheet, const Attempt &made) {
          return sheet.Prepare(At(made.address), made.input).has_value();
        });
  }
}

void TestAChangeDroppedUnrunLeavesTheSheetAndLeaksNothing() {
  for (const Attempt &attempt : kAttempts) {
    FailingMemory memory;
    {
      Sheet sheet = *Sheet::Create(memory);
      Fill(sheet);
      Typed reference;
      Fill(reference.sheet());
      const std::string before = Snapshot(sheet);
      {
        const auto change = sheet.Prepare(At(attempt.address), attempt.input);
        Expect(change.has_value(), attempt.input);
      }
      Expect(Snapshot(sheet) == before, attempt.input);
      ExpectTheGraphIsAsItWas(sheet, reference.sheet());
    }
    Expect(memory.live() == 0, attempt.input);
  }
}

void TestAChangeOutlivesTheSheetItWasPreparedFor() {
  FailingMemory memory;
  {
    std::expected<PreparedChange, NoMemory> change =
        std::unexpected(NoMemory{});
    {
      Sheet sheet = *Sheet::Create(memory);
      Fill(sheet);
      change = sheet.Prepare(At("A1"), "9");
      Expect(change.has_value());
      Swap(*change, sheet);
    }
    // The sheet is gone and the change still holds what it displaced.
  }
  Expect(memory.live() == 0);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,cppcoreguidelines-avoid-c-arrays,modernize-avoid-c-arrays,cppcoreguidelines-pro-bounds-constant-array-index,bugprone-unchecked-optional-access,misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes,google-runtime-int,modernize-raw-string-literal,readability-identifier-naming,modernize-use-nodiscard)

int main() {
  TestASwapIsTheCommitAndASecondSwapPutsTheSheetBack();
  TestAChangeSwapsTheValuesCountsAndListsItShould();
  TestACellWhoseValueIsUnchangedIsEvaluatedButNotShown();
  TestCyclesAreErrorsAndBreakingThemRestoresTheValues();
  TestTheCountsFollowEachChange();
  TestOpeningTheRecordsEvaluatesEveryCell();
  TestASwapForwardAgainIsTheCommitAgain();
  TestAChangeListsTheCellsItEvaluatedAndTheOnesToShow();
  TestAChangeOfTheInputItHasIsUnchangedAndSwapsNothing();
  TestASwapTakesNoMemoryEvenWhenEveryAllocationFails();
  TestAChangeThatCannotBePreparedChangesNothingAtAnyAllocation();
  TestAChangeDroppedUnrunLeavesTheSheetAndLeaksNothing();
  TestAChangeOutlivesTheSheetItWasPreparedFor();
  return check_status();
}
