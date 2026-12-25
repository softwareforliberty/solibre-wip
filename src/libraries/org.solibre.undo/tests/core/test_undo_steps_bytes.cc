// Covers: file-tracking R47
//
// The bytes an undo stack holds and its byte limit: everything allocated
// through the stack's memory counts, redo steps and reservations included;
// the oldest undo steps drop, only as far as needed, when a step is placed or
// a merge grows one, and never at an Undo, a Redo or an allocation.
#include <cstddef>
#include <cstdint>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../../tests/support/cxx/failing_memory.h"
#include "core/undo_steps.h"
#include "undo_fixtures.h"

// The values are the cases' own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::testing::Expect;
using solibre::testing::FailingMemory;
using solibre::undo::detail::StepOptions;
using solibre::undo::detail::UndoSteps;
using solibre::undo::detail::testing::Doc;

void TestAnEmptyStackHoldsNothingAndEachStepHoldsItsOwnBytes() {
  FailingMemory memory;
  UndoSteps steps(memory);
  Doc doc(&steps);
  Expect(steps.HeldBytes() == 0);
  Expect(doc.Set(1));
  steps.EndTurn();
  const std::size_t one = steps.HeldBytes();
  Expect(one > 0 && static_cast<std::int64_t>(one) == memory.live());
  Expect(doc.Set(2));
  steps.EndTurn();
  Expect(steps.HeldBytes() == 2 * one);
}

// Steps of one `Doc` set to 1 to `count`, each its own turn, and the bytes one
// of them holds.
std::size_t SetEachInItsOwnTurn(UndoSteps &steps, Doc &doc, int count) {
  Expect(doc.Set(1));
  steps.EndTurn();
  const std::size_t one = steps.HeldBytes();
  for (int value = 2; value <= count; ++value) {
    Expect(doc.Set(value));
    steps.EndTurn();
  }
  return one;
}

// How many steps Undo can run from here, running them.
int UndoUntilNothing(UndoSteps &steps) {
  int ran = 0;
  while (steps.CanUndo() && steps.Undo().has_value()) {
    ++ran;
  }
  return ran;
}

void TestTheOldestStepsDropOnlyAsFarAsTheLimitNeeds() {
  FailingMemory memory;
  UndoSteps steps(memory);
  Doc doc(&steps);
  const std::size_t one = SetEachInItsOwnTurn(steps, doc, 3);
  steps.SetByteLimit(3 * one);
  Expect(steps.HeldBytes() == 3 * one);
  Expect(doc.Set(4));
  steps.EndTurn();
  Expect(steps.HeldBytes() == 3 * one);
  Expect(UndoUntilNothing(steps) == 3);
  // The first step, which would have set the value back to 0, is gone.
  Expect(doc.value == 1);
}

void TestAnOversizedNewestStepIsKeptAlone() {
  FailingMemory memory;
  UndoSteps steps(memory);
  Doc doc(&steps);
  const std::size_t one = SetEachInItsOwnTurn(steps, doc, 3);
  steps.SetByteLimit(one / 2);
  // At once, the oldest go and the newest stays, though over the limit.
  Expect(steps.HeldBytes() == one);
  Expect(doc.Set(4));
  steps.EndTurn();
  Expect(steps.HeldBytes() == one);
  Expect(UndoUntilNothing(steps) == 1 && doc.value == 3);
}

void TestNoByteLimitKeepsEveryStep() {
  FailingMemory memory;
  UndoSteps steps(memory);
  Doc doc(&steps);
  steps.SetByteLimit(1);
  steps.SetByteLimit(0);
  static_cast<void>(SetEachInItsOwnTurn(steps, doc, 5));
  Expect(UndoUntilNothing(steps) == 5 && doc.value == 0);
}

void TestDroppingForTheByteLimitLosesTheCleanMark() {
  FailingMemory memory;
  UndoSteps steps(memory);
  Doc doc(&steps);
  const std::size_t one = SetEachInItsOwnTurn(steps, doc, 1);
  Expect(steps.SetClean().has_value() && steps.IsClean());
  steps.SetByteLimit(one);
  Expect(doc.Set(2));
  steps.EndTurn();
  // The step at the mark was the oldest, so it dropped.
  Expect(!steps.IsClean());
  Expect(steps.Undo().has_value() && !steps.IsClean());
}

void TestAMergePassingTheLimitDropsTheOldestStepsNotTheMergedOne() {
  FailingMemory memory;
  UndoSteps steps(memory);
  Doc doc(&steps);
  static_cast<void>(SetEachInItsOwnTurn(steps, doc, 1));
  Expect(doc.Set(2, StepOptions{.merge_id = 7}));
  steps.EndTurn();
  steps.SetByteLimit(steps.HeldBytes());
  // The merged step grows by data the app holds in the stack's memory.
  const auto record = steps.Memory().Allocate(64);
  Expect(record.has_value());
  Expect(steps.CanUndo() && doc.Set(3, StepOptions{.merge_id = 7}));
  steps.EndTurn();
  Expect(UndoUntilNothing(steps) == 1 && doc.value == 1);
  if (record.has_value()) {
    steps.Memory().Free(*record, 64);
  }
}

void TestAReservationIsCountedAndSurvivesWhileAStepJoins() {
  FailingMemory memory;
  UndoSteps steps(memory);
  Doc doc(&steps);
  const std::size_t one = SetEachInItsOwnTurn(steps, doc, 2);
  const auto reserved = steps.Memory().Allocate(100);
  Expect(reserved.has_value());
  Expect(steps.HeldBytes() == 2 * one + 100);
  steps.SetByteLimit(2 * one + 100);
  Expect(doc.Set(3));
  steps.EndTurn();
  Expect(steps.HeldBytes() == 2 * one + 100);
  Expect(UndoUntilNothing(steps) == 2);
  if (reserved.has_value()) {
    steps.Memory().Free(*reserved, 100);
  }
}

void TestNothingDropsAtAnAllocationAnUndoOrARedo() {
  FailingMemory memory;
  UndoSteps steps(memory);
  Doc doc(&steps);
  const std::size_t one = SetEachInItsOwnTurn(steps, doc, 3);
  steps.SetByteLimit(3 * one);
  const auto big = steps.Memory().Allocate(2 * one);
  Expect(big.has_value());
  Expect(steps.Undo().has_value() && steps.Redo().has_value());
  Expect(UndoUntilNothing(steps) == 3 && doc.value == 0);
  if (big.has_value()) {
    steps.Memory().Free(*big, 2 * one);
  }
}

void TestTheBytesHeldCountRedoStepsAndTheirReservation() {
  FailingMemory memory;
  UndoSteps steps(memory);
  Doc doc(&steps);
  const std::size_t one = SetEachInItsOwnTurn(steps, doc, 1);
  Expect(steps.Undo().has_value() && !steps.CanUndo() && steps.CanRedo());
  Expect(steps.HeldBytes() == one);
  // A registration waiting for the turn's end holds its room too.
  Expect(doc.Set(2));
  Expect(steps.HeldBytes() > 0 && !steps.CanRedo());
  steps.EndTurn();
  Expect(steps.HeldBytes() == one);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestAnEmptyStackHoldsNothingAndEachStepHoldsItsOwnBytes();
  TestTheOldestStepsDropOnlyAsFarAsTheLimitNeeds();
  TestAnOversizedNewestStepIsKeptAlone();
  TestNoByteLimitKeepsEveryStep();
  TestDroppingForTheByteLimitLosesTheCleanMark();
  TestAMergePassingTheLimitDropsTheOldestStepsNotTheMergedOne();
  TestAReservationIsCountedAndSurvivesWhileAStepJoins();
  TestNothingDropsAtAnAllocationAnUndoOrARedo();
  TestTheBytesHeldCountRedoStepsAndTheirReservation();
  return check_status();
}
