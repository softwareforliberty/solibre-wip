// Covers: app-framework R5
//
// What the stack offers the toolkit's Typing steps: a keyed step of its own,
// never grouped and not paused, placed above an open group's step when the
// group closes; dropping steps by key, unrun; the clean mark's two rules; word
// of each step an app registers; and the reset the toolkit's link makes when
// it goes.
#include <string>

#include <solibre/undo/error.h>
#include <solibre/undo/stand_ins.h>
#include <solibre/undo/undo_stack.h>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../../tests/support/cxx/failing_memory.h"

// The values are the cases' own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)
namespace {

using solibre::testing::Expect;
using solibre::testing::FailingMemory;
using solibre::undo::Error;
using solibre::undo::StandIns;
using solibre::undo::StepKey;
using solibre::undo::UndoResult;
using solibre::undo::UndoStack;

// A reversal that writes down that it ran, as `letter`.
struct Writes {
  std::string *order;
  char letter;
  UndoResult operator()() const {
    order->push_back(letter);
    return UndoResult::kChanged;
  }
};

// Registers a step named `name` that writes `letter` to `order`, under `key`.
void Hold(UndoStack &stack, const char *name, std::string &order, char letter,
          const StepKey &key) {
  Expect(
      stack.StandIns().Register(name, Writes{&order, letter}, key).has_value());
}

// A stand-in's reversal that registers its opposite, as a Typing step's does.
struct Flips {
  UndoStack *stack;
  bool redo;
  UndoResult operator()() const {
    const auto opposite = stack->StandIns().Register(
        "Typing", Flips{stack, !redo}, StepKey{2, 1});
    Expect(opposite.has_value());
    return UndoResult::kChanged;
  }
};

void TestAKeyedStepIsAStepOfItsOwnPlacedAboveAnOpenGroupsStep() {
  UndoStack stack;
  std::string order;
  Expect(stack.BeginGroup().has_value());
  Expect(stack.Register("Outer", Writes{&order, 'O'}).has_value());
  Expect(stack.StandIns()
             .Register("Typing", Writes{&order, 'T'}, StepKey{1, 1})
             .has_value());
  Expect(stack.EndGroup().has_value());
  stack.EndTurn();
  Expect(stack.UndoName() == "Typing");
  Expect(stack.Undo().has_value() && stack.Undo().has_value());
  Expect(order == "TO");
  Expect(!stack.CanUndo());
}

void TestKeyedStepsAndAppStepsOfOneTurnKeepTheOrderTheyCameIn() {
  UndoStack stack;
  std::string order;
  Expect(stack.Register("First", Writes{&order, 'A'}).has_value());
  Expect(stack.StandIns()
             .Register("Typing", Writes{&order, 'T'}, StepKey{1, 1})
             .has_value());
  Expect(stack.Register("Second", Writes{&order, 'B'}).has_value());
  stack.EndTurn();
  for (int step = 0; step < 3; ++step) {
    Expect(stack.Undo().has_value());
  }
  Expect(order == "BTA" && !stack.CanUndo());
}

void TestAKeyedStepIsKeptWhilePaused() {
  UndoStack stack;
  std::string order;
  stack.Pause();
  Expect(stack.Register("Paused", Writes{&order, 'P'}).has_value());
  Expect(stack.StandIns()
             .Register("Typing", Writes{&order, 'T'}, StepKey{1, 1})
             .has_value());
  Expect(stack.Resume().has_value());
  stack.EndTurn();
  Expect(stack.Undo().has_value());
  Expect(order == "T" && !stack.CanUndo());
}

void TestAKeyedStepThatCannotBeHeldGivesNoMemoryAndChangesNothing() {
  FailingMemory memory;
  UndoStack stack(memory);
  memory.FailFrom(0);
  std::string order;
  const auto refused =
      stack.StandIns().Register("Typing", Writes{&order, 'T'}, StepKey{1, 1});
  Expect(!refused.has_value() && refused.error() == Error::kNoMemory);
  memory.FailFrom(-1);
  stack.EndTurn();
  Expect(!stack.CanUndo());
}

void TestAReversalRegistersItsOppositeAsAKeyedStep() {
  UndoStack stack;
  Expect(stack.StandIns()
             .Register("Typing", Flips{&stack, false}, StepKey{2, 1})
             .has_value());
  stack.EndTurn();
  Expect(stack.Undo().has_value());
  Expect(!stack.CanUndo() && stack.CanRedo() && stack.RedoName() == "Typing");
  Expect(stack.Redo().has_value());
  Expect(stack.CanUndo() && !stack.CanRedo());
}

void TestDropIfDropsEachStepWhoseKeyItAcceptsUnrun() {
  UndoStack stack;
  std::string order;
  auto &stand_ins = stack.StandIns();
  Hold(stack, "A", order, 'A', StepKey{5, 1});
  Hold(stack, "B", order, 'B', StepKey{6, 1});
  Hold(stack, "C", order, 'C', StepKey{5, 2});
  stack.EndTurn();
  stand_ins.DropIf([](const StepKey &key) { return key.owner == 5; });
  Expect(order.empty());
  Expect(stack.Undo().has_value() && order == "B");
  Expect(!stack.CanUndo());
}

void TestAStepOfNoOwnerIsNeverOffered() {
  UndoStack stack;
  std::string order;
  auto &stand_ins = stack.StandIns();
  Expect(stand_ins.Register("None", Writes{&order, 'N'}, StepKey{0, 1})
             .has_value());
  stack.EndTurn();
  stand_ins.DropIf([](const StepKey &) { return true; });
  Expect(stack.CanUndo());
}

void TestDropIfDropsRedoSteps() {
  UndoStack stack;
  auto &stand_ins = stack.StandIns();
  Expect(
      stand_ins.Register("A", Flips{&stack, false}, StepKey{2, 1}).has_value());
  stack.EndTurn();
  Expect(stack.Undo().has_value() && stack.CanRedo());
  stand_ins.DropIf([](const StepKey &key) { return key.owner == 2; });
  Expect(!stack.CanRedo() && !stack.CanUndo());
}

void TestDroppingTheStepAtTheCleanMarkLosesIt() {
  UndoStack stack;
  std::string order;
  auto &stand_ins = stack.StandIns();
  Hold(stack, "A", order, 'A', StepKey{5, 1});
  stack.EndTurn();
  Expect(stack.SetClean().has_value() && stack.IsClean());
  stand_ins.DropIf([](const StepKey &key) { return key.owner == 5; });
  Expect(!stack.IsClean());
}

// A stack at its mark, which `spoil` makes not clean until the next mark.
void ExpectSpoiledUntilTheNextMark(void (StandIns::*spoil)()) {
  UndoStack stack;
  std::string order;
  Expect(stack.Register("A", Writes{&order, 'A'}).has_value());
  stack.EndTurn();
  Expect(stack.SetClean().has_value() && stack.IsClean());
  (stack.StandIns().*spoil)();
  Expect(!stack.IsClean());
  Expect(stack.SetClean().has_value() && stack.IsClean());
}

void TestMarkDirtyMakesAStackAtItsMarkNotClean() {
  ExpectSpoiledUntilTheNextMark(&StandIns::MarkDirty);
}

void TestLoseCleanKeepsAStackNotCleanUntilTheNextMark() {
  ExpectSpoiledUntilTheNextMark(&StandIns::LoseClean);
}

void TestOnBreakRunsAfterEachAppStepAndEachMarkOrRemovalThatSucceeds() {
  UndoStack stack;
  std::string order;
  int breaks = 0;
  stack.StandIns().OnBreak([&breaks] { ++breaks; });
  Expect(stack.Register("App", Writes{&order, 'A'}).has_value());
  Expect(breaks == 1);
  Expect(stack.SetClean().has_value());
  Expect(breaks == 2);
  Expect(stack.RemoveAll().has_value());
  Expect(breaks == 3);
}

void TestOnBreakDoesNotRunForAStandIn() {
  UndoStack stack;
  int breaks = 0;
  stack.StandIns().OnBreak([&breaks] { ++breaks; });
  // A stand-in is not an app's step.
  Expect(stack.StandIns()
             .Register("Typing", Flips{&stack, false}, StepKey{2, 1})
             .has_value());
  Expect(breaks == 0);
}

void TestOnBreakDoesNotRunForAMarkOrRemovalThatFails() {
  UndoStack stack;
  int breaks = 0;
  stack.StandIns().OnBreak([&breaks] { ++breaks; });
  Expect(stack.BeginGroup().has_value());
  Expect(stack.SetClean().error() == Error::kOutOfRange);
  Expect(stack.RemoveAll().error() == Error::kOutOfRange);
  Expect(breaks == 0);
}

void TestOnBreakDoesNotRunForAStepThatFails() {
  UndoStack stack;
  std::string order;
  int breaks = 0;
  stack.StandIns().OnBreak([&breaks] { ++breaks; });
  Expect(stack.Register(std::string(60, 'x'), Writes{&order, 'A'}).error() ==
         Error::kOutOfRange);
  Expect(breaks == 0);
}

void TestOnBreakDoesNotRunForAReversal() {
  UndoStack stack;
  int breaks = 0;
  stack.StandIns().OnBreak([&breaks] { ++breaks; });
  std::string order;
  Expect(stack.Register("Typed", Writes{&order, 'A'}).has_value());
  stack.EndTurn();
  const int before = breaks;
  // What a reversal registers while Undo runs is the opposite, not new work.
  Expect(stack.Undo().has_value());
  Expect(breaks == before);
}

void TestResetDropsTheKeyedStepsAndTheOnBreakHandler() {
  UndoStack stack;
  std::string order;
  int breaks = 0;
  auto &stand_ins = stack.StandIns();
  stand_ins.OnBreak([&breaks] { ++breaks; });
  Expect(stack.Register("App", Writes{&order, 'A'}).has_value());
  stack.EndTurn();
  Expect(stand_ins.Register("Typing", Writes{&order, 'T'}, StepKey{1, 1})
             .has_value());
  stack.EndTurn();
  stand_ins.Reset();
  Expect(order.empty());
  // The keyed step is gone, and the app's stays.
  Expect(stack.UndoName() == "App");
  const int before = breaks;
  Expect(stack.Register("Again", Writes{&order, 'B'}).has_value());
  Expect(breaks == before);
}

void TestAStackHasExactlyOneSetOfStandInsOverItsMemory() {
  FailingMemory memory;
  UndoStack stack(memory);
  Expect(&stack.StandIns() == &stack.StandIns());
  Expect(&stack.StandIns().Memory() == &memory);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)

int main() {
  TestAKeyedStepIsAStepOfItsOwnPlacedAboveAnOpenGroupsStep();
  TestKeyedStepsAndAppStepsOfOneTurnKeepTheOrderTheyCameIn();
  TestAKeyedStepIsKeptWhilePaused();
  TestAKeyedStepThatCannotBeHeldGivesNoMemoryAndChangesNothing();
  TestAReversalRegistersItsOppositeAsAKeyedStep();
  TestDropIfDropsEachStepWhoseKeyItAcceptsUnrun();
  TestAStepOfNoOwnerIsNeverOffered();
  TestDropIfDropsRedoSteps();
  TestDroppingTheStepAtTheCleanMarkLosesIt();
  TestMarkDirtyMakesAStackAtItsMarkNotClean();
  TestLoseCleanKeepsAStackNotCleanUntilTheNextMark();
  TestOnBreakRunsAfterEachAppStepAndEachMarkOrRemovalThatSucceeds();
  TestOnBreakDoesNotRunForAStandIn();
  TestOnBreakDoesNotRunForAMarkOrRemovalThatFails();
  TestOnBreakDoesNotRunForAStepThatFails();
  TestOnBreakDoesNotRunForAReversal();
  TestResetDropsTheKeyedStepsAndTheOnBreakHandler();
  TestAStackHasExactlyOneSetOfStandInsOverItsMemory();
  return check_status();
}
