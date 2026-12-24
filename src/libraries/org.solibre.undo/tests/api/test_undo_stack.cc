// Covers: app-framework R2, R3, R4, R6
//
// The undo stack with no application: a step joined at the turn's end, the
// names it takes, `OnChanged` once a turn, Undo and Redo running a step's
// reversals and its redo, and what each broken rule and each failed
// allocation gives and changes. (Moved from the toolkit, where these cases
// were toolkit-parts R43 to R50.)
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include <solibre/undo/error.h>
#include <solibre/undo/undo_stack.h>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../../tests/support/cxx/failing_memory.h"
#include "../support/turns.h"

// The numbers are values the cases set and the stack's bounds.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,cppcoreguidelines-non-private-member-variables-in-classes,misc-non-private-member-variables-in-classes)
namespace {

using solibre::testing::Expect;
using solibre::testing::FailingMemory;
using solibre::undo::Error;
using solibre::undo::UndoResult;
using solibre::undo::UndoStack;
using solibre::undo::testing::InTurns;

template <typename T>
bool Is(const std::expected<T, Error> &result, Error error) {
  return !result.has_value() && result.error() == error;
}

// A number the app changes, and the steps that restore it.
struct Doc {
  UndoStack *stack = nullptr;
  int value = 0;

  // Changes the value, registering how to restore the old one. The reversal
  // registers the change back, as the app's own would.
  bool Set(int next, const std::string &name = "Set") {
    if (!stack->Register(name, Restorer(name, value)).has_value()) {
      return false;
    }
    value = next;
    return true;
  }

  std::function<UndoResult()> Restorer(const std::string &name, int old) {
    return [this, name, old]() {
      const int now = value;
      [[maybe_unused]] const auto again =
          stack->Register(name, Restorer(name, now));
      value = old;
      return UndoResult::kChanged;
    };
  }
};

void TestARegisteredStepJoinsTheStackAtTheTurnsEnd() {
  UndoStack stack;
  Doc doc{&stack, 0};
  bool before = true;
  bool after = false;
  std::string name;
  InTurns(stack, {[&] {
                    Expect(doc.Set(5, "Count"));
                    before = stack.CanUndo();
                  },
                  [&] {
                    after = stack.CanUndo();
                    name = stack.UndoName();
                  }});
  Expect(!before && after && name == "Count");
}

void TestUndoRunsTheReversalAndItsRegistrationIsTheRedo() {
  UndoStack stack;
  Doc doc{&stack, 1};
  bool undone = false;
  bool redone = false;
  InTurns(stack, {[&] { Expect(doc.Set(2, "Count")); },
                  [&] {
                    Expect(stack.Undo().has_value());
                    undone = doc.value == 1 && !stack.CanUndo();
                  },
                  [&] {
                    Expect(stack.CanRedo() && stack.RedoName() == "Count");
                    Expect(stack.Redo().has_value());
                    redone = doc.value == 2;
                  },
                  [&] { Expect(stack.CanUndo() && !stack.CanRedo()); }});
  Expect(undone && redone);
}

void TestARegistrationOutsideUndoDropsTheRedoSteps() {
  UndoStack stack;
  Doc doc{&stack, 0};
  InTurns(stack, {[&] { Expect(doc.Set(1)); },
                  [&] { Expect(stack.Undo().has_value()); },
                  [&] {
                    Expect(stack.CanRedo());
                    Expect(doc.Set(9));
                  },
                  [&] { Expect(!stack.CanRedo() && stack.CanUndo()); }});
}

void TestEachTurnsRegistrationsAreOneStepNamedAsTheFirstNamed() {
  UndoStack stack;
  Doc doc{&stack, 0};
  InTurns(stack, {[&] {
                    Expect(doc.Set(1, "First"));
                    Expect(doc.Set(2, "Second"));
                  },
                  [&] {
                    Expect(stack.UndoName() == "First");
                    Expect(stack.Undo().has_value());
                    // One step undid both.
                    Expect(doc.value == 0 && !stack.CanUndo());
                  }});
}

void TestANameOfOneToFiftyNineBytesOfDisplayTextIsTaken() {
  UndoStack stack;
  const auto reversal = [] { return UndoResult::kChanged; };
  Expect(stack.Register(std::string(59, 'a'), reversal).has_value());
  Expect(
      Is(stack.Register(std::string(60, 'a'), reversal), Error::kOutOfRange));
  Expect(Is(stack.Register(std::string(), reversal), Error::kOutOfRange));
  Expect(Is(stack.Register("bad\xff", reversal), Error::kOutOfRange));
  Expect(Is(stack.Register("tab\there", reversal), Error::kOutOfRange));
  Expect(stack.Register("é", reversal).has_value());
}

void TestAStepWithNoNameShowsNone() {
  UndoStack stack;
  InTurns(
      stack,
      {[&] {
         Expect(
             stack.Register([] { return UndoResult::kChanged; }).has_value());
       },
       [&] { Expect(stack.CanUndo() && stack.UndoName().empty()); }});
}

void TestOnChangedRunsOnceATurnAndNotWhenNothingChanged() {
  UndoStack stack;
  Doc doc{&stack, 0};
  int calls = 0;
  stack.OnChanged([&calls] { ++calls; });
  std::vector<int> seen;
  InTurns(stack,
          {[&] {
             Expect(doc.Set(1));
             Expect(doc.Set(2));
             seen.push_back(calls);
           },
           [&] { seen.push_back(calls); }, [&] { seen.push_back(calls); },
           [&] {
             Expect(stack.SetClean().has_value());
             seen.push_back(calls);
           },
           [&] { seen.push_back(calls); }});
  // None in the turn that registered, one at its end, none for a quiet turn,
  // one more for a clean mark.
  Expect((seen == std::vector<int>{0, 1, 1, 1, 2}));
}

void TestARegistrationTheStackCannotHoldGivesNoMemoryAndChangesNothing() {
  for (std::int64_t fail_at = 0; fail_at < 2; ++fail_at) {
    FailingMemory memory;
    UndoStack stack(memory);
    memory.FailFrom(fail_at);
    bool failed = false;
    InTurns(stack,
            {[&] {
               failed = Is(
                   stack.Register("Step", [] { return UndoResult::kChanged; }),
                   Error::kNoMemory);
             },
             [&] { Expect(!stack.CanUndo()); }});
    Expect(failed);
  }
}

void TestAnUndoThatCannotHoldItsRoomGivesNoMemoryAndRunsNothing() {
  FailingMemory memory;
  UndoStack stack(memory);
  Doc doc{&stack, 0};
  bool refused = false;
  InTurns(stack, {[&] { Expect(doc.Set(4)); },
                  [&] {
                    memory.FailFrom(0);
                    refused = Is(stack.Undo(), Error::kNoMemory);
                    memory.FailFrom(-1);
                  },
                  [&] {
                    // The step stayed, and runs once memory is back.
                    Expect(doc.value == 4 && stack.CanUndo());
                    Expect(stack.Undo().has_value() && doc.value == 0);
                  }});
  Expect(refused);
}

void TestTheStacksRulesGiveOutOfRangeAndChangeNothing() {
  UndoStack stack;
  Expect(Is(stack.EndGroup(), Error::kOutOfRange));
  Expect(Is(stack.Resume(), Error::kOutOfRange));
  Expect(Is(stack.SetLimit(1001), Error::kOutOfRange));
  Expect(stack.SetLimit(1000).has_value() && stack.SetLimit(0).has_value());
  Expect(stack.BeginGroup().has_value());
  Expect(Is(stack.Undo(), Error::kOutOfRange));
  Expect(Is(stack.Redo(), Error::kOutOfRange));
  Expect(Is(stack.SetClean(), Error::kOutOfRange));
  Expect(stack.EndGroup().has_value());
  stack.Pause();
  Expect(stack.Register("Paused", [] { return UndoResult::kChanged; })
             .has_value());
  Expect(stack.Resume().has_value());
}

void TestAStackIsCleanAtItsMarkAndNotAfterAChange() {
  UndoStack stack;
  Doc doc{&stack, 4};
  InTurns(stack, {[&] { Expect(doc.Set(5)); },
                  [&] {
                    Expect(stack.SetClean().has_value());
                    Expect(stack.IsClean());
                    Expect(doc.Set(2));
                  },
                  [&] {
                    Expect(!stack.IsClean());
                    Expect(stack.Undo().has_value());
                  },
                  [&] { Expect(stack.IsClean()); }});
}

void TestAStackIsDestroyedWithItsStepsUnrun() {
  int ran = 0;
  const auto reversal = [&ran] {
    ++ran;
    return UndoResult::kChanged;
  };
  auto stack = std::make_unique<UndoStack>();
  Expect(stack->Register("Step", reversal).has_value());
  // Destroyed in the turn that registered, with the step pending.
  stack.reset();
  auto kept = std::make_unique<UndoStack>();
  Expect(kept->Register("Step", reversal).has_value());
  kept->EndTurn();
  // Destroyed in a later turn, with the step joined.
  kept.reset();
  Expect(ran == 0);
}

// Covers: toolkit-parts R43, R44, R47, R53: removing every step destroys the
// undo and redo steps unrun, loses the clean mark, and is refused while a group
// is open.
void TestRemovingAllStepsDropsThemUnrunAndLosesTheCleanMark() {
  UndoStack stack;
  Doc doc{&stack, 0};
  int ran = 0;
  InTurns(stack, {[&] {
                    Expect(doc.Set(1));
                    Expect(stack
                               .Register("Held",
                                         [&ran] {
                                           ++ran;
                                           return UndoResult::kChanged;
                                         })
                               .has_value());
                  },
                  [&] {
                    Expect(stack.Undo().has_value());
                    ran = 0;
                  },
                  [&] {
                    Expect(stack.SetClean().has_value());
                    Expect(stack.BeginGroup().has_value());
                    Expect(Is(stack.RemoveAll(), Error::kOutOfRange));
                    Expect(stack.EndGroup().has_value());
                    Expect(stack.RemoveAll().has_value());
                    Expect(!stack.CanUndo() && !stack.CanRedo());
                    Expect(!stack.IsClean() && ran == 0);
                    Expect(stack.Undo().has_value() && ran == 0);
                  }});
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,cppcoreguidelines-non-private-member-variables-in-classes,misc-non-private-member-variables-in-classes)

int main() {
  TestARegisteredStepJoinsTheStackAtTheTurnsEnd();
  TestUndoRunsTheReversalAndItsRegistrationIsTheRedo();
  TestARegistrationOutsideUndoDropsTheRedoSteps();
  TestEachTurnsRegistrationsAreOneStepNamedAsTheFirstNamed();
  TestANameOfOneToFiftyNineBytesOfDisplayTextIsTaken();
  TestAStepWithNoNameShowsNone();
  TestOnChangedRunsOnceATurnAndNotWhenNothingChanged();
  TestARegistrationTheStackCannotHoldGivesNoMemoryAndChangesNothing();
  TestAnUndoThatCannotHoldItsRoomGivesNoMemoryAndRunsNothing();
  TestTheStacksRulesGiveOutOfRangeAndChangeNothing();
  TestAStackIsCleanAtItsMarkAndNotAfterAChange();
  TestAStackIsDestroyedWithItsStepsUnrun();
  TestRemovingAllStepsDropsThemUnrunAndLosesTheCleanMark();
  return check_status();
}
