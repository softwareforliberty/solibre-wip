// Covers: toolkit-parts R46, R51, R52, Q4
//
// Fields and text areas joined to a window's undo stack: the `joins-undo`
// each is sent with, a worker's step standing as a Typing step whose undo
// asks the worker, the typing run ended by the app's own steps and a save,
// an undo the worker asks for, and a window moving to another stack.
#include <cstdint>
#include <memory>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "harness.h"
#include "in_turns.h"
#include "protocol/app.h"
#include "solibre/toolkit/application.h"
#include "solibre/toolkit/text_area.h"
#include "solibre/toolkit/text_field.h"
#include "solibre/toolkit/undo_stack.h"
#include "solibre/toolkit/window.h"

// The ids are the first window's and its content's, and the serials the
// worker's.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace app = solibre::display::protocol::app;
using solibre::testing::Expect;
using solibre::toolkit::TextArea;
using solibre::toolkit::TextField;
using solibre::toolkit::UndoResult;
using solibre::toolkit::UndoStack;
using solibre::toolkit::Window;
using solibre::toolkit::testing::Harness;
using solibre::toolkit::testing::InTurns;
using solibre::toolkit::testing::Messages;
using solibre::toolkit::testing::SentOf;

constexpr std::uint32_t kWindow = 1;
constexpr std::uint32_t kField = 1;

// The worker reports its step `serial` of the field `change`.
app::TextStep Step(std::uint32_t serial, app::UndoChange change) {
  return app::TextStep{kWindow, kField, serial, change};
}

// A window whose content is a text field, as the app makes it.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
struct Rig {
  Harness harness;
  Window &window = harness.MakeWindow();
  TextField &field = Content();

  TextField &Content() {
    auto content = window.SetContent(std::make_unique<TextField>());
    Expect(content.has_value());
    return content->get();
  }
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

UndoResult Reversal() { return UndoResult::kChanged; }

void TestAFieldJoinsOnlyWithAStackAndWhenNotKeptOut() {
  Rig plain;
  Expect(plain.harness.Run({Messages()}) == 1);
  Expect(!SentOf<app::SetField>(plain.harness.Platform()).back().joins_undo);

  Rig stacked;
  static_cast<void>(stacked.window.UndoStack());
  Expect(stacked.harness.Run({Messages()}) == 1);
  Expect(SentOf<app::SetField>(stacked.harness.Platform()).back().joins_undo);

  Rig kept_out;
  static_cast<void>(kept_out.window.UndoStack());
  kept_out.field.SetJoinsUndo(false);
  Expect(kept_out.harness.Run({Messages()}) == 1);
  Expect(!SentOf<app::SetField>(kept_out.harness.Platform()).back().joins_undo);
}

void TestATextAreaJoinsAsAFieldDoes() {
  Harness harness;
  Window &window = harness.MakeWindow();
  auto area = window.SetContent(std::make_unique<TextArea>(harness.App()));
  Expect(area.has_value());
  static_cast<void>(window.UndoStack());
  area->get().SetJoinsUndo(true);
  Expect(harness.Run({Messages()}) == 1);
  Expect(SentOf<app::SetTextArea>(harness.Platform()).back().joins_undo);
}

void TestAWindowGainingAStackSendsItsFieldsAgainAsJoined() {
  Rig rig;
  InTurns(rig.harness,
          {[] {}, [&] { static_cast<void>(rig.window.UndoStack()); }, [] {}});
  const auto sets = SentOf<app::SetField>(rig.harness.Platform());
  Expect(sets.size() == 2 && !sets.front().joins_undo &&
         sets.back().joins_undo);
}

void TestAWorkersStepIsATypingStepWhoseUndoAsksTheWorker() {
  Rig rig;
  UndoStack &stack = rig.window.UndoStack();
  InTurns(rig.harness,
          {[] {}, [] {}, [&] { Expect(stack.Undo().has_value()); }},
          {Messages(Step(7, app::UndoChange::kAdded))});
  const auto asked = SentOf<app::UndoText>(rig.harness.Platform());
  Expect(asked.size() == 1);
  Expect(asked.at(0).window == kWindow && asked.at(0).node == kField);
  Expect(asked.at(0).serial == 7 && !asked.at(0).redo);
  Expect(!stack.CanUndo() && stack.CanRedo() && stack.RedoName() == "Typing");
}

void TestAnAppStepAndASaveEndTheTypingRunButAnUndoDoesNot() {
  Rig rig;
  UndoStack &stack = rig.window.UndoStack();
  InTurns(rig.harness,
          {[] {}, [] {},
           [&] { Expect(stack.Register("Count", Reversal).has_value()); },
           [&] { Expect(stack.SetClean().has_value()); },
           [&] { Expect(stack.Undo().has_value()); }},
          {Messages(Step(7, app::UndoChange::kAdded))});
  const auto breaks = SentOf<app::TextBreak>(rig.harness.Platform());
  // One for the step the app registered and one for the save, each naming the
  // serial the toolkit last heard; none for the registrations of the undo.
  Expect(breaks.size() == 2);
  Expect(breaks.at(0).window == kWindow && breaks.at(0).node == kField);
  Expect(breaks.at(0).serial == 7 && breaks.at(1).serial == 7);
}

void TestAStepTheWorkerDoesNotHoldAnswersStaleAndGoes() {
  Rig rig;
  UndoStack &stack = rig.window.UndoStack();
  InTurns(rig.harness, {[] {}, [] {}, [&] { Expect(!stack.CanUndo()); }},
          {Messages(Step(7, app::UndoChange::kAdded),
                    Step(7, app::UndoChange::kStale))});
}

void TestATextFieldLosingFocusDropsItsSteps() {
  Rig rig;
  UndoStack &stack = rig.window.UndoStack();
  InTurns(rig.harness, {[] {}, [] {}, [&] { Expect(!stack.CanUndo()); }},
          {Messages(Step(1, app::UndoChange::kAdded)),
           Messages(app::FieldFocus{kWindow, kField, false})});
}

void TestAFieldLeavingItsWindowDropsItsSteps() {
  Rig rig;
  UndoStack &stack = rig.window.UndoStack();
  InTurns(
      rig.harness,
      {[] {}, [] {},
       [&] {
         Expect(stack.CanUndo());
         Expect(
             rig.window.SetContent(std::make_unique<TextField>()).has_value());
       },
       [&] { Expect(!stack.CanUndo()); }},
      {Messages(Step(1, app::UndoChange::kAdded))});
}

void TestAnUndoTheWorkerAsksForIsOrderedByTheStack() {
  Rig rig;
  const UndoStack &stack = rig.window.UndoStack();
  InTurns(
      rig.harness, {[] {}, [] {}, [] {}},
      {Messages(app::Focus{kWindow, true}, Step(7, app::UndoChange::kAdded)),
       Messages(app::UndoAsked{kWindow, false})});
  Expect(SentOf<app::UndoText>(rig.harness.Platform()).size() == 1);
  Expect(!stack.CanUndo());
}

void TestAWindowMovedToAnotherStackLeavesItsStepsAndEndsItsRuns() {
  Rig rig;
  UndoStack &old_stack = rig.window.UndoStack();
  // A stack that outlives the window using it: the app's.
  UndoStack &other = rig.harness.App().UndoStack();
  InTurns(rig.harness,
          {[] {},
           [&] {
             Expect(old_stack.CanUndo());
             rig.window.SetUndoStack(other);
           },
           [&] {
             Expect(!old_stack.CanUndo() && &rig.window.UndoStack() == &other);
           }},
          {Messages(Step(7, app::UndoChange::kAdded))});
  const auto breaks = SentOf<app::TextBreak>(rig.harness.Platform());
  Expect(breaks.size() == 1 && breaks.at(0).serial == 7);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestAFieldJoinsOnlyWithAStackAndWhenNotKeptOut();
  TestATextAreaJoinsAsAFieldDoes();
  TestAWindowGainingAStackSendsItsFieldsAgainAsJoined();
  TestAWorkersStepIsATypingStepWhoseUndoAsksTheWorker();
  TestAnAppStepAndASaveEndTheTypingRunButAnUndoDoesNot();
  TestAStepTheWorkerDoesNotHoldAnswersStaleAndGoes();
  TestATextFieldLosingFocusDropsItsSteps();
  TestAFieldLeavingItsWindowDropsItsSteps();
  TestAnUndoTheWorkerAsksForIsOrderedByTheStack();
  TestAWindowMovedToAnotherStackLeavesItsStepsAndEndsItsRuns();
  return check_status();
}
