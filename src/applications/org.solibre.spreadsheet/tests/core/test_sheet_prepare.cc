// Covers: spreadsheet R49, R54, Q4
//
// A change prepared apart from the sheet and swapped in: the swap takes no
// memory, a second swap puts the sheet back, and a change that can't be
// prepared, or is dropped unrun, leaves the sheet as it was.
#include <expected>
#include <string>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../../tests/support/cxx/failing_memory.h"
#include "core/sheet.h"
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
        auto change = sheet.Prepare(At(attempt.address), attempt.input);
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
  TestASwapForwardAgainIsTheCommitAgain();
  TestAChangeListsTheCellsItEvaluatedAndTheOnesToShow();
  TestAChangeOfTheInputItHasIsUnchangedAndSwapsNothing();
  TestASwapTakesNoMemoryEvenWhenEveryAllocationFails();
  TestAChangeThatCannotBePreparedChangesNothingAtAnyAllocation();
  TestAChangeDroppedUnrunLeavesTheSheetAndLeaksNothing();
  TestAChangeOutlivesTheSheetItWasPreparedFor();
  return check_status();
}
