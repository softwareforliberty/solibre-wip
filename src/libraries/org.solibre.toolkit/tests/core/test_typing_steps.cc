// Covers: toolkit-parts R47, R48, R51, R52, Q4
//
// The Typing steps of an undo stack against a fake worker history: a step
// stood in the stack for each worker step, what each report does, a field's
// removal and a window's move, the clean mark, and every allocation failing
// in turn.
#include "core/typing_steps.h"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../../tests/support/cxx/failing_memory.h"
#include "core/undo_steps.h"
#include "protocol/app.h"
#include "undo_fixtures.h"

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
using solibre::toolkit::detail::UndoRan;
using solibre::toolkit::detail::UndoSteps;
using solibre::toolkit::detail::testing::Doc;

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

constexpr FieldKey kField{1, 3};
constexpr FieldKey kOther{2, 3};

void TestAnAddedStepIsATypingStepWhoseUndoAsksTheWorker() {
  FailingMemory memory;
  FakeWorker worker;
  UndoSteps steps(memory);
  TypingSteps typing(steps, worker);
  typing.OnReport(kField, UndoChange::kAdded, 7);
  Expect(steps.CanUndo() && steps.UndoName() == "Typing");
  Expect(steps.Undo().value() == UndoRan::kChanged);
  Expect(worker.asked == std::vector<std::string>{"undo 1/3 7"});
  // What it registered is the redo, which asks to redo the same serial.
  Expect(steps.CanRedo() && steps.RedoName() == "Typing");
  Expect(steps.Redo().value() == UndoRan::kChanged);
  Expect(worker.asked.back() == "redo 1/3 7" && steps.CanUndo());
}

void TestEachAddedStepStandsAloneAndKeepsTheOrderWithAnAppStep() {
  FailingMemory memory;
  FakeWorker worker;
  UndoSteps steps(memory);
  TypingSteps typing(steps, worker);
  Doc doc(&steps);
  typing.OnReport(kField, UndoChange::kAdded, 1);
  Expect(doc.Set(1));
  typing.OnReport(kField, UndoChange::kAdded, 2);
  Expect(doc.Set(2));
  steps.EndTurn();
  // The app step above the second Typing step, which is above the first
  // Set... in the order they came.
  Expect(steps.Undo().has_value() && doc.value == 1);
  Expect(steps.Undo().has_value() && worker.asked.back() == "undo 1/3 2");
  Expect(steps.Undo().has_value() && doc.value == 0);
  Expect(steps.Undo().has_value() && worker.asked.back() == "undo 1/3 1");
  Expect(!steps.CanUndo());
}

void TestFieldsOfOneNodeIdInTwoWindowsAreTwoFields() {
  FailingMemory memory;
  FakeWorker worker;
  UndoSteps steps(memory);
  TypingSteps typing(steps, worker);
  typing.OnReport(kField, UndoChange::kAdded, 1);
  typing.OnReport(kOther, UndoChange::kAdded, 1);
  typing.OnReport(kField, UndoChange::kStale, 1);
  Expect(steps.Undo().has_value());
  Expect(worker.asked == std::vector<std::string>{"undo 2/3 1"});
  Expect(!steps.CanUndo());
}

void TestMergedAddsNoStepAndMakesTheStackNotCleanAtItsMark() {
  FailingMemory memory;
  FakeWorker worker;
  UndoSteps steps(memory);
  TypingSteps typing(steps, worker);
  typing.OnReport(kField, UndoChange::kAdded, 1);
  Expect(steps.SetClean().has_value() && steps.IsClean());
  typing.OnReport(kField, UndoChange::kMerged, 1);
  Expect(!steps.IsClean());
  Expect(steps.Undo().has_value() && !steps.CanUndo());
}

void TestMergedForAStepUnderAnAppStepStillMakesTheStackNotClean() {
  FailingMemory memory;
  FakeWorker worker;
  UndoSteps steps(memory);
  TypingSteps typing(steps, worker);
  Doc doc(&steps);
  typing.OnReport(kField, UndoChange::kAdded, 1);
  Expect(doc.Set(1));
  steps.EndTurn();
  Expect(steps.SetClean().has_value() && steps.IsClean());
  typing.OnReport(kField, UndoChange::kMerged, 1);
  Expect(!steps.IsClean());
}

void TestMergedForAFieldTheStackNeverHeldChangesNothing() {
  FailingMemory memory;
  FakeWorker worker;
  UndoSteps steps(memory);
  TypingSteps typing(steps, worker);
  typing.OnReport(kField, UndoChange::kMerged, 1);
  Expect(!steps.CanUndo() && steps.IsClean());
}

void TestUndoneAndRedoneReportsChangeNothing() {
  FailingMemory memory;
  FakeWorker worker;
  UndoSteps steps(memory);
  TypingSteps typing(steps, worker);
  typing.OnReport(kField, UndoChange::kAdded, 1);
  Expect(steps.Undo().has_value());
  typing.OnReport(kField, UndoChange::kUndone, 1);
  Expect(steps.CanRedo() && !steps.CanUndo());
  Expect(steps.Redo().has_value());
  typing.OnReport(kField, UndoChange::kRedone, 1);
  Expect(steps.CanUndo() && !steps.CanRedo());
}

void TestAStaleReportDropsThatStepWhereverItLies() {
  FailingMemory memory;
  FakeWorker worker;
  UndoSteps steps(memory);
  TypingSteps typing(steps, worker);
  typing.OnReport(kField, UndoChange::kAdded, 1);
  typing.OnReport(kField, UndoChange::kAdded, 2);
  Expect(steps.Undo().has_value());
  Expect(steps.CanRedo());
  typing.OnReport(kField, UndoChange::kStale, 2);
  Expect(!steps.CanRedo() && steps.CanUndo());
  typing.OnReport(kField, UndoChange::kStale, 1);
  Expect(!steps.CanUndo());
}

void TestAStaleStepBetweenThePlaceAndTheMarkLosesTheMark() {
  FailingMemory memory;
  FakeWorker worker;
  UndoSteps steps(memory);
  TypingSteps typing(steps, worker);
  typing.OnReport(kField, UndoChange::kAdded, 1);
  Expect(steps.SetClean().has_value());
  typing.OnReport(kField, UndoChange::kAdded, 2);
  typing.OnReport(kField, UndoChange::kStale, 2);
  Expect(!steps.IsClean());
}

void TestClearedDropsEveryStepOfTheFieldAndItsKey() {
  FailingMemory memory;
  FakeWorker worker;
  UndoSteps steps(memory);
  TypingSteps typing(steps, worker);
  typing.OnReport(kField, UndoChange::kAdded, 1);
  typing.OnReport(kOther, UndoChange::kAdded, 1);
  typing.OnReport(kField, UndoChange::kAdded, 2);
  typing.OnReport(kField, UndoChange::kCleared, 0);
  Expect(steps.Undo().has_value());
  Expect(worker.asked == std::vector<std::string>{"undo 2/3 1"});
  Expect(!steps.CanUndo());
  worker.asked.clear();
  typing.BreakAll();
  Expect(worker.asked == std::vector<std::string>{"break 2/3 1"});
}

void TestARemovedOrUnfocusedFieldLosesItsStepsWhateverTheWorkerSays() {
  FailingMemory memory;
  FakeWorker worker;
  UndoSteps steps(memory);
  TypingSteps typing(steps, worker);
  typing.OnReport(kField, UndoChange::kAdded, 1);
  typing.OnReport(kOther, UndoChange::kAdded, 1);
  typing.Forget(kField);
  Expect(steps.Undo().has_value());
  Expect(worker.asked == std::vector<std::string>{"undo 2/3 1"});
  Expect(!steps.CanUndo());
  worker.asked.clear();
  typing.BreakAll();
  Expect(worker.asked == std::vector<std::string>{"break 2/3 1"});
}

void TestForgettingAWindowDropsItsFieldsAndBreaksTheirRuns() {
  FailingMemory memory;
  FakeWorker worker;
  UndoSteps steps(memory);
  TypingSteps typing(steps, worker);
  typing.OnReport({1, 3}, UndoChange::kAdded, 4);
  typing.OnReport({1, 5}, UndoChange::kAdded, 9);
  typing.OnReport({2, 3}, UndoChange::kAdded, 1);
  typing.ForgetWindow(1);
  Expect(worker.asked.size() == 2);
  Expect(worker.asked[0] == "break 1/3 4" && worker.asked[1] == "break 1/5 9");
  Expect(steps.Undo().has_value() && !steps.CanUndo());
  Expect(worker.asked.back() == "undo 2/3 1");
}

void TestBreakAllNamesEachFieldsLastSerial() {
  FailingMemory memory;
  FakeWorker worker;
  UndoSteps steps(memory);
  TypingSteps typing(steps, worker);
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
  UndoSteps steps(memory);
  TypingSteps typing(steps, worker);
  typing.OnReport(kField, UndoChange::kAdded, 1);
  Expect(steps.SetClean().has_value() && steps.IsClean());
  memory.FailFrom(0);
  typing.OnReport(kField, UndoChange::kAdded, 2);
  Expect(typing.Unheld() == 1);
  memory.FailFrom(-1);
  // The older step is still there, and the stack is not clean at the mark.
  Expect(!steps.IsClean());
  Expect(steps.Undo().has_value() && worker.asked.back() == "undo 1/3 1");
  Expect(steps.Redo().has_value() && !steps.IsClean());
  Expect(steps.SetClean().has_value() && steps.IsClean());
}

void TestAFirstStepOfAFieldTheStackCannotHoldLeavesNoKey() {
  FailingMemory memory(0);
  FakeWorker worker;
  UndoSteps steps(memory);
  TypingSteps typing(steps, worker);
  typing.OnReport(kField, UndoChange::kAdded, 1);
  Expect(typing.Unheld() == 1 && !steps.CanUndo());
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
      UndoSteps steps(memory);
      TypingSteps typing(steps, worker);
      typing.OnReport(kField, UndoChange::kAdded, 1);
      typing.OnReport(kOther, UndoChange::kAdded, 1);
      typing.OnReport(kField, UndoChange::kAdded, 2);
      typing.OnReport(kField, UndoChange::kMerged, 2);
      typing.BreakAll();
      const auto undone = steps.Undo();
      const auto redone = steps.Redo();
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

// Held steps outlive the object their reversals name, or the other way
// round: neither order touches freed memory (the sanitizers check).
void TestTheStackAndItsTypingStepsDieInEitherOrder() {
  for (const bool typing_first : {false, true}) {
    FailingMemory memory;
    FakeWorker worker;
    auto steps = std::make_unique<UndoSteps>(memory);
    auto typing = std::make_unique<TypingSteps>(*steps, worker);
    typing->OnReport(kField, UndoChange::kAdded, 1);
    typing->OnReport(kField, UndoChange::kAdded, 2);
    Expect(steps->Undo().has_value());
    Expect(steps->CanUndo() && steps->CanRedo());
    if (typing_first) {
      typing.reset();
      steps.reset();
    } else {
      steps.reset();
      typing.reset();
    }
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
  TestTheStackAndItsTypingStepsDieInEitherOrder();
  return check_status();
}
