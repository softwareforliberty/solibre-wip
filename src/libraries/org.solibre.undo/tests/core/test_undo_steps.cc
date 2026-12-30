// Covers: toolkit-parts R43, R44, R45, R46, app-framework R2
//
// The undo stack's steps: reversals run newest first and register their redo,
// a turn's registrations make one step, groups and pauses, the limit, merges,
// the owner's key and a Typing step standing alone.
#include "core/undo_steps.h"

#include <string>

#include <solibre/undo/error.h>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../../tests/support/cxx/failing_memory.h"
#include "undo_fixtures.h"

// The values are the cases' own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)
// jscpd:ignore-start (each case sets up the same rig and checks the same
// calls, as the cases of one table would)
namespace {

using solibre::testing::Expect;
using solibre::testing::FailingMemory;
using solibre::undo::Error;
using solibre::undo::detail::StepKey;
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

void TestUndoRunsTheReversalAndRedoRunsWhatItRegistered() {
  FailingMemory memory;
  UndoSteps steps(memory);
  Doc doc(&steps);
  Expect(doc.Set(1));
  steps.EndTurn();
  Expect(doc.Set(2));
  steps.EndTurn();
  Expect(steps.CanUndo() && !steps.CanRedo() && steps.UndoName() == "Set");
  Expect(steps.Undo().value() == UndoRan::kChanged && doc.value == 1);
  Expect(steps.CanRedo() && steps.RedoName() == "Set");
  Expect(steps.Undo().value() == UndoRan::kChanged && doc.value == 0);
  Expect(!steps.CanUndo());
  Expect(steps.Undo().value() == UndoRan::kNothing);
  Expect(steps.Redo().value() == UndoRan::kChanged && doc.value == 1);
  Expect(steps.Redo().value() == UndoRan::kChanged && doc.value == 2);
  Expect(!steps.CanRedo() && steps.CanUndo());
}

void TestARegistrationOutsideUndoDropsTheRedoSteps() {
  FailingMemory memory;
  UndoSteps steps(memory);
  Doc doc(&steps);
  Expect(doc.Set(1));
  steps.EndTurn();
  Expect(steps.Undo().has_value() && steps.CanRedo());
  Expect(doc.Set(5));
  Expect(!steps.CanRedo());
}

void TestOneTurnsRegistrationsMakeOneStepRunNewestFirst() {
  FailingMemory memory;
  UndoSteps steps(memory);
  Doc doc(&steps);
  Expect(doc.Set(1));
  Expect(doc.Set(2));
  steps.EndTurn();
  Expect(steps.Undo().has_value());
  Expect(doc.value == 0 && !steps.CanUndo());
  Expect(doc.log.size() == 2 && doc.log[0] == "restore 1" &&
         doc.log[1] == "restore 0");
  // The redo is one step too, and redoes both.
  Expect(steps.Redo().has_value() && doc.value == 2 && !steps.CanRedo());
}

void TestATurnThatRegistersNothingAddsNoStep() {
  FailingMemory memory;
  UndoSteps steps(memory);
  steps.EndTurn();
  Expect(!steps.CanUndo());
}

void TestGroupsNestAndEachEndGroupWithoutOneIsOutOfRange() {
  FailingMemory memory;
  UndoSteps steps(memory);
  Doc doc(&steps);
  Expect(steps.EndGroup().error() == Error::kOutOfRange);
  Expect(steps.Resume().error() == Error::kOutOfRange);
  Expect(steps.BeginGroup().has_value() && steps.BeginGroup().has_value());
  Expect(doc.Set(1));
  Expect(steps.EndGroup().has_value());
  Expect(steps.Undo().error() == Error::kOutOfRange);
  Expect(steps.Redo().error() == Error::kOutOfRange);
  Expect(steps.SetClean().error() == Error::kOutOfRange);
  Expect(steps.EndGroup().has_value());
  Expect(steps.CanUndo());
  // A group still open at the turn's end closes then.
  Expect(steps.BeginGroup().has_value());
  Expect(doc.Set(2));
  steps.EndTurn();
  Expect(steps.Undo().has_value() && doc.value == 1);
}

void TestAGroupMakesOneStepOfWhatItHolds() {
  FailingMemory memory;
  UndoSteps steps(memory);
  Doc doc(&steps);
  Expect(steps.BeginGroup().has_value());
  Expect(doc.Set(1));
  Expect(doc.Set(2));
  Expect(steps.EndGroup().has_value());
  Expect(steps.Undo().has_value() && doc.value == 0 && !steps.CanUndo());
}

// A reversal may not begin or end a group while Undo runs.
struct GroupsWhileRunning {
  UndoSteps *steps;
  Error *begin;
  Error *end;
  UndoOutcome operator()() const {
    *begin = steps->BeginGroup().error_or(Error::kNoMemory);
    *end = steps->EndGroup().error_or(Error::kNoMemory);
    return UndoOutcome::kChanged;
  }
};

void TestGroupsAreOutOfRangeWhileAReversalRuns() {
  FailingMemory memory;
  UndoSteps steps(memory);
  Error begin = Error::kNoMemory;
  Error end = Error::kNoMemory;
  Expect(steps
             .Register("g",
                       GroupsWhileRunning{
                           .steps = &steps, .begin = &begin, .end = &end})
             .has_value());
  steps.EndTurn();
  Expect(steps.Undo().has_value());
  Expect(begin == Error::kOutOfRange && end == Error::kOutOfRange);
}

void TestNothingRegisteredWhilePausedIsKept() {
  FailingMemory memory;
  UndoSteps steps(memory);
  Doc doc(&steps);
  steps.Pause();
  steps.Pause();
  Expect(doc.Set(1));
  Expect(steps.Resume().has_value());
  Expect(doc.Set(2));
  steps.EndTurn();
  Expect(!steps.CanUndo());
  Expect(steps.Resume().has_value());
  Expect(doc.Set(3));
  steps.EndTurn();
  Expect(steps.CanUndo());
}

void TestALimitDropsTheOldestAndIsInRange() {
  FailingMemory memory;
  UndoSteps steps(memory);
  Doc doc(&steps);
  Expect(steps.SetLimit(1001).error() == Error::kOutOfRange);
  Expect(steps.SetLimit(2).has_value());
  for (int i = 1; i <= 4; ++i) {
    Expect(doc.Set(i));
    steps.EndTurn();
  }
  Expect(steps.Undo().has_value() && steps.Undo().has_value());
  Expect(doc.value == 2 && !steps.CanUndo());
}

void TestLoweringTheLimitDropsTheOldestAtOnce() {
  FailingMemory memory;
  UndoSteps steps(memory);
  Doc doc(&steps);
  for (int i = 1; i <= 3; ++i) {
    Expect(doc.Set(i));
    steps.EndTurn();
  }
  Expect(steps.SetLimit(1).has_value());
  Expect(steps.Undo().has_value() && !steps.CanUndo() && doc.value == 2);
}

void TestAStepWithTheTopStepsMergeIdMerges() {
  FailingMemory memory;
  UndoSteps steps(memory);
  Doc doc(&steps);
  Expect(doc.Set(1, StepOptions{.merge_id = 7}));
  steps.EndTurn();
  Expect(doc.Set(2, StepOptions{.merge_id = 7}));
  steps.EndTurn();
  // Merged into the first, which keeps its earliest reversal: one undo.
  Expect(steps.Undo().has_value() && doc.value == 0 && !steps.CanUndo());
}

void TestAStepUndoneAndRedoneTakesNoMerge() {
  FailingMemory memory;
  UndoSteps steps(memory);
  Doc doc(&steps);
  Expect(doc.Set(1, StepOptions{.merge_id = 7}));
  steps.EndTurn();
  Expect(steps.Undo().has_value() && steps.Redo().has_value());
  Expect(doc.Set(2, StepOptions{.merge_id = 7}));
  steps.EndTurn();
  Expect(steps.Undo().has_value() && doc.value == 1);
}

void TestASaveSeparatesTwoMergedRuns() {
  FailingMemory memory;
  UndoSteps steps(memory);
  Doc doc(&steps);
  Expect(doc.Set(4, StepOptions{.merge_id = 9}));
  steps.EndTurn();
  Expect(steps.SetClean().has_value());
  Expect(doc.Set(5, StepOptions{.merge_id = 9}));
  steps.EndTurn();
  Expect(steps.Undo().has_value() && doc.value == 4 && steps.IsClean());
}

void TestDifferentMergeIdsDoNotMerge() {
  FailingMemory memory;
  UndoSteps steps(memory);
  Doc doc(&steps);
  Expect(doc.Set(1, StepOptions{.merge_id = 1}));
  steps.EndTurn();
  Expect(doc.Set(2, StepOptions{.merge_id = 2}));
  steps.EndTurn();
  Expect(steps.Undo().has_value() && doc.value == 1);
}

void TestANameOver59BytesIsOutOfRangeAndKeepsNothing() {
  FailingMemory memory;
  UndoSteps steps(memory);
  const std::string name(60, 'x');
  Expect(steps.Register(name, [] { return UndoOutcome::kChanged; }).error() ==
         Error::kOutOfRange);
  steps.EndTurn();
  Expect(!steps.CanUndo());
  Expect(
      steps.Register(std::string(59, 'x'), [] { return UndoOutcome::kChanged; })
          .has_value());
  steps.EndTurn();
  Expect(steps.UndoName().size() == 59);
}

void TestDropIfDropsTheStepsWhoseKeyMatchesAndNeverOffersNone() {
  FailingMemory memory;
  UndoSteps steps(memory);
  Doc doc(&steps);
  Expect(doc.Set(1));
  steps.EndTurn();
  Expect(doc.Set(2, StepOptions{.key = StepKey{.owner = 5, .detail = 1}}));
  steps.EndTurn();
  Expect(doc.Set(3, StepOptions{.key = StepKey{.owner = 6, .detail = 1}}));
  steps.EndTurn();
  int offered = 0;
  steps.DropIf([&offered](const StepKey &key) {
    ++offered;
    return key.owner == 5;
  });
  // Only the two keyed steps were offered; the step of owner 5 went.
  Expect(offered == 2);
  Expect(steps.Undo().has_value() && doc.value == 2);
  Expect(steps.Undo().has_value() && doc.value == 0 && !steps.CanUndo());
}

void TestDropIfDropsRedoStepsToo() {
  FailingMemory memory;
  UndoSteps steps(memory);
  Doc doc(&steps);
  Expect(doc.Set(1, StepOptions{.key = StepKey{.owner = 5, .detail = 1}}));
  steps.EndTurn();
  Expect(steps.Undo().has_value() && steps.CanRedo());
  steps.DropIf([](const StepKey &key) { return key.owner == 5; });
  Expect(!steps.CanRedo());
}

// A Typing step: a step of its own, whatever surrounds it (R44).
void TestATypingStepClosesThePendingStepBeforeAndAfterIt() {
  FailingMemory memory;
  UndoSteps steps(memory);
  Doc doc(&steps);
  Expect(doc.Set(1));
  Expect(doc.Set(2, StepOptions{.key = StepKey{.owner = 1, .detail = 1},
                                .standalone = true}));
  Expect(doc.Set(3));
  steps.EndTurn();
  Expect(steps.Undo().has_value() && doc.value == 2);
  Expect(steps.Undo().has_value() && doc.value == 1);
  Expect(steps.Undo().has_value() && doc.value == 0 && !steps.CanUndo());
}

void TestATypingStepWaitsAboveAnOpenGroup() {
  FailingMemory memory;
  UndoSteps steps(memory);
  Doc doc(&steps);
  Expect(steps.BeginGroup().has_value());
  Expect(doc.Set(1));
  Expect(doc.Set(2, StepOptions{.key = StepKey{.owner = 1, .detail = 1},
                                .standalone = true}));
  Expect(doc.Set(3));
  Expect(!steps.CanUndo());
  Expect(steps.EndGroup().has_value());
  // The Typing step is above the group's step: it undoes first.
  Expect(steps.Undo().has_value() && doc.value == 1);
  Expect(steps.Undo().has_value() && doc.value == 0 && !steps.CanUndo());
}

void TestATypingStepWaitingAtTheTurnsEndJoinsThen() {
  FailingMemory memory;
  UndoSteps steps(memory);
  Doc doc(&steps);
  Expect(steps.BeginGroup().has_value());
  Expect(doc.Set(1, StepOptions{.standalone = true}));
  Expect(!steps.IsClean());
  steps.EndTurn();
  Expect(steps.CanUndo());
  Expect(steps.Undo().has_value() && doc.value == 0);
}

void TestPausingDoesNotApplyToATypingStep() {
  FailingMemory memory;
  UndoSteps steps(memory);
  Doc doc(&steps);
  steps.Pause();
  Expect(doc.Set(1));
  Expect(doc.Set(2, StepOptions{.standalone = true}));
  Expect(steps.CanUndo());
  Expect(steps.Resume().has_value());
  steps.EndTurn();
  Expect(steps.Undo().has_value() && doc.value == 1 && !steps.CanUndo());
}

void TestATypingStepDropsTheRedoSteps() {
  FailingMemory memory;
  UndoSteps steps(memory);
  Doc doc(&steps);
  Expect(doc.Set(1));
  steps.EndTurn();
  Expect(steps.Undo().has_value() && steps.CanRedo());
  Expect(doc.Set(2, StepOptions{.standalone = true}));
  Expect(!steps.CanRedo());
}

void TestATypingStepNeverMerges() {
  FailingMemory memory;
  UndoSteps steps(memory);
  Doc doc(&steps);
  Expect(doc.Set(1, StepOptions{.merge_id = 3, .standalone = true}));
  Expect(doc.Set(2, StepOptions{.merge_id = 3, .standalone = true}));
  steps.EndTurn();
  Expect(steps.Undo().has_value() && doc.value == 1);
  Expect(steps.Undo().has_value() && doc.value == 0);
}

void TestATypingStepThatCannotBeHeldIsNoMemoryAndChangesNothing() {
  FailingMemory memory;
  UndoSteps steps(memory);
  Doc doc(&steps);
  Expect(doc.Set(1));
  memory.FailFrom(0);
  Expect(!doc.Set(2, StepOptions{.standalone = true}));
  Expect(doc.value == 1);
  memory.FailFrom(-1);
  Expect(steps.Undo().has_value() && doc.value == 0);
}

// jscpd:ignore-end
}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)

int main() {
  TestUndoRunsTheReversalAndRedoRunsWhatItRegistered();
  TestARegistrationOutsideUndoDropsTheRedoSteps();
  TestOneTurnsRegistrationsMakeOneStepRunNewestFirst();
  TestATurnThatRegistersNothingAddsNoStep();
  TestGroupsNestAndEachEndGroupWithoutOneIsOutOfRange();
  TestAGroupMakesOneStepOfWhatItHolds();
  TestGroupsAreOutOfRangeWhileAReversalRuns();
  TestNothingRegisteredWhilePausedIsKept();
  TestALimitDropsTheOldestAndIsInRange();
  TestLoweringTheLimitDropsTheOldestAtOnce();
  TestAStepWithTheTopStepsMergeIdMerges();
  TestAStepUndoneAndRedoneTakesNoMerge();
  TestASaveSeparatesTwoMergedRuns();
  TestDifferentMergeIdsDoNotMerge();
  TestANameOver59BytesIsOutOfRangeAndKeepsNothing();
  TestDropIfDropsTheStepsWhoseKeyMatchesAndNeverOffersNone();
  TestDropIfDropsRedoStepsToo();
  TestATypingStepClosesThePendingStepBeforeAndAfterIt();
  TestATypingStepWaitsAboveAnOpenGroup();
  TestATypingStepWaitingAtTheTurnsEndJoinsThen();
  TestPausingDoesNotApplyToATypingStep();
  TestATypingStepDropsTheRedoSteps();
  TestATypingStepNeverMerges();
  TestATypingStepThatCannotBeHeldIsNoMemoryAndChangesNothing();
  ExpectTheNamesAStepMayHave();
  ExpectTheLimitIsAtMostAThousandAndKeepsThatMany();
  ExpectRemoveAllNeedsNoOpenGroup();
  ExpectTheMarkSurvivesTheLimitDroppingAnotherStep();
  ExpectTwoStepsAreNotTheEmptyPlace();
  ExpectDroppingTheStepAtThePlaceKeepsAMarkAboveIt();
  ExpectAStepOfNoOwnerIsNeverOffered();
  ExpectATypingStepJoinsAtOnceUnlessAGroupIsOpen();
  ExpectDroppingAStepBetweenThePlaceAndTheMarkLosesIt();
  ExpectDroppingARedoStepBetweenThePlaceAndTheMarkLosesIt();
  ExpectDroppingAStepBelowTheMarkKeepsIt();
  ExpectDroppingAStepAboveTheMarkInTheRedoListKeepsIt();
  ExpectTakeChangedReportsOncePerChange();
  return check_status();
}
