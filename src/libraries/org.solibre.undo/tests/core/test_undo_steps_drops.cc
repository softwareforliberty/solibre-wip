// Covers: toolkit-parts R47, R48, R49, Q4, app-framework R2
//
// The undo stack's clean mark and drops, and its memory: the mark lost on
// every case R47 names, a reversal that changed nothing, the room a running
// reversal registers into, and every allocation failing in turn with the
// app's value never half changed.
#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include <solibre/undo/error.h>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../../tests/support/cxx/failing_memory.h"
#include "core/undo_steps.h"
#include "undo_fixtures.h"

// The values are the cases' own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)
// jscpd:ignore-start (each case sets up the same rig and checks the same
// calls, as the cases of one table would)
namespace {

using solibre::testing::Expect;
using solibre::testing::FailingMemory;
using solibre::undo::Error;
using solibre::undo::detail::StepOptions;
using solibre::undo::detail::UndoOutcome;
using solibre::undo::detail::UndoRan;
using solibre::undo::detail::UndoSteps;
using solibre::undo::detail::testing::Doc;
using solibre::undo::detail::testing::ExpectAStepOfNoOwnerIsNeverOffered;
using solibre::undo::detail::testing::
    ExpectATypingStepJoinsAtOnceUnlessAGroupIsOpen;
using solibre::undo::detail::testing::
    ExpectDroppingARedoStepBetweenThePlaceAndTheMarkLosesIt;
using solibre::undo::detail::testing::
    ExpectDroppingAStepAboveTheMarkInTheRedoListKeepsIt;
using solibre::undo::detail::testing::ExpectDroppingAStepBelowTheMarkKeepsIt;
using solibre::undo::detail::testing::
    ExpectDroppingAStepBetweenThePlaceAndTheMarkLosesIt;
using solibre::undo::detail::testing::
    ExpectDroppingTheStepAtThePlaceKeepsAMarkAboveIt;
using solibre::undo::detail::testing::ExpectRemoveAllNeedsNoOpenGroup;
using solibre::undo::detail::testing::ExpectTakeChangedReportsOncePerChange;
using solibre::undo::detail::testing::
    ExpectTheLimitIsAtMostAThousandAndKeepsThatMany;
using solibre::undo::detail::testing::
    ExpectTheMarkSurvivesTheLimitDroppingAnotherStep;
using solibre::undo::detail::testing::ExpectTheNamesAStepMayHave;
using solibre::undo::detail::testing::ExpectTwoStepsAreNotTheEmptyPlace;

void TestTheStackIsCleanExactlyWhileAtTheMark() {
  FailingMemory memory;
  UndoSteps steps(memory);
  Doc doc(&steps);
  Expect(steps.IsClean());
  Expect(doc.Set(1));
  Expect(!steps.IsClean());
  steps.EndTurn();
  Expect(!steps.IsClean());
  Expect(steps.SetClean().has_value() && steps.IsClean());
  Expect(doc.Set(2));
  steps.EndTurn();
  Expect(!steps.IsClean());
  Expect(steps.Undo().has_value() && steps.IsClean());
  Expect(steps.Undo().has_value() && !steps.IsClean());
  Expect(steps.Redo().has_value() && steps.IsClean());
}

void TestTheEmptyStackIsAPlaceTheMarkCanBeAt() {
  FailingMemory memory;
  UndoSteps steps(memory);
  Doc doc(&steps);
  Expect(steps.SetClean().has_value());
  Expect(doc.Set(1));
  steps.EndTurn();
  Expect(!steps.IsClean());
  Expect(steps.Undo().has_value() && steps.IsClean());
}

void TestTheMarkIsLostWhenTheLimitDropsItsStep() {
  FailingMemory memory;
  UndoSteps steps(memory);
  Doc doc(&steps);
  Expect(doc.Set(1));
  steps.EndTurn();
  Expect(steps.SetClean().has_value());
  Expect(steps.SetLimit(1).has_value());
  Expect(doc.Set(2));
  steps.EndTurn();
  Expect(steps.Undo().has_value() && !steps.IsClean());
  Expect(steps.SetClean().has_value() && steps.IsClean());
}

void TestTheMarkOnTheEmptyStackIsLostWhenTheOldestStepGoes() {
  FailingMemory memory;
  UndoSteps steps(memory);
  Doc doc(&steps);
  Expect(steps.SetClean().has_value());
  Expect(steps.SetLimit(1).has_value());
  Expect(doc.Set(1));
  steps.EndTurn();
  Expect(doc.Set(2));
  steps.EndTurn();
  Expect(steps.Undo().has_value() && !steps.IsClean());
}

void TestARegistrationDroppingTheRedoStepAtTheMarkLosesIt() {
  FailingMemory memory;
  UndoSteps steps(memory);
  Doc doc(&steps);
  Expect(doc.Set(1));
  steps.EndTurn();
  Expect(doc.Set(2));
  steps.EndTurn();
  Expect(steps.SetClean().has_value());
  Expect(steps.Undo().has_value());
  Expect(doc.Set(3));
  steps.EndTurn();
  Expect(steps.Undo().has_value() && !steps.IsClean());
  Expect(steps.Undo().has_value() && !steps.IsClean());
}

void TestMarkDirtyLosesTheMarkOnlyAtTheStacksPlace() {
  FailingMemory memory;
  UndoSteps steps(memory);
  Doc doc(&steps);
  Expect(doc.Set(1));
  steps.EndTurn();
  Expect(steps.SetClean().has_value());
  steps.MarkDirty();
  Expect(!steps.IsClean());
  Expect(steps.SetClean().has_value());
  Expect(doc.Set(2));
  steps.EndTurn();
  steps.MarkDirty();
  Expect(steps.Undo().has_value() && steps.IsClean());
}

void TestAChangeWithNoStepLosesTheMarkUntilTheNextSave() {
  FailingMemory memory;
  UndoSteps steps(memory);
  Expect(steps.IsClean());
  steps.LoseClean();
  Expect(!steps.IsClean());
  Expect(steps.SetClean().has_value() && steps.IsClean());
}

// R48. A step of two reversals, each given what it reports.
struct Reports {
  UndoSteps *steps;
  int *ran;
  UndoOutcome outcome;
  UndoOutcome operator()() const {
    ++*ran;
    if (outcome == UndoOutcome::kChanged) {
      const auto redo = steps->Register(
          "redo", Reports{.steps = steps, .ran = ran, .outcome = outcome});
      static_cast<void>(redo);
    }
    return outcome;
  }
};

void TestAReversalThatChangedNothingDropsItsStepAndStops() {
  FailingMemory memory;
  UndoSteps steps(memory);
  int ran = 0;
  Expect(steps
             .Register("a", Reports{.steps = &steps,
                                    .ran = &ran,
                                    .outcome = UndoOutcome::kChanged})
             .has_value());
  Expect(steps
             .Register("a", Reports{.steps = &steps,
                                    .ran = &ran,
                                    .outcome = UndoOutcome::kNothing})
             .has_value());
  steps.EndTurn();
  // The newest reversal reports nothing first: the other never runs, and
  // nothing is left to redo.
  Expect(steps.Undo().value() == UndoRan::kNothing);
  Expect(ran == 1 && !steps.CanUndo() && !steps.CanRedo());
}

void TestAStepStoppedPartWayKeepsWhatRanAsItsRedo() {
  FailingMemory memory;
  UndoSteps steps(memory);
  int ran = 0;
  Expect(steps
             .Register("a", Reports{.steps = &steps,
                                    .ran = &ran,
                                    .outcome = UndoOutcome::kNothing})
             .has_value());
  Expect(steps
             .Register("a", Reports{.steps = &steps,
                                    .ran = &ran,
                                    .outcome = UndoOutcome::kChanged})
             .has_value());
  steps.EndTurn();
  Expect(steps.Undo().value() == UndoRan::kChanged);
  Expect(ran == 2 && !steps.CanUndo() && steps.CanRedo());
}

void TestAStepWhoseFirstReversalReportsNothingKeepsNoRedo() {
  FailingMemory memory;
  UndoSteps steps(memory);
  int ran = 0;
  Expect(steps
             .Register("a", Reports{.steps = &steps,
                                    .ran = &ran,
                                    .outcome = UndoOutcome::kNothing})
             .has_value());
  steps.EndTurn();
  Expect(steps.Undo().value() == UndoRan::kNothing);
  Expect(!steps.CanRedo() && !steps.CanUndo());
}

void TestAStepR48DropsLosesTheMarkWhateverRanBefore() {
  for (const bool part : {false, true}) {
    FailingMemory memory;
    UndoSteps steps(memory);
    Doc doc(&steps);
    int ran = 0;
    Expect(doc.Set(1));
    steps.EndTurn();
    if (part) {
      Expect(steps
                 .Register("a", Reports{.steps = &steps,
                                        .ran = &ran,
                                        .outcome = UndoOutcome::kNothing})
                 .has_value());
      Expect(steps
                 .Register("a", Reports{.steps = &steps,
                                        .ran = &ran,
                                        .outcome = UndoOutcome::kChanged})
                 .has_value());
    } else {
      Expect(steps
                 .Register("a", Reports{.steps = &steps,
                                        .ran = &ran,
                                        .outcome = UndoOutcome::kNothing})
                 .has_value());
    }
    steps.EndTurn();
    // Saved with the step on the stack; it can't be undone, so the stack
    // is never clean over the change again, though it is at the old place.
    Expect(steps.SetClean().has_value() && steps.IsClean());
    Expect(steps.Undo().has_value());
    Expect(!steps.IsClean());
    Expect(steps.CanRedo() == part);
    Expect(steps.Redo().has_value() && !steps.IsClean());
  }
}

void TestAStepR48DropsBelowTheMarkedPlaceLosesTheMarkToo() {
  FailingMemory memory;
  UndoSteps steps(memory);
  Doc doc(&steps);
  int ran = 0;
  Expect(doc.Set(1));
  steps.EndTurn();
  Expect(steps.SetClean().has_value());
  Expect(steps
             .Register("a", Reports{.steps = &steps,
                                    .ran = &ran,
                                    .outcome = UndoOutcome::kNothing})
             .has_value());
  steps.EndTurn();
  // The place before the step is the mark, yet its change was not undone.
  Expect(steps.Undo().has_value());
  Expect(!steps.IsClean());
}

// R49: while a reversal runs it may register one reversal no larger than
// itself; a second, or a larger one, is `kOutOfRange` and isn't kept.
struct Small {
  int *value;
  int to;
  UndoOutcome operator()() const {
    *value = to;
    return UndoOutcome::kChanged;
  }
};

struct Big {
  int *value;
  int to;
  std::array<char, 64> padding{};
  UndoOutcome operator()() const {
    *value = to;
    return UndoOutcome::kChanged;
  }
};

// Registers its own opposite (the same size) in its undo, then tries `Extra`
// and keeps what it was told.
template <typename Extra>
struct Greedy {
  UndoSteps *steps;
  int *value;
  int to;
  Error *told;
  UndoOutcome operator()() const {
    const int now = *value;
    *value = to;
    const auto opposite =
        steps->Register("Greedy", Greedy{steps, value, now, told});
    static_cast<void>(opposite);
    const auto more = steps->Register("Extra", Extra{value, 99});
    *told = more.has_value() ? Error::kNoMemory : more.error();
    return UndoOutcome::kChanged;
  }
};

void TestAReversalMayRegisterOneReversalNoLargerThanItself() {
  for (const bool larger : {false, true}) {
    FailingMemory memory;
    UndoSteps steps(memory);
    int value = 1;
    Error told = Error::kNoMemory;
    const auto registered =
        larger ? steps.Register("Greedy", Greedy<Big>{.steps = &steps,
                                                      .value = &value,
                                                      .to = 0,
                                                      .told = &told})
               : steps.Register("Greedy", Greedy<Small>{.steps = &steps,
                                                        .value = &value,
                                                        .to = 0,
                                                        .told = &told});
    Expect(registered.has_value());
    steps.EndTurn();
    Expect(steps.Undo().value() == UndoRan::kChanged);
    // The second registration, whatever its size, was refused and not kept;
    // the app's value is what the first reversal set, and the redo is one.
    Expect(told == Error::kOutOfRange);
    Expect(value == 0 && steps.CanRedo() && !steps.CanUndo());
    Expect(steps.Redo().value() == UndoRan::kChanged);
    Expect(value == 1 && steps.CanUndo() && !steps.CanRedo());
    Expect(told == Error::kOutOfRange);
  }
}

struct RegistersBig {
  UndoSteps *steps;
  int *value;
  Error *told;
  UndoOutcome operator()() const {
    *value = 0;
    const auto result = steps->Register("Big", Big{.value = value, .to = 1});
    *told = result.has_value() ? Error::kNoMemory : result.error();
    return UndoOutcome::kChanged;
  }
};

void TestALargerRegistrationIsOutOfRangeAndLeavesNoRedo() {
  FailingMemory memory;
  UndoSteps steps(memory);
  int value = 1;
  Error told = Error::kNoMemory;
  Expect(steps
             .Register(
                 "Big",
                 RegistersBig{.steps = &steps, .value = &value, .told = &told})
             .has_value());
  steps.EndTurn();
  Expect(steps.Undo().value() == UndoRan::kChanged);
  Expect(told == Error::kOutOfRange && value == 0);
  Expect(!steps.CanRedo() && !steps.CanUndo());
}

// Two reversals of one step, of different sizes: each has room of its own.
void TestEachReversalOfAStepHasItsOwnRoom() {
  FailingMemory memory;
  UndoSteps steps(memory);
  int a = 1;
  int b = 1;
  Error told_a = Error::kNoMemory;
  Error told_b = Error::kNoMemory;
  Expect(
      steps
          .Register("Two",
                    Greedy<Small>{
                        .steps = &steps, .value = &a, .to = 0, .told = &told_a})
          .has_value());
  Expect(
      steps
          .Register("Two",
                    Greedy<Big>{
                        .steps = &steps, .value = &b, .to = 0, .told = &told_b})
          .has_value());
  steps.EndTurn();
  Expect(steps.Undo().value() == UndoRan::kChanged);
  Expect(a == 0 && b == 0 && told_a == Error::kOutOfRange &&
         told_b == Error::kOutOfRange);
  Expect(steps.Redo().value() == UndoRan::kChanged);
  Expect(a == 1 && b == 1 && steps.CanUndo());
}

void TestRegisteringOutsideAReversalNeverUsesAHeldSlot() {
  FailingMemory memory;
  UndoSteps steps(memory);
  Doc doc(&steps);
  Expect(doc.Set(1));
  steps.EndTurn();
  Expect(steps.Undo().has_value() && steps.Redo().has_value());
  // Nothing of the run's room is left behind.
  const std::int64_t live = memory.live();
  Expect(doc.Set(2));
  steps.EndTurn();
  Expect(memory.live() > live);
}

void TestAnUndoThatCannotHoldItsRoomChangesNothing() {
  for (std::int64_t at = 0; at < 3; ++at) {
    FailingMemory memory;
    UndoSteps steps(memory);
    Doc doc(&steps);
    Expect(doc.Set(1));
    Expect(doc.Set(2));
    steps.EndTurn();
    memory.FailFrom(at);
    const auto result = steps.Undo();
    // The room is a step and a block for each of the step's two reversals.
    Expect(result.error() == Error::kNoMemory);
    Expect(doc.value == 2 && steps.CanUndo() && !steps.CanRedo());
    memory.FailFrom(-1);
    Expect(steps.Undo().value() == UndoRan::kChanged && doc.value == 0);
    Expect(steps.Redo().value() == UndoRan::kChanged && doc.value == 2);
  }
}

void TestARedoThatCannotHoldItsRoomKeepsTheStep() {
  FailingMemory memory;
  UndoSteps steps(memory);
  Doc doc(&steps);
  Expect(doc.Set(1));
  steps.EndTurn();
  Expect(steps.Undo().has_value());
  memory.FailFrom(0);
  Expect(steps.Redo().error() == Error::kNoMemory);
  Expect(steps.CanRedo() && doc.value == 0);
  memory.FailFrom(-1);
  Expect(steps.Redo().has_value() && doc.value == 1);
}

// Q4: every allocation failing in turn; the app's value is never half
// changed, the model of what was done matches it, and nothing leaks.
void TestEveryAllocationFailingInTurnLeavesTheAppAndTheStackConsistent() {
  bool failed_somewhere = false;
  for (std::int64_t at = 0; at < 60; ++at) {
    FailingMemory memory(at);
    {
      UndoSteps steps(memory);
      Doc doc(&steps);
      std::vector<int> undo{0};  // values to come back to, the app's model
      std::vector<int> redo;
      const auto set = [&](int to) {
        steps.EndTurn();
        if (doc.Set(to)) {
          undo.push_back(to);
          redo.clear();
        }
        steps.EndTurn();
        Expect(doc.value == undo.back());
      };
      set(1);
      set(2);
      for (int round = 0; round < 3; ++round) {
        const auto result = steps.Undo();
        if (result && *result == UndoRan::kChanged) {
          redo.push_back(undo.back());
          undo.pop_back();
        } else if (!result) {
          failed_somewhere = true;
          Expect(result.error() == Error::kNoMemory);
        }
        Expect(doc.value == undo.back());
      }
      for (int round = 0; round < 3; ++round) {
        const auto result = steps.Redo();
        if (result && *result == UndoRan::kChanged) {
          undo.push_back(redo.back());
          redo.pop_back();
        } else if (!result) {
          failed_somewhere = true;
        }
        Expect(doc.value == undo.back());
      }
      set(3);
    }
    Expect(memory.live() == 0);
  }
  Expect(failed_somewhere);
}

void TestEveryAllocationOfATypingStepFailingInTurnLeavesNoLeak() {
  for (std::int64_t at = 0; at < 8; ++at) {
    FailingMemory memory(at);
    {
      UndoSteps steps(memory);
      Doc doc(&steps);
      static_cast<void>(doc.Set(1));
      static_cast<void>(doc.Set(2, StepOptions{.standalone = true}));
      const auto grouped = steps.BeginGroup();
      static_cast<void>(grouped);
      static_cast<void>(doc.Set(3, StepOptions{.standalone = true}));
      steps.EndTurn();
    }
    Expect(memory.live() == 0, "leak at " + std::to_string(at));
  }
}

// jscpd:ignore-end
}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)

int main() {
  TestTheStackIsCleanExactlyWhileAtTheMark();
  TestTheEmptyStackIsAPlaceTheMarkCanBeAt();
  TestTheMarkIsLostWhenTheLimitDropsItsStep();
  TestTheMarkOnTheEmptyStackIsLostWhenTheOldestStepGoes();
  TestARegistrationDroppingTheRedoStepAtTheMarkLosesIt();
  ExpectDroppingAStepBetweenThePlaceAndTheMarkLosesIt();
  ExpectDroppingARedoStepBetweenThePlaceAndTheMarkLosesIt();
  ExpectDroppingAStepBelowTheMarkKeepsIt();
  ExpectDroppingAStepAboveTheMarkInTheRedoListKeepsIt();
  ExpectDroppingAStepBetweenThePlaceAndTheMarkLosesIt();
  ExpectDroppingARedoStepBetweenThePlaceAndTheMarkLosesIt();
  ExpectDroppingAStepBelowTheMarkKeepsIt();
  ExpectDroppingAStepAboveTheMarkInTheRedoListKeepsIt();
  TestMarkDirtyLosesTheMarkOnlyAtTheStacksPlace();
  TestAChangeWithNoStepLosesTheMarkUntilTheNextSave();
  ExpectTakeChangedReportsOncePerChange();
  ExpectTakeChangedReportsOncePerChange();
  TestAReversalThatChangedNothingDropsItsStepAndStops();
  TestAStepStoppedPartWayKeepsWhatRanAsItsRedo();
  TestAStepWhoseFirstReversalReportsNothingKeepsNoRedo();
  TestAStepR48DropsLosesTheMarkWhateverRanBefore();
  TestAStepR48DropsBelowTheMarkedPlaceLosesTheMarkToo();
  TestAReversalMayRegisterOneReversalNoLargerThanItself();
  TestALargerRegistrationIsOutOfRangeAndLeavesNoRedo();
  TestEachReversalOfAStepHasItsOwnRoom();
  TestRegisteringOutsideAReversalNeverUsesAHeldSlot();
  TestAnUndoThatCannotHoldItsRoomChangesNothing();
  TestARedoThatCannotHoldItsRoomKeepsTheStep();
  TestEveryAllocationFailingInTurnLeavesTheAppAndTheStackConsistent();
  TestEveryAllocationOfATypingStepFailingInTurnLeavesNoLeak();
  ExpectTheNamesAStepMayHave();
  ExpectTheLimitIsAtMostAThousandAndKeepsThatMany();
  ExpectRemoveAllNeedsNoOpenGroup();
  ExpectTheMarkSurvivesTheLimitDroppingAnotherStep();
  ExpectTwoStepsAreNotTheEmptyPlace();
  ExpectDroppingTheStepAtThePlaceKeepsAMarkAboveIt();
  ExpectAStepOfNoOwnerIsNeverOffered();
  ExpectATypingStepJoinsAtOnceUnlessAGroupIsOpen();
  return check_status();
}
