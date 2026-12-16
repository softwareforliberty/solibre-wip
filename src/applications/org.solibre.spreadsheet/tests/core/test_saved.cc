// Covers: spreadsheet R27, R49
//
// Whether the document is edited: a count of cells whose input differs from
// the file's, keeping the earlier input of the cells changed since alone.
#include "core/saved.h"

#include <string>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../../tests/support/cxx/failing_memory.h"
#include "sheet_fixtures.h"

// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,cppcoreguidelines-avoid-c-arrays,modernize-avoid-c-arrays,cppcoreguidelines-pro-bounds-constant-array-index,bugprone-unchecked-optional-access,misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes,google-runtime-int,modernize-raw-string-literal,readability-identifier-naming,modernize-use-nodiscard)
namespace {

using solibre::spreadsheet::Saved;
using solibre::spreadsheet::testing::At;
using solibre::testing::Expect;
using solibre::testing::FailingMemory;

void TestAFreshBaselineDiffersInNothing() {
  FailingMemory memory;
  const Saved saved = *Saved::Create(memory);
  Expect(saved.Differing() == 0);
}

void TestAChangedCellDiffersUntilItIsBackToTheFilesInput() {
  FailingMemory memory;
  Saved saved = *Saved::Create(memory);
  Expect(saved.Hold(At("A1"), "file"));
  saved.Changed(At("A1"), "edited");
  Expect(saved.Differing() == 1);
  Expect(saved.Hold(At("A1"), "edited"));
  saved.Changed(At("A1"), "edited again");
  Expect(saved.Differing() == 1);
  Expect(saved.Hold(At("A1"), "edited again"));
  saved.Changed(At("A1"), "file");
  Expect(saved.Differing() == 0);
}

void TestEachCellCountsOnce() {
  FailingMemory memory;
  Saved saved = *Saved::Create(memory);
  for (const char *address : {"A1", "B1", "C7"}) {
    Expect(saved.Hold(At(address), ""));
    saved.Changed(At(address), "x");
  }
  Expect(saved.Differing() == 3);
  Expect(saved.Hold(At("B1"), "x"));
  saved.Changed(At("B1"), "");
  Expect(saved.Differing() == 2);
}

void TestACellThatWasEmptyInTheFileDiffersWhileItHoldsAnything() {
  FailingMemory memory;
  Saved saved = *Saved::Create(memory);
  Expect(saved.Hold(At("D4"), ""));
  saved.Changed(At("D4"), "new");
  Expect(saved.Differing() == 1);
  Expect(saved.Hold(At("D4"), "new"));
  saved.Changed(At("D4"), "");
  Expect(saved.Differing() == 0);
}

void TestOnlyAChangedCellsEarlierInputIsKept() {
  FailingMemory memory;
  Saved saved = *Saved::Create(memory);
  const long empty = memory.live();
  const std::string text(1000, 'x');
  Expect(saved.Hold(At("A1"), text));
  Expect(memory.live() == empty + 1000);
  saved.Changed(At("A1"), "other");
  // Held again for the same cell, nothing more is kept.
  Expect(saved.Hold(At("A1"), "other"));
  Expect(memory.live() == empty + 1000);
  // Back to the file's input: nothing is kept for it any more.
  saved.Changed(At("A1"), text);
  Expect(memory.live() == empty);
  Expect(saved.Differing() == 0);
}

void TestAChangeThatFailedLeavesNothingHeld() {
  FailingMemory memory;
  Saved saved = *Saved::Create(memory);
  const long empty = memory.live();
  Expect(saved.Hold(At("A1"), "file"));
  // The sheet couldn't take the new input, so the cell is as it was.
  saved.Changed(At("A1"), "file");
  Expect(memory.live() == empty);
  Expect(saved.Differing() == 0);
}

void TestHoldThatCannotBeKeptSaysSoAndChangesNothing() {
  FailingMemory memory;
  Saved saved = *Saved::Create(memory);
  const long empty = memory.live();
  memory.FailFrom(0);
  Expect(!saved.Hold(At("A1"), "file"));
  memory.FailFrom(-1);
  Expect(memory.live() == empty);
  Expect(saved.Differing() == 0);
}

void TestChangedNeverAllocates() {
  FailingMemory memory;
  Saved saved = *Saved::Create(memory);
  Expect(saved.Hold(At("A1"), "file"));
  memory.FailFrom(0);
  saved.Changed(At("A1"), "a very different input, longer than the first");
  saved.Changed(At("A1"), "file");
  Expect(memory.count() == 0);
}

void TestMarkingSavedForgetsEveryEarlierInputWithoutAllocating() {
  FailingMemory memory;
  Saved saved = *Saved::Create(memory);
  const long empty = memory.live();
  for (const char *address : {"A1", "B2", "C3"}) {
    Expect(saved.Hold(At(address), "file text"));
    saved.Changed(At(address), "edited");
  }
  Expect(saved.Differing() == 3);
  memory.FailFrom(0);
  saved.MarkSaved();
  Expect(memory.count() == 0);
  memory.FailFrom(-1);
  Expect(saved.Differing() == 0);
  Expect(memory.live() == empty);
  // The saved inputs are the new baseline.
  Expect(saved.Hold(At("A1"), "edited"));
  saved.Changed(At("A1"), "file text");
  Expect(saved.Differing() == 1);
}

void TestABaselineThatCannotBeCreatedIsNoneAndLeaksNothing() {
  FailingMemory memory(0);
  Expect(!Saved::Create(memory).has_value());
  Expect(memory.live() == 0);
  FailingMemory fine;
  {
    Saved saved = *Saved::Create(fine);
    Expect(saved.Hold(At("A1"), "x"));
  }
  Expect(fine.live() == 0);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,cppcoreguidelines-avoid-c-arrays,modernize-avoid-c-arrays,cppcoreguidelines-pro-bounds-constant-array-index,bugprone-unchecked-optional-access,misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes,google-runtime-int,modernize-raw-string-literal,readability-identifier-naming,modernize-use-nodiscard)

int main() {
  TestAFreshBaselineDiffersInNothing();
  TestAChangedCellDiffersUntilItIsBackToTheFilesInput();
  TestEachCellCountsOnce();
  TestACellThatWasEmptyInTheFileDiffersWhileItHoldsAnything();
  TestOnlyAChangedCellsEarlierInputIsKept();
  TestAChangeThatFailedLeavesNothingHeld();
  TestHoldThatCannotBeKeptSaysSoAndChangesNothing();
  TestChangedNeverAllocates();
  TestMarkingSavedForgetsEveryEarlierInputWithoutAllocating();
  TestABaselineThatCannotBeCreatedIsNoneAndLeaksNothing();
  return check_status();
}
