// Covers: app-framework R5, file-tracking R15
//
// What the stack offers the toolkit's Typing steps and the framework's Reload
// step: a keyed step of its own, never grouped and not paused, placed above an
// open group's step when the group closes; dropping steps by key, unrun, or
// putting the latest undone or redone one back across the stack; the clean
// mark's two rules; word of each step an app registers; and the reset the
// toolkit's link makes when it goes.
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
  Expect(stack.StandIns()
             .Register(name, Writes{.order = &order, .letter = letter}, key)
             .has_value());
}

// A stand-in's reversal that registers its opposite, as a Typing step's does.
struct Flips {
  UndoStack *stack;
  bool redo;
  UndoResult operator()() const {
    const auto opposite = stack->StandIns().Register(
        "Typing", Flips{.stack = stack, .redo = !redo},
        StepKey{.owner = 2, .detail = 1});
    Expect(opposite.has_value());
    return UndoResult::kChanged;
  }
};

void TestAKeyedStepIsAStepOfItsOwnPlacedAboveAnOpenGroupsStep() {
  UndoStack stack;
  std::string order;
  Expect(stack.BeginGroup().has_value());
  Expect(stack.Register("Outer", Writes{.order = &order, .letter = 'O'})
             .has_value());
  Hold(stack, "Typing", order, 'T', StepKey{.owner = 1, .detail = 1});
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
  Expect(stack.Register("First", Writes{.order = &order, .letter = 'A'})
             .has_value());
  Hold(stack, "Typing", order, 'T', StepKey{.owner = 1, .detail = 1});
  Expect(stack.Register("Second", Writes{.order = &order, .letter = 'B'})
             .has_value());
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
  Expect(stack.Register("Paused", Writes{.order = &order, .letter = 'P'})
             .has_value());
  Hold(stack, "Typing", order, 'T', StepKey{.owner = 1, .detail = 1});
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
  const auto refused = stack.StandIns().Register(
      "Typing", Writes{.order = &order, .letter = 'T'},
      StepKey{.owner = 1, .detail = 1});
  Expect(!refused.has_value() && refused.error() == Error::kNoMemory);
  memory.FailFrom(-1);
  stack.EndTurn();
  Expect(!stack.CanUndo());
}

void TestAReversalRegistersItsOppositeAsAKeyedStep() {
  UndoStack stack;
  Expect(stack.StandIns()
             .Register("Typing", Flips{.stack = &stack, .redo = false},
                       StepKey{.owner = 2, .detail = 1})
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
  Hold(stack, "A", order, 'A', StepKey{.owner = 5, .detail = 1});
  Hold(stack, "B", order, 'B', StepKey{.owner = 6, .detail = 1});
  Hold(stack, "C", order, 'C', StepKey{.owner = 5, .detail = 2});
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
  Expect(stand_ins
             .Register("None", Writes{.order = &order, .letter = 'N'},
                       StepKey{.owner = 0, .detail = 1})
             .has_value());
  stack.EndTurn();
  stand_ins.DropIf([](const StepKey &) { return true; });
  Expect(stack.CanUndo());
}

void TestDropIfDropsRedoSteps() {
  UndoStack stack;
  auto &stand_ins = stack.StandIns();
  Expect(stand_ins
             .Register("A", Flips{.stack = &stack, .redo = false},
                       StepKey{.owner = 2, .detail = 1})
             .has_value());
  stack.EndTurn();
  Expect(stack.Undo().has_value() && stack.CanRedo());
  stand_ins.DropIf([](const StepKey &key) { return key.owner == 2; });
  Expect(!stack.CanRedo() && !stack.CanUndo());
}

void TestDroppingTheStepAtTheCleanMarkLosesIt() {
  UndoStack stack;
  std::string order;
  auto &stand_ins = stack.StandIns();
  Hold(stack, "A", order, 'A', StepKey{.owner = 5, .detail = 1});
  stack.EndTurn();
  Expect(stack.SetClean().has_value() && stack.IsClean());
  stand_ins.DropIf([](const StepKey &key) { return key.owner == 5; });
  Expect(!stack.IsClean());
}

// A stack at its mark, which `spoil` makes not clean until the next mark.
void ExpectSpoiledUntilTheNextMark(void (StandIns::*spoil)()) {
  UndoStack stack;
  std::string order;
  Expect(
      stack.Register("A", Writes{.order = &order, .letter = 'A'}).has_value());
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
  Expect(stack.Register("App", Writes{.order = &order, .letter = 'A'})
             .has_value());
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
             .Register("Typing", Flips{.stack = &stack, .redo = false},
                       StepKey{.owner = 2, .detail = 1})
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
  Expect(stack
             .Register(std::string(60, 'x'),
                       Writes{.order = &order, .letter = 'A'})
             .error() == Error::kOutOfRange);
  Expect(breaks == 0);
}

void TestOnBreakDoesNotRunForAReversal() {
  UndoStack stack;
  int breaks = 0;
  stack.StandIns().OnBreak([&breaks] { ++breaks; });
  std::string order;
  Expect(stack.Register("Typed", Writes{.order = &order, .letter = 'A'})
             .has_value());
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
  Expect(stack.Register("App", Writes{.order = &order, .letter = 'A'})
             .has_value());
  stack.EndTurn();
  Expect(stand_ins
             .Register("Typing", Writes{.order = &order, .letter = 'T'},
                       StepKey{.owner = 1, .detail = 1})
             .has_value());
  stack.EndTurn();
  stand_ins.Reset();
  Expect(order.empty());
  // The keyed step is gone, and the app's stays.
  Expect(stack.UndoName() == "App");
  const int before = breaks;
  Expect(stack.Register("Again", Writes{.order = &order, .letter = 'B'})
             .has_value());
  Expect(breaks == before);
}

// A reversal that registers a twin of itself under the same key, as a step
// whose `Read` failed does, and says it changed something.
struct Twins {
  UndoStack *stack;
  std::string *order;
  StepKey key;
  char letter = 'T';
  UndoResult operator()() const {
    order->push_back(letter);
    const auto twin = stack->StandIns().Register(
        "Reload",
        Twins{.stack = stack, .order = order, .key = key, .letter = letter},
        key);
    Expect(twin.has_value());
    return UndoResult::kChanged;
  }
};

// Registers a twin-making step under `key`, which writes `letter` when it runs.
void HoldTwin(UndoStack &stack, std::string &order, const StepKey &key,
              char letter = 'T') {
  Expect(stack.StandIns()
             .Register("Reload",
                       Twins{.stack = &stack,
                             .order = &order,
                             .key = key,
                             .letter = letter},
                       key)
             .has_value());
}

// The key (2, 7), with a twin-making step held under it as the stack's last
// turn.
StepKey HoldTwinForATurn(UndoStack &stack, std::string &order) {
  const StepKey key{.owner = 2, .detail = 7};
  HoldTwin(stack, order, key);
  stack.EndTurn();
  return key;
}

void TestRestorePutsTheLatestUndoneStepBackUnrun() {
  UndoStack stack;
  std::string order;
  const StepKey key = HoldTwinForATurn(stack, order);
  Expect(stack.Undo().has_value() && stack.CanRedo() && !stack.CanUndo());
  Expect(order == "T");
  Expect(stack.StandIns().Restore(key));
  Expect(stack.CanUndo() && !stack.CanRedo());
  Expect(order == "T");
}

void TestAnAlreadyPutBackStepIsNotRestoredAgain() {
  UndoStack stack;
  std::string order;
  const StepKey key = HoldTwinForATurn(stack, order);
  Expect(stack.Undo().has_value());
  Expect(stack.StandIns().Restore(key));
  Expect(!stack.StandIns().Restore(key));
  Expect(stack.CanUndo() && !stack.CanRedo());
}

void TestRestoreLeavesTheCleanMarkWhereItWas() {
  UndoStack stack;
  std::string order;
  const StepKey key = HoldTwinForATurn(stack, order);
  Expect(stack.SetClean().has_value() && stack.IsClean());
  Expect(stack.Undo().has_value() && !stack.IsClean());
  Expect(stack.StandIns().Restore(key));
  Expect(stack.IsClean());
}

void TestRestorePutsTheLatestRedoneStepBackUnrun() {
  UndoStack stack;
  const StepKey key{.owner = 2, .detail = 1};
  Expect(stack.StandIns()
             .Register("Typing", Flips{.stack = &stack, .redo = false}, key)
             .has_value());
  stack.EndTurn();
  Expect(stack.Undo().has_value() && stack.Redo().has_value());
  Expect(stack.CanUndo() && !stack.CanRedo());
  Expect(stack.StandIns().Restore(key));
  Expect(!stack.CanUndo() && stack.CanRedo());
  Expect(!stack.StandIns().Restore(key));
  Expect(!stack.CanUndo() && stack.CanRedo());
}

void TestRestoreRefusesAStepThatIsNotTheLatestRun() {
  UndoStack stack;
  std::string order;
  const StepKey first{.owner = 2, .detail = 1};
  const StepKey second{.owner = 2, .detail = 2};
  HoldTwin(stack, order, first, 'A');
  HoldTwin(stack, order, second, 'B');
  stack.EndTurn();
  // Neither has been run.
  Expect(!stack.StandIns().Restore(first));
  Expect(!stack.StandIns().Restore(second));
  Expect(stack.Undo().has_value() && stack.Undo().has_value());
  Expect(order == "BA");
  // The first was undone last.
  Expect(!stack.StandIns().Restore(second));
  Expect(stack.StandIns().Restore(first));
  Expect(stack.CanUndo() && stack.CanRedo());
  Expect(stack.Undo().has_value() && order == "BAA");
}

void TestRestoreNeverMatchesTheNoOwnerKey() {
  UndoStack stack;
  std::string order;
  const StepKey none{.owner = 0, .detail = 0};
  HoldTwin(stack, order, none);
  stack.EndTurn();
  Expect(stack.Undo().has_value());
  Expect(!stack.StandIns().Restore(StepKey{.owner = 0, .detail = 0}));
  Expect(stack.CanRedo() && !stack.CanUndo());
}

// A reversal that, while it runs, asks to put back the step under `other`,
// then registers a twin of itself under its own key.
struct RestoresWhileRunning {
  UndoStack *stack;
  StepKey key;
  StepKey other;
  bool *answer;
  UndoResult operator()() const {
    *answer = stack->StandIns().Restore(other);
    const auto twin = stack->StandIns().Register(
        "Reload",
        RestoresWhileRunning{
            .stack = stack, .key = key, .other = other, .answer = answer},
        key);
    Expect(twin.has_value());
    return UndoResult::kChanged;
  }
};

void TestRestoreRefusesWhileTheStackRuns() {
  UndoStack stack;
  std::string order;
  bool answer = true;
  const StepKey first{.owner = 2, .detail = 1};
  const StepKey second{.owner = 2, .detail = 2};
  HoldTwin(stack, order, first);
  Expect(stack.StandIns()
             .Register("Asks",
                       RestoresWhileRunning{.stack = &stack,
                                            .key = second,
                                            .other = first,
                                            .answer = &answer},
                       second)
             .has_value());
  stack.EndTurn();
  Expect(stack.Undo().has_value() && stack.Undo().has_value());
  // The first step is now the latest redone, so only the run itself stops a
  // Restore of it.
  Expect(stack.Redo().has_value());
  answer = true;
  Expect(stack.Redo().has_value());
  Expect(!answer);
}

void TestTheStepKeyOwnerRangesAreDisjointAndInOrder() {
  using solibre::undo::kAppFrameworkOwner;
  using solibre::undo::kFirstAppOwner;
  using solibre::undo::kFirstToolkitOwner;
  using solibre::undo::kLastAppOwner;
  Expect(kAppFrameworkOwner == 1);
  Expect(kFirstAppOwner == 2);
  Expect(kLastAppOwner == 0xFFFFFFFFU);
  Expect(kFirstToolkitOwner == 0x100000000ULL);
}

void TestAStackHasExactlyOneSetOfStandInsOverItsMemory() {
  FailingMemory memory;
  UndoStack stack(memory);
  Expect(&stack.StandIns() == &stack.StandIns());
  // The stack's memory counts, over the port it was given, which it allocates
  // through as before.
  auto &counting = stack.StandIns().Memory();
  Expect(&counting != &memory);
  const auto block = counting.Allocate(64);
  Expect(block.has_value() && memory.live() == 64);
  if (block.has_value()) {
    counting.Free(*block, 64);
  }
  Expect(memory.live() == 0);
}

// Covers: file-tracking R40: bytes fit while the held ones plus them are within
// the byte limit, and always with none set.
void TestFitsSaysWhetherMoreBytesStayWithinTheByteLimit() {
  UndoStack stack;
  Expect(stack.StandIns().Fits(1000000));
  stack.SetByteLimit(stack.HeldBytes() + 100);
  Expect(stack.StandIns().Fits(100));
  Expect(!stack.StandIns().Fits(101));
  stack.SetByteLimit(0);
  Expect(stack.StandIns().Fits(1000000));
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
  TestRestorePutsTheLatestUndoneStepBackUnrun();
  TestAnAlreadyPutBackStepIsNotRestoredAgain();
  TestRestoreLeavesTheCleanMarkWhereItWas();
  TestRestorePutsTheLatestRedoneStepBackUnrun();
  TestRestoreRefusesAStepThatIsNotTheLatestRun();
  TestRestoreNeverMatchesTheNoOwnerKey();
  TestRestoreRefusesWhileTheStackRuns();
  TestTheStepKeyOwnerRangesAreDisjointAndInOrder();
  TestAStackHasExactlyOneSetOfStandInsOverItsMemory();
  TestFitsSaysWhetherMoreBytesStayWithinTheByteLimit();
  return check_status();
}
