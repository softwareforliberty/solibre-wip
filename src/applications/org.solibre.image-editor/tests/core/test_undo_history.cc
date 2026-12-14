// Covers: image-editor R33
//
// The undo steps: their limits, Edited, and a step that can't be held.
#include "core/undo_history.h"

#include <utility>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "tests/core/fakes.h"

// The numbers are the spec's own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::imageeditor::Block;
using solibre::imageeditor::kMaxUndoSteps;
using solibre::imageeditor::PixelRect;
using solibre::imageeditor::Rgba;
using solibre::imageeditor::UndoHistory;
using solibre::imageeditor::UndoStep;
using solibre::imageeditor::testing::LimitedPixels;
using solibre::testing::Expect;

UndoStep StepOf(LimitedPixels &pixels, int side) {
  const auto count = static_cast<std::size_t>(side) * static_cast<std::size_t>(side);
  return UndoStep{PixelRect{0, 0, side, side},
                  std::move(*Block<Rgba>::Make(count, pixels)),
                  std::move(*Block<Rgba>::Make(count, pixels))};
}

void TestAnEmptyHistoryHasNothingToUndoOrRedoAndIsNotEdited() {
  UndoHistory h;
  Expect(!h.CanUndo() && !h.CanRedo() && !h.Edited());
  Expect(h.Undo() == nullptr && h.Redo() == nullptr);
}

void TestUndoAndRedoWalkTheSteps() {
  LimitedPixels pixels;
  UndoHistory h;
  h.Push(StepOf(pixels, 1));
  h.Push(StepOf(pixels, 2));
  Expect(h.Undo()->rect.width == 2);
  Expect(h.Undo()->rect.width == 1);
  Expect(h.Undo() == nullptr);
  Expect(h.Redo()->rect.width == 1);
  Expect(h.Redo()->rect.width == 2);
  Expect(h.Redo() == nullptr);
}

void TestAHundredStepsAreKeptAndTheOldestIsDropped() {
  LimitedPixels pixels;
  UndoHistory h;
  for (std::size_t i = 0; i < kMaxUndoSteps + 5; ++i) {
    h.Push(StepOf(pixels, 1));
  }
  std::size_t undone = 0;
  while (h.Undo() != nullptr) {
    ++undone;
  }
  Expect(undone == kMaxUndoSteps);
}

void TestSteps256MiBInTotalAreTheMostKept() {
  LimitedPixels pixels;
  UndoHistory h;
  // 1,024 x 1,024 pixels, before and after: 8 MiB a step.
  for (int i = 0; i < 40; ++i) {
    h.Push(StepOf(pixels, 1024));
  }
  int undone = 0;
  while (h.Undo() != nullptr) {
    ++undone;
  }
  Expect(undone == 32);
}

void TestAStepAloneOver256MiBIsLostAndTheDocumentStaysEdited() {
  LimitedPixels pixels;
  UndoHistory h;
  h.Push(StepOf(pixels, 1));
  h.MarkSaved();
  // 4,096 x 4,096 pixels twice is 128 MiB: held; 6,000 squared is not.
  h.Push(StepOf(pixels, 6000));
  Expect(!h.CanUndo());
  Expect(h.Edited());
  h.MarkSaved();
  Expect(!h.Edited());
}

void TestEditedIsThePositionDifferingFromTheSavedOne() {
  LimitedPixels pixels;
  UndoHistory h;
  h.Push(StepOf(pixels, 1));
  h.MarkSaved();
  Expect(!h.Edited());
  h.Push(StepOf(pixels, 1));
  Expect(h.Edited());
  (void)h.Undo();
  Expect(!h.Edited());
  (void)h.Undo();
  Expect(h.Edited());
  (void)h.Redo();
  Expect(!h.Edited());
}

void TestADroppedSavedStepLeavesTheDocumentEdited() {
  LimitedPixels pixels;
  UndoHistory h;
  h.Push(StepOf(pixels, 1));
  h.MarkSaved();
  for (std::size_t i = 0; i < kMaxUndoSteps; ++i) {
    h.Push(StepOf(pixels, 1));
  }
  while (h.Undo() != nullptr) {
  }
  Expect(h.Edited());
}

void TestANewStepDropsTheRedosBeforeItsLimits() {
  LimitedPixels pixels;
  UndoHistory h;
  h.Push(StepOf(pixels, 1));
  h.Push(StepOf(pixels, 1));
  (void)h.Undo();
  h.Push(StepOf(pixels, 3));
  Expect(!h.CanRedo());
  Expect(h.Undo()->rect.width == 3);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestAnEmptyHistoryHasNothingToUndoOrRedoAndIsNotEdited();
  TestUndoAndRedoWalkTheSteps();
  TestAHundredStepsAreKeptAndTheOldestIsDropped();
  TestSteps256MiBInTotalAreTheMostKept();
  TestAStepAloneOver256MiBIsLostAndTheDocumentStaysEdited();
  TestEditedIsThePositionDifferingFromTheSavedOne();
  TestADroppedSavedStepLeavesTheDocumentEdited();
  TestANewStepDropsTheRedosBeforeItsLimits();
  return check_status();
}
