// Covers: text-editor R8, R44
//
// The undo steps: 100 at most, dropping the oldest; typing merged unless
// another key, a press or a pause of a second comes between; a new edit
// dropping every redo; `Clear`.
#include "core/undo_history.h"

#include <cstddef>
#include <cstdint>
#include <string>

#include "../../../../../../tests/support/check.h"
#include "../../../../../../tests/support/cxx/expect.h"

// The numbers are the cases' offsets and times.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::UndoHistory;
using solibre::display::UndoStep;
using solibre::testing::Expect;

constexpr std::int64_t kMs = 1000;

using History = UndoHistory<std::string>;

// One typed character `c` at `at`, the caret moving after it.
UndoStep<std::string> Typed(std::size_t at, char c) {
  return {at, "", std::string(1, c), at, at, at + 1, at + 1};
}

// The step undone or redone, a failed check for none.
UndoStep<std::string> Undone(History &history) {
  auto step = history.Undo();
  Expect(step.has_value());
  return step.value_or(UndoStep<std::string>{});
}

UndoStep<std::string> Redone(History &history) {
  auto step = history.Redo();
  Expect(step.has_value());
  return step.value_or(UndoStep<std::string>{});
}

void TestUndoGivesTheLastStepAndRedoGivesItBack() {
  History history;
  history.Record({2, "ab", "x", 4, 2, 3, 3}, false, 0);
  const auto undone = Undone(history);
  Expect(undone.start == 2 && undone.removed == "ab" && undone.inserted == "x");
  Expect(undone.caret_before == 4 && undone.anchor_before == 2);
  Expect(undone.caret_after == 3 && undone.anchor_after == 3);
  Expect(history.UndoCount() == 0 && history.RedoCount() == 1);
  Expect(Redone(history).inserted == "x");
  Expect(history.UndoCount() == 1 && history.RedoCount() == 0);
}

void TestWithNothingToUndoOrRedoThereIsNoStep() {
  History history;
  Expect(!history.Undo().has_value());
  Expect(!history.Redo().has_value());
}

void TestStepsComeBackInReverseOrder() {
  History history;
  history.Record({0, "", "a", 0, 0, 1, 1}, false, 0);
  history.Record({1, "", "b", 1, 1, 2, 2}, false, 0);
  Expect(Undone(history).inserted == "b");
  Expect(Undone(history).inserted == "a");
  Expect(Redone(history).inserted == "a");
  Expect(Redone(history).inserted == "b");
}

void TestAHundredStepsAreKeptAndTheOldestIsDropped() {
  History history;
  for (std::size_t i = 0; i < 101; ++i) {
    history.Record({i, "", "x", i, i, i + 1, i + 1}, false, 0);
  }
  Expect(history.UndoCount() == 100);
  std::size_t last_start = 0;
  while (history.UndoCount() > 0) {
    last_start = Undone(history).start;
  }
  Expect(last_start == 1);
}

void TestATypedInsertionRightAfterAnotherJoinsItsStep() {
  History history;
  history.Record(Typed(0, 'a'), true, 0);
  history.Record(Typed(1, 'b'), true, 100 * kMs);
  history.Record(Typed(2, 'c'), true, 200 * kMs);
  Expect(history.UndoCount() == 1);
  const auto step = Undone(history);
  Expect(step.inserted == "abc" && step.start == 0);
  Expect(step.caret_before == 0 && step.caret_after == 3);
}

void TestAPauseOfASecondStartsANewStep() {
  History history;
  history.Record(Typed(0, 'a'), true, 0);
  history.Record(Typed(1, 'b'), true, 999 * kMs);
  Expect(history.UndoCount() == 1);
  history.Record(Typed(2, 'c'), true, 999 * kMs + 1000 * kMs);
  Expect(history.UndoCount() == 2);
}

void TestEachInsertionRestartsThePauseBeingMeasured() {
  History history;
  history.Record(Typed(0, 'a'), true, 0);
  history.Record(Typed(1, 'b'), true, 800 * kMs);
  history.Record(Typed(2, 'c'), true, 1600 * kMs);
  Expect(history.UndoCount() == 1);
}

void TestAnotherKeyOrAPressBetweenStartsANewStep() {
  History history;
  history.Record(Typed(0, 'a'), true, 0);
  history.Break();
  history.Record(Typed(1, 'b'), true, 10 * kMs);
  Expect(history.UndoCount() == 2);
}

void TestAnEditThatIsNotTypingIsItsOwnStepAndEndsTheTyping() {
  History history;
  history.Record(Typed(0, 'a'), true, 0);
  history.Record({1, "a", "", 1, 0, 0, 0}, false, 10 * kMs);
  history.Record(Typed(0, 'b'), true, 20 * kMs);
  Expect(history.UndoCount() == 3);
}

void TestTypedTextThatReplacesASelectionIsNotMerged() {
  History history;
  history.Record(Typed(0, 'a'), true, 0);
  history.Record({1, "zz", "b", 3, 1, 2, 2}, true, 10 * kMs);
  Expect(history.UndoCount() == 2);
}

void TestTypingAwayFromTheLastTypedTextIsNotMerged() {
  History history;
  history.Record(Typed(0, 'a'), true, 0);
  history.Record(Typed(5, 'b'), true, 10 * kMs);
  Expect(history.UndoCount() == 2);
}

void TestTypingAfterAnUndoStartsANewStep() {
  History history;
  history.Record(Typed(0, 'a'), true, 0);
  history.Record(Typed(1, 'b'), true, 10 * kMs);
  history.Break();
  history.Record(Typed(2, 'c'), true, 20 * kMs);
  Expect(Undone(history).inserted == "c");
  history.Record(Typed(2, 'd'), true, 30 * kMs);
  Expect(history.UndoCount() == 2);
}

void TestANewEditDropsEveryRedo() {
  History history;
  history.Record({0, "", "a", 0, 0, 1, 1}, false, 0);
  history.Record({1, "", "b", 1, 1, 2, 2}, false, 0);
  Expect(history.Undo().has_value());
  Expect(history.RedoCount() == 1);
  history.Record({1, "", "c", 1, 1, 2, 2}, false, 0);
  Expect(history.RedoCount() == 0);
}

void TestClearForgetsEveryStepAndStopsMerging() {
  History history;
  history.Record(Typed(0, 'a'), true, 0);
  Expect(history.Undo().has_value());
  history.Record(Typed(0, 'a'), true, 10 * kMs);
  history.Clear();
  Expect(history.UndoCount() == 0 && history.RedoCount() == 0);
  history.Record(Typed(1, 'b'), true, 20 * kMs);
  history.Record(Typed(2, 'c'), true, 30 * kMs);
  Expect(history.UndoCount() == 1);
  Expect(Undone(history).inserted == "bc");
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestUndoGivesTheLastStepAndRedoGivesItBack();
  TestWithNothingToUndoOrRedoThereIsNoStep();
  TestStepsComeBackInReverseOrder();
  TestAHundredStepsAreKeptAndTheOldestIsDropped();
  TestATypedInsertionRightAfterAnotherJoinsItsStep();
  TestAPauseOfASecondStartsANewStep();
  TestEachInsertionRestartsThePauseBeingMeasured();
  TestAnotherKeyOrAPressBetweenStartsANewStep();
  TestAnEditThatIsNotTypingIsItsOwnStepAndEndsTheTyping();
  TestTypedTextThatReplacesASelectionIsNotMerged();
  TestTypingAwayFromTheLastTypedTextIsNotMerged();
  TestTypingAfterAnUndoStartsANewStep();
  TestANewEditDropsEveryRedo();
  TestClearForgetsEveryStepAndStopsMerging();
  return check_status();
}
