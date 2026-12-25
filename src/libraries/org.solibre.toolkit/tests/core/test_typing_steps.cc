// Covers: toolkit-parts R47, R48, R51, R52, Q4, app-framework R5
//
// The Typing steps of an undo stack against a fake worker history: a step
// stood in the stack for each worker step, what each report does, a field's
// removal and a window's move, the clean mark, and every allocation failing
// in turn.
#include "core/typing_steps.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include <solibre/undo/stand_ins.h>
#include <solibre/undo/undo_stack.h>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../../tests/support/cxx/failing_memory.h"
#include "protocol/app.h"

// The values are the cases' own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)
// jscpd:ignore-start (each case sets up the same rig and checks the same
// calls, as the cases of one table would)
namespace {

using solibre::display::protocol::app::UndoChange;
using solibre::testing::Expect;
using solibre::testing::FailingMemory;
using solibre::toolkit::detail::FieldKey;
using solibre::toolkit::detail::TextHistory;
using solibre::toolkit::detail::TypingSteps;
using solibre::undo::UndoResult;
using solibre::undo::UndoStack;

/// A worker history that writes down what it was asked.
class FakeWorker final : public TextHistory {
 public:
  void UndoText(const FieldKey &field, std::uint32_t serial,
                bool redo) override {
    asked.push_back(std::string(redo ? "redo " : "undo ") +
                    std::to_string(field.window) + "/" +
                    std::to_string(field.node) + " " + std::to_string(serial));
  }
  void TextBreak(const FieldKey &field, std::uint32_t serial) override {
    asked.push_back("break " + std::to_string(field.window) + "/" +
                    std::to_string(field.node) + " " + std::to_string(serial));
  }
  std::vector<std::string> asked;
};

/// A number the app changes, and the step that restores it.
struct Doc {
  UndoStack *stack = nullptr;
  int value = 0;

  bool Set(int next) {
    if (!stack->Register("Set", Restorer(value)).has_value()) {
      return false;
    }
    value = next;
    return true;
  }

  std::function<UndoResult()> Restorer(int old) {
    return [this, old]() {
      const int now = value;
      [[maybe_unused]] const auto again = stack->Register("Set", Restorer(now));
      value = old;
      return UndoResult::kChanged;
    };
  }
};

constexpr FieldKey kField{1, 3};
constexpr FieldKey kOther{2, 3};

void TestAnAddedStepIsATypingStepWhoseUndoAsksTheWorker() {
  FailingMemory memory;
  FakeWorker worker;
  UndoStack stack(memory);
  TypingSteps typing(stack, worker);
  typing.OnReport(kField, UndoChange::kAdded, 7);
  Expect(stack.CanUndo() && stack.UndoName() == "Typing");
  Expect(stack.Undo().has_value());
  Expect(worker.asked == std::vector<std::string>{"undo 1/3 7"});
  // What it registered is the redo, which asks to redo the same serial.
  Expect(stack.CanRedo() && stack.RedoName() == "Typing");
  Expect(stack.Redo().has_value());
  Expect(worker.asked.back() == "redo 1/3 7" && stack.CanUndo());
}

void TestEachAddedStepStandsAloneAndKeepsTheOrderWithAnAppStep() {
  FailingMemory memory;
  FakeWorker worker;
  UndoStack stack(memory);
  TypingSteps typing(stack, worker);
  Doc doc{&stack};
  typing.OnReport(kField, UndoChange::kAdded, 1);
  Expect(doc.Set(1));
  typing.OnReport(kField, UndoChange::kAdded, 2);
  Expect(doc.Set(2));
  stack.EndTurn();
  // The app step above the second Typing step, which is above the first
  // Set... in the order they came.
  Expect(stack.Undo().has_value() && doc.value == 1);
  Expect(stack.Undo().has_value() && worker.asked.back() == "undo 1/3 2");
  Expect(stack.Undo().has_value() && doc.value == 0);
  Expect(stack.Undo().has_value() && worker.asked.back() == "undo 1/3 1");
  Expect(!stack.CanUndo());
}

void TestFieldsOfOneNodeIdInTwoWindowsAreTwoFields() {
  FailingMemory memory;
  FakeWorker worker;
  UndoStack stack(memory);
  TypingSteps typing(stack, worker);
  typing.OnReport(kField, UndoChange::kAdded, 1);
  typing.OnReport(kOther, UndoChange::kAdded, 1);
  typing.OnReport(kField, UndoChange::kStale, 1);
  Expect(stack.Undo().has_value());
  Expect(worker.asked == std::vector<std::string>{"undo 2/3 1"});
  Expect(!stack.CanUndo());
}

void TestMergedAddsNoStepAndMakesTheStackNotCleanAtItsMark() {
  FailingMemory memory;
  FakeWorker worker;
  UndoStack stack(memory);
  TypingSteps typing(stack, worker);
  typing.OnReport(kField, UndoChange::kAdded, 1);
  Expect(stack.SetClean().has_value() && stack.IsClean());
  typing.OnReport(kField, UndoChange::kMerged, 1);
  Expect(!stack.IsClean());
  Expect(stack.Undo().has_value() && !stack.CanUndo());
}

void TestMergedForAStepUnderAnAppStepStillMakesTheStackNotClean() {
  FailingMemory memory;
  FakeWorker worker;
  UndoStack stack(memory);
  TypingSteps typing(stack, worker);
  Doc doc{&stack};
  typing.OnReport(kField, UndoChange::kAdded, 1);
  Expect(doc.Set(1));
  stack.EndTurn();
  Expect(stack.SetClean().has_value() && stack.IsClean());
  typing.OnReport(kField, UndoChange::kMerged, 1);
  Expect(!stack.IsClean());
}

void TestMergedForAFieldTheStackNeverHeldChangesNothing() {
  FailingMemory memory;
  FakeWorker worker;
  UndoStack stack(memory);
  TypingSteps typing(stack, worker);
  typing.OnReport(kField, UndoChange::kMerged, 1);
  Expect(!stack.CanUndo() && stack.IsClean());
}

void TestUndoneAndRedoneReportsChangeNothing() {
  FailingMemory memory;
  FakeWorker worker;
  UndoStack stack(memory);
  TypingSteps typing(stack, worker);
  typing.OnReport(kField, UndoChange::kAdded, 1);
  Expect(stack.Undo().has_value());
  typing.OnReport(kField, UndoChange::kUndone, 1);
  Expect(stack.CanRedo() && !stack.CanUndo());
  Expect(stack.Redo().has_value());
  typing.OnReport(kField, UndoChange::kRedone, 1);
  Expect(stack.CanUndo() && !stack.CanRedo());
}

void TestAStaleReportDropsThatStepWhereverItLies() {
  FailingMemory memory;
  FakeWorker worker;
  UndoStack stack(memory);
  TypingSteps typing(stack, worker);
  typing.OnReport(kField, UndoChange::kAdded, 1);
  typing.OnReport(kField, UndoChange::kAdded, 2);
  Expect(stack.Undo().has_value());
  Expect(stack.CanRedo());
  typing.OnReport(kField, UndoChange::kStale, 2);
  Expect(!stack.CanRedo() && stack.CanUndo());
  typing.OnReport(kField, UndoChange::kStale, 1);
  Expect(!stack.CanUndo());
}

void TestAStaleStepBetweenThePlaceAndTheMarkLosesTheMark() {
  FailingMemory memory;
  FakeWorker worker;
  UndoStack stack(memory);
  TypingSteps typing(stack, worker);
  typing.OnReport(kField, UndoChange::kAdded, 1);
  Expect(stack.SetClean().has_value());
  typing.OnReport(kField, UndoChange::kAdded, 2);
  typing.OnReport(kField, UndoChange::kStale, 2);
  Expect(!stack.IsClean());
}

void TestClearedDropsEveryStepOfTheFieldAndItsKey() {
  FailingMemory memory;
  FakeWorker worker;
  UndoStack stack(memory);
  TypingSteps typing(stack, worker);
  typing.OnReport(kField, UndoChange::kAdded, 1);
  typing.OnReport(kOther, UndoChange::kAdded, 1);
  typing.OnReport(kField, UndoChange::kAdded, 2);
  typing.OnReport(kField, UndoChange::kCleared, 0);
  Expect(stack.Undo().has_value());
  Expect(worker.asked == std::vector<std::string>{"undo 2/3 1"});
  Expect(!stack.CanUndo());
  worker.asked.clear();
  typing.BreakAll();
  Expect(worker.asked == std::vector<std::string>{"break 2/3 1"});
}

void TestARemovedOrUnfocusedFieldLosesItsStepsWhateverTheWorkerSays() {
  FailingMemory memory;
  FakeWorker worker;
  UndoStack stack(memory);
  TypingSteps typing(stack, worker);
  typing.OnReport(kField, UndoChange::kAdded, 1);
  typing.OnReport(kOther, UndoChange::kAdded, 1);
  typing.Forget(kField);
  Expect(stack.Undo().has_value());
  Expect(worker.asked == std::vector<std::string>{"undo 2/3 1"});
  Expect(!stack.CanUndo());
  worker.asked.clear();
  typing.BreakAll();
  Expect(worker.asked == std::vector<std::string>{"break 2/3 1"});
}

void TestForgettingAWindowDropsItsFieldsAndBreaksTheirRuns() {
  FailingMemory memory;
  FakeWorker worker;
  UndoStack stack(memory);
  TypingSteps typing(stack, worker);
  typing.OnReport({1, 3}, UndoChange::kAdded, 4);
  typing.OnReport({1, 5}, UndoChange::kAdded, 9);
  typing.OnReport({2, 3}, UndoChange::kAdded, 1);
  typing.ForgetWindow(1);
  Expect(worker.asked.size() == 2);
  Expect(worker.asked[0] == "break 1/3 4" && worker.asked[1] == "break 1/5 9");
  Expect(stack.Undo().has_value() && !stack.CanUndo());
  Expect(worker.asked.back() == "undo 2/3 1");
}

void TestBreakAllNamesEachFieldsLastSerial() {
  FailingMemory memory;
  FakeWorker worker;
  UndoStack stack(memory);
  TypingSteps typing(stack, worker);
  typing.OnReport(kField, UndoChange::kAdded, 1);
  typing.OnReport(kField, UndoChange::kMerged, 1);
  typing.OnReport(kField, UndoChange::kAdded, 2);
  typing.OnReport(kOther, UndoChange::kAdded, 5);
  typing.BreakAll();
  Expect(worker.asked ==
         (std::vector<std::string>{"break 1/3 2", "break 2/3 5"}));
}

void TestAnAddedStepTheStackCannotHoldIsUnheldAndTheMarkIsLost() {
  FailingMemory memory;
  FakeWorker worker;
  UndoStack stack(memory);
  TypingSteps typing(stack, worker);
  typing.OnReport(kField, UndoChange::kAdded, 1);
  Expect(stack.SetClean().has_value() && stack.IsClean());
  memory.FailFrom(0);
  typing.OnReport(kField, UndoChange::kAdded, 2);
  Expect(typing.Unheld() == 1);
  memory.FailFrom(-1);
  // The older step is still there, and the stack is not clean at the mark.
  Expect(!stack.IsClean());
  Expect(stack.Undo().has_value() && worker.asked.back() == "undo 1/3 1");
  Expect(stack.Redo().has_value() && !stack.IsClean());
  Expect(stack.SetClean().has_value() && stack.IsClean());
}

void TestAFirstStepOfAFieldTheStackCannotHoldLeavesNoKey() {
  FailingMemory memory(0);
  FakeWorker worker;
  UndoStack stack(memory);
  TypingSteps typing(stack, worker);
  typing.OnReport(kField, UndoChange::kAdded, 1);
  Expect(typing.Unheld() == 1 && !stack.CanUndo());
  typing.BreakAll();
  Expect(worker.asked.empty());
}

// A step whose key allocation or registration fails at each point in turn
// leaves the stack consistent and frees all it took (Q4).
void TestEveryAllocationOfTheRegistrationPathFailingInTurnLeavesNoLeak() {
  bool unheld_somewhere = false;
  for (std::int64_t at = 0; at < 14; ++at) {
    FailingMemory memory(at);
    {
      FakeWorker worker;
      UndoStack stack(memory);
      TypingSteps typing(stack, worker);
      typing.OnReport(kField, UndoChange::kAdded, 1);
      typing.OnReport(kOther, UndoChange::kAdded, 1);
      typing.OnReport(kField, UndoChange::kAdded, 2);
      typing.OnReport(kField, UndoChange::kMerged, 2);
      typing.BreakAll();
      const auto undone = stack.Undo();
      const auto redone = stack.Redo();
      static_cast<void>(undone);
      static_cast<void>(redone);
      typing.OnReport(kField, UndoChange::kStale, 2);
      typing.Forget(kOther);
      unheld_somewhere = unheld_somewhere || typing.Unheld() > 0;
    }
    Expect(memory.live() == 0, "leak at " + std::to_string(at));
  }
  Expect(unheld_somewhere);
}

// Held steps outlive the object their reversals name: the stack destroys
// them unrun, with or without the owner's reset of the stand-ins first, and
// touches no freed memory (the sanitizers check). The Typing steps go first
// either way: their records are in the stack's memory (file-tracking R47),
// which goes with the stack.
void TestTheTypingStepsGoBeforeTheStackWithOrWithoutAReset() {
  for (const bool reset_first : {false, true}) {
    FailingMemory memory;
    FakeWorker worker;
    auto stack = std::make_unique<UndoStack>(memory);
    auto typing = std::make_unique<TypingSteps>(*stack, worker);
    typing->OnReport(kField, UndoChange::kAdded, 1);
    typing->OnReport(kField, UndoChange::kAdded, 2);
    Expect(stack->Undo().has_value());
    Expect(stack->CanUndo() && stack->CanRedo());
    if (reset_first) {
      stack->StandIns().Reset();
    }
    typing.reset();
    stack.reset();
    Expect(memory.live() == 0);
  }
}

// jscpd:ignore-end
}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)

int main() {
  TestAnAddedStepIsATypingStepWhoseUndoAsksTheWorker();
  TestEachAddedStepStandsAloneAndKeepsTheOrderWithAnAppStep();
  TestFieldsOfOneNodeIdInTwoWindowsAreTwoFields();
  TestMergedAddsNoStepAndMakesTheStackNotCleanAtItsMark();
  TestMergedForAStepUnderAnAppStepStillMakesTheStackNotClean();
  TestMergedForAFieldTheStackNeverHeldChangesNothing();
  TestUndoneAndRedoneReportsChangeNothing();
  TestAStaleReportDropsThatStepWhereverItLies();
  TestAStaleStepBetweenThePlaceAndTheMarkLosesTheMark();
  TestClearedDropsEveryStepOfTheFieldAndItsKey();
  TestARemovedOrUnfocusedFieldLosesItsStepsWhateverTheWorkerSays();
  TestForgettingAWindowDropsItsFieldsAndBreaksTheirRuns();
  TestBreakAllNamesEachFieldsLastSerial();
  TestAnAddedStepTheStackCannotHoldIsUnheldAndTheMarkIsLost();
  TestAFirstStepOfAFieldTheStackCannotHoldLeavesNoKey();
  TestEveryAllocationOfTheRegistrationPathFailingInTurnLeavesNoLeak();
  TestTheTypingStepsGoBeforeTheStackWithOrWithoutAReset();
  return check_status();
}
