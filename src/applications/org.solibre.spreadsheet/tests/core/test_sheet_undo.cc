// Covers: spreadsheet R23, R49
//
// A document's undo steps: a cell's input before and after, at most 100, the
// oldest dropped, a step built aside and added without failing.
#include "core/sheet_undo.h"

#include <optional>
#include <string>
#include <utility>

#include <solibre/toolkit/memory.h>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../../tests/support/cxx/failing_memory.h"
#include "core/address.h"
#include "sheet_fixtures.h"

// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,cppcoreguidelines-avoid-c-arrays,modernize-avoid-c-arrays,cppcoreguidelines-pro-bounds-constant-array-index,bugprone-unchecked-optional-access,misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes,google-runtime-int,modernize-raw-string-literal,readability-identifier-naming,modernize-use-nodiscard)
namespace {

using solibre::spreadsheet::SheetUndo;
using solibre::spreadsheet::UndoStep;
using solibre::spreadsheet::testing::At;
using solibre::testing::Expect;
using solibre::testing::FailingMemory;
using solibre::toolkit::HeapMemory;

SheetUndo Fresh() { return *SheetUndo::Create(HeapMemory()); }

void Add(SheetUndo &undo, const char *address, const std::string &before,
         const std::string &after) {
  std::optional<UndoStep> step = undo.Prepare(At(address), before, after);
  Expect(step.has_value());
  undo.Push(std::move(*step));
}

void TestANewHistoryHasNothingToUndoOrRedo() {
  const SheetUndo undo = Fresh();
  Expect(!undo.CanUndo() && !undo.CanRedo());
  Expect(!undo.NextUndo().has_value());
  Expect(!undo.NextRedo().has_value());
}

void TestAStepUndoesToItsBeforeAndRedoesToItsAfter() {
  SheetUndo undo = Fresh();
  Add(undo, "B3", "old", "new");
  Expect(undo.CanUndo() && !undo.CanRedo());
  Expect(undo.NextUndo()->address == At("B3"));
  Expect(undo.NextUndo()->input == "old");
  undo.Undone();
  Expect(!undo.CanUndo() && undo.CanRedo());
  Expect(undo.NextRedo()->address == At("B3"));
  Expect(undo.NextRedo()->input == "new");
  undo.Redone();
  Expect(undo.CanUndo() && !undo.CanRedo());
}

void TestStepsUndoNewestFirstAndRedoOldestFirst() {
  SheetUndo undo = Fresh();
  Add(undo, "A1", "", "1");
  Add(undo, "A2", "", "2");
  Add(undo, "A3", "", "3");
  Expect(undo.NextUndo()->address == At("A3"));
  undo.Undone();
  Expect(undo.NextUndo()->address == At("A2"));
  undo.Undone();
  Expect(undo.NextRedo()->address == At("A2"));
  undo.Redone();
  Expect(undo.NextRedo()->address == At("A3"));
}

void TestANewStepDropsEveryRedo() {
  SheetUndo undo = Fresh();
  Add(undo, "A1", "", "1");
  Add(undo, "A2", "", "2");
  undo.Undone();
  undo.Undone();
  Expect(undo.CanRedo());
  Add(undo, "B1", "", "x");
  Expect(!undo.CanRedo());
  Expect(undo.NextUndo()->address == At("B1"));
  undo.Undone();
  Expect(!undo.CanUndo());
}

void TestAHundredStepsAreKeptAndTheOldestIsDropped() {
  SheetUndo undo = Fresh();
  for (int i = 0; i < 150; ++i) {
    Add(undo, "A1", std::to_string(i), std::to_string(i + 1));
  }
  int undone = 0;
  std::string last_before;
  while (undo.CanUndo()) {
    last_before = std::string(undo.NextUndo()->input);
    undo.Undone();
    ++undone;
  }
  Expect(undone == 100);
  Expect(last_before == "50");  // the 51st step is the oldest kept
  int redone = 0;
  while (undo.CanRedo()) {
    undo.Redone();
    ++redone;
  }
  Expect(redone == 100);
}

void TestARedoneStepAfterTheRingTurnedKeepsItsTexts() {
  SheetUndo undo = Fresh();
  for (int i = 0; i < 250; ++i) {
    Add(undo, "C2", "b" + std::to_string(i), "a" + std::to_string(i));
  }
  undo.Undone();
  Expect(undo.NextRedo()->input == "a249");
  undo.Undone();
  Expect(undo.NextUndo()->input == "b247");
}

void TestAStepThatCannotBeBuiltIsNoneAndAddsNothing() {
  FailingMemory memory;
  SheetUndo undo = *SheetUndo::Create(memory);
  Add(undo, "A1", "x", "y");
  const long live = memory.live();
  for (long at = 0; at < 2; ++at) {
    memory.FailFrom(at);
    Expect(!undo.Prepare(At("A2"), "before", "after").has_value());
    Expect(memory.live() == live);
  }
  memory.FailFrom(-1);
  Expect(undo.NextUndo()->address == At("A1"));
}

void TestAddingABuiltStepNeverAllocates() {
  FailingMemory memory;
  SheetUndo undo = *SheetUndo::Create(memory);
  for (int i = 0; i < 120; ++i) {
    memory.FailFrom(-1);
    std::optional<UndoStep> step = undo.Prepare(At("A1"), "a", "b");
    Expect(step.has_value());
    memory.FailFrom(0);
    undo.Push(std::move(*step));
    Expect(memory.count() == 0);
  }
}

void TestAHistoryThatCannotBeCreatedIsNoneAndLeaksNothing() {
  FailingMemory memory(0);
  Expect(!SheetUndo::Create(memory).has_value());
  Expect(memory.live() == 0);
  FailingMemory fine;
  {
    SheetUndo undo = *SheetUndo::Create(fine);
    Add(undo, "A1", "left", "right");
  }
  Expect(fine.live() == 0);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,cppcoreguidelines-avoid-c-arrays,modernize-avoid-c-arrays,cppcoreguidelines-pro-bounds-constant-array-index,bugprone-unchecked-optional-access,misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes,google-runtime-int,modernize-raw-string-literal,readability-identifier-naming,modernize-use-nodiscard)

int main() {
  TestANewHistoryHasNothingToUndoOrRedo();
  TestAStepUndoesToItsBeforeAndRedoesToItsAfter();
  TestStepsUndoNewestFirstAndRedoOldestFirst();
  TestANewStepDropsEveryRedo();
  TestAHundredStepsAreKeptAndTheOldestIsDropped();
  TestARedoneStepAfterTheRingTurnedKeepsItsTexts();
  TestAStepThatCannotBeBuiltIsNoneAndAddsNothing();
  TestAddingABuiltStepNeverAllocates();
  TestAHistoryThatCannotBeCreatedIsNoneAndLeaksNothing();
  return check_status();
}
