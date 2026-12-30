// What the undo steps' tests share: an app with a value, and a change that
// registers its reversal before it changes the value (R49).
#ifndef TESTS_ORG_SOLIBRE_UNDO_CORE_UNDO_FIXTURES_H_
#define TESTS_ORG_SOLIBRE_UNDO_CORE_UNDO_FIXTURES_H_

#include <string>
#include <vector>

#include <solibre/undo/error.h>

#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../../tests/support/cxx/failing_memory.h"
#include "core/undo_steps.h"

namespace solibre::undo::detail::testing {

// The cases below are run by more than one test program, each of which
// mutates the stack's whole source, so each program kills what it can.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
// jscpd:ignore-start (each case sets up the same rig and checks the same
// calls, as the cases of one table would)
using ::solibre::testing::Expect;
using ::solibre::testing::FailingMemory;

/// An app: a value, and a change that registers its reversal first.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)
struct Doc {
  explicit Doc(UndoSteps *stack) : steps(stack) {}
  UndoSteps *steps;
  int value = 0;
  std::vector<std::string> log;

  /// Sets the value back, and registers the redo of the same size.
  struct Restore {
    Doc *doc;
    int to;
    UndoOutcome operator()() const {
      const int now = doc->value;
      doc->value = to;
      doc->log.push_back("restore " + std::to_string(to));
      const auto redo =
          doc->steps->Register("Set", Restore{.doc = doc, .to = now});
      static_cast<void>(redo);
      return UndoOutcome::kChanged;
    }
  };

  bool Set(int to, StepOptions options = {}) {
    if (!steps->Register("Set", Restore{.doc = this, .to = value}, options)) {
      return false;
    }
    value = to;
    return true;
  }
};
// NOLINTEND(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)

/// A key of owner 5, which a case drops by.
inline constexpr StepOptions kKeyed{.key = StepKey{.owner = 5, .detail = 1}};

/// A step's name is 1 to 59 bytes of display text.
inline void ExpectTheNamesAStepMayHave() {
  Expect(IsUndoName("a"));
  Expect(IsUndoName(std::string(59, 'x')));
  Expect(!IsUndoName(""));
  Expect(!IsUndoName(std::string(60, 'x')));
  FailingMemory memory;
  UndoSteps steps(memory);
  Expect(
      steps.Register(std::string(59, 'x'), [] { return UndoOutcome::kChanged; })
          .has_value());
  Expect(
      steps.Register(std::string(60, 'x'), [] { return UndoOutcome::kChanged; })
          .error() == Error::kOutOfRange);
}

/// The limit is at most 1,000, and keeps as many steps as it says.
inline void ExpectTheLimitIsAtMostAThousandAndKeepsThatMany() {
  FailingMemory memory;
  UndoSteps steps(memory);
  Doc doc(&steps);
  Expect(steps.SetLimit(1000).has_value());
  Expect(steps.SetLimit(1001).error() == Error::kOutOfRange);
  Expect(steps.SetLimit(2).has_value());
  for (int i = 1; i <= 2; ++i) {
    Expect(doc.Set(i));
    steps.EndTurn();
  }
  Expect(steps.Undo().has_value() && steps.Undo().has_value());
  Expect(doc.value == 0 && !steps.CanUndo());
}

/// `RemoveAll` is out of range with a group open, and not otherwise.
inline void ExpectRemoveAllNeedsNoOpenGroup() {
  FailingMemory memory;
  UndoSteps steps(memory);
  Doc doc(&steps);
  Expect(doc.Set(1));
  steps.EndTurn();
  Expect(steps.BeginGroup().has_value());
  Expect(steps.RemoveAll().error() == Error::kOutOfRange);
  Expect(steps.EndGroup().has_value() && steps.CanUndo());
  Expect(steps.RemoveAll().has_value() && !steps.CanUndo());
}

/// The mark stays when the limit drops another step than the one at it.
inline void ExpectTheMarkSurvivesTheLimitDroppingAnotherStep() {
  FailingMemory memory;
  UndoSteps steps(memory);
  Doc doc(&steps);
  Expect(doc.Set(1));
  steps.EndTurn();
  Expect(doc.Set(2));
  steps.EndTurn();
  Expect(steps.SetClean().has_value());
  Expect(steps.SetLimit(1).has_value());
  Expect(steps.IsClean());
}

/// The empty stack's place is not the place of two steps put on it.
inline void ExpectTwoStepsAreNotTheEmptyPlace() {
  FailingMemory memory;
  UndoSteps steps(memory);
  Doc doc(&steps);
  Expect(steps.SetClean().has_value());
  Expect(doc.Set(1));
  steps.EndTurn();
  Expect(doc.Set(2));
  steps.EndTurn();
  Expect(!steps.IsClean());
}

/// Dropping the step the stack is at keeps a mark above it: the redo still
/// leads back to the marked state.
inline void ExpectDroppingTheStepAtThePlaceKeepsAMarkAboveIt() {
  FailingMemory memory;
  UndoSteps steps(memory);
  Doc doc(&steps);
  Expect(doc.Set(1, kKeyed));
  steps.EndTurn();
  Expect(doc.Set(2));
  steps.EndTurn();
  Expect(steps.SetClean().has_value());
  Expect(steps.Undo().has_value());
  steps.DropIf([](const StepKey &key) { return key.owner == 5; });
  Expect(steps.Redo().has_value() && steps.IsClean());
}

/// A step of no owner is never offered to `DropIf`, and stays.
inline void ExpectAStepOfNoOwnerIsNeverOffered() {
  FailingMemory memory;
  UndoSteps steps(memory);
  Doc doc(&steps);
  Expect(doc.Set(1));
  steps.EndTurn();
  Expect(doc.Set(2, kKeyed));
  steps.EndTurn();
  int offered = 0;
  steps.DropIf([&offered](const StepKey &key) {
    ++offered;
    return key.owner == 5;
  });
  Expect(offered == 1);
  Expect(steps.Undo().has_value() && doc.value == 0 && !steps.CanUndo());
}

/// A Typing step is a step at once with no group open, and waits for an open
/// group to close.
inline void ExpectATypingStepJoinsAtOnceUnlessAGroupIsOpen() {
  const StepOptions typing{.key = StepKey{.owner = 1, .detail = 1},
                           .standalone = true};
  FailingMemory memory;
  UndoSteps alone(memory);
  Doc outside(&alone);
  Expect(outside.Set(1, typing));
  Expect(alone.CanUndo());
  UndoSteps grouped(memory);
  Doc inside(&grouped);
  Expect(grouped.BeginGroup().has_value());
  Expect(inside.Set(1, typing));
  Expect(!grouped.CanUndo());
  Expect(grouped.EndGroup().has_value() && grouped.CanUndo());
}

inline void ExpectDroppingAStepBetweenThePlaceAndTheMarkLosesIt() {
  for (const bool undone : {false, true}) {
    FailingMemory memory;
    UndoSteps steps(memory);
    Doc doc(&steps);
    Expect(doc.Set(1));
    steps.EndTurn();
    Expect(steps.SetClean().has_value());
    Expect(doc.Set(2, kKeyed));
    steps.EndTurn();
    if (undone) {
      // The mark is below the place; the keyed step is above the mark.
      Expect(steps.Undo().has_value() && steps.IsClean());
      Expect(steps.Redo().has_value());
    }
    steps.DropIf([](const StepKey &key) { return key.owner == 5; });
    Expect(!steps.IsClean());
    Expect(steps.SetClean().has_value() && steps.IsClean());
  }
}

inline void ExpectDroppingARedoStepBetweenThePlaceAndTheMarkLosesIt() {
  FailingMemory memory;
  UndoSteps steps(memory);
  Doc doc(&steps);
  Expect(doc.Set(1, kKeyed));
  steps.EndTurn();
  Expect(doc.Set(2));
  steps.EndTurn();
  Expect(steps.SetClean().has_value());
  Expect(steps.Undo().has_value() && steps.Undo().has_value());
  // The mark is two redos ahead, and the step between is dropped.
  steps.DropIf([](const StepKey &key) { return key.owner == 5; });
  Expect(steps.Redo().has_value() && !steps.IsClean());
}

inline void ExpectDroppingAStepBelowTheMarkKeepsIt() {
  FailingMemory memory;
  UndoSteps steps(memory);
  Doc doc(&steps);
  Expect(doc.Set(1, kKeyed));
  steps.EndTurn();
  Expect(doc.Set(2));
  steps.EndTurn();
  Expect(steps.SetClean().has_value());
  steps.DropIf([](const StepKey &key) { return key.owner == 5; });
  Expect(steps.IsClean());
}

inline void ExpectDroppingAStepAboveTheMarkInTheRedoListKeepsIt() {
  FailingMemory memory;
  UndoSteps steps(memory);
  Doc doc(&steps);
  Expect(doc.Set(1));
  steps.EndTurn();
  Expect(steps.SetClean().has_value());
  Expect(doc.Set(2, kKeyed));
  steps.EndTurn();
  Expect(steps.Undo().has_value() && steps.IsClean());
  steps.DropIf([](const StepKey &key) { return key.owner == 5; });
  Expect(steps.IsClean());
}

inline void ExpectTakeChangedReportsOncePerChange() {
  FailingMemory memory;
  UndoSteps steps(memory);
  Doc doc(&steps);
  Expect(steps.TakeChanged());
  Expect(!steps.TakeChanged());
  Expect(doc.Set(1));
  steps.EndTurn();
  Expect(steps.TakeChanged() && !steps.TakeChanged());
  Expect(steps.SetClean().has_value());
  Expect(steps.TakeChanged() && !steps.TakeChanged());
  Expect(steps.Undo().has_value());
  Expect(steps.TakeChanged() && !steps.TakeChanged());
}
// jscpd:ignore-end
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

}  // namespace solibre::undo::detail::testing

#endif  // TESTS_ORG_SOLIBRE_TOOLKIT_CORE_UNDO_FIXTURES_H_
