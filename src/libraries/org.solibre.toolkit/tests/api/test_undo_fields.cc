// Covers: toolkit-parts R46, R51, R52, Q4
//
// A field joined to a window's undo stack: a Typing step the toolkit's text
// input made stands on the stack and its undo gives the text back, the field
// losing focus or leaving its window drops its steps, and a window moving to
// another stack leaves them. (The keys' own steps are in
// tests/integration/test_field_texts.cc, where the fonts can lay text out.)
#include <cstdint>
#include <memory>
#include <string_view>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "api/core_access.h"
#include "core/typing_record.h"
#include "core/typing_steps.h"
#include "harness.h"
#include "in_turns.h"
#include "protocol/app.h"
#include "solibre/toolkit/application.h"
#include "solibre/toolkit/text_field.h"
#include "solibre/toolkit/window.h"
#include "solibre/undo/undo_stack.h"

// The ids are the first window's and its content's.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

// jscpd:ignore-start (each file names the symbols it uses)
namespace app = solibre::display::protocol::app;
using solibre::testing::Expect;
using solibre::toolkit::TextField;
using solibre::toolkit::Window;
using solibre::toolkit::detail::CoreAccess;
using solibre::toolkit::detail::FieldKey;
using solibre::toolkit::detail::TextChange;
using solibre::toolkit::testing::Harness;
using solibre::toolkit::testing::InTurns;
using solibre::toolkit::testing::Messages;
using solibre::undo::UndoStack;
// jscpd:ignore-end

constexpr std::uint32_t kWindow = 1;
constexpr std::uint32_t kField = 1;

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

  // The typing of `text` at the start of the field, as the text input makes
  // it, held by `stack`.
  void Type(UndoStack &stack, std::string_view text) {
    const TextChange change{.start = 0,
                            .removed = {},
                            .inserted = text,
                            .caret_before = 0,
                            .anchor_before = 0,
                            .caret_after = text.size(),
                            .anchor_after = text.size()};
    Expect(CoreAccess::EventsOf(harness.App(), stack)
               ->Steps()
               .OnEdit(FieldKey{kWindow, kField}, change, 1, 0));
  }
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

void TestATypingStepWhoseUndoGivesTheTextBack() {
  Rig rig;
  UndoStack &stack = rig.window.UndoStack();
  InTurns(rig.harness,
          {[] {},
           [&] {
             Expect(rig.field.SetText("ab").has_value());
             rig.Type(stack, "ab");
           },
           [&] {
             Expect(stack.CanUndo() && stack.UndoName() == "Typing");
             Expect(stack.Undo().has_value());
           },
           [&] { Expect(rig.field.Text().empty()); }});
  Expect(!stack.CanUndo() && stack.CanRedo() && stack.RedoName() == "Typing");
}

// jscpd:ignore-start (each case sets a field's text and has the input type it)
void TestATextFieldLosingFocusDropsItsSteps() {
  Rig rig;
  UndoStack &stack = rig.window.UndoStack();
  InTurns(rig.harness,
          {[] {},
           [&] {
             Expect(rig.field.SetText("ab").has_value());
             rig.Type(stack, "ab");
           },
           [&] { Expect(stack.CanUndo()); }, [&] { Expect(!stack.CanUndo()); }},
          {Messages(), Messages(),
           Messages(app::FieldFocus{kWindow, kField, false})});
}

void TestAFieldLeavingItsWindowDropsItsSteps() {
  Rig rig;
  UndoStack &stack = rig.window.UndoStack();
  InTurns(
      rig.harness,
      {[] {},
       [&] {
         Expect(rig.field.SetText("ab").has_value());
         rig.Type(stack, "ab");
       },
       [&] {
         Expect(stack.CanUndo());
         Expect(
             rig.window.SetContent(std::make_unique<TextField>()).has_value());
       },
       [&] { Expect(!stack.CanUndo()); }});
}

void TestAWindowMovedToAnotherStackLeavesItsSteps() {
  Rig rig;
  UndoStack &old_stack = rig.window.UndoStack();
  // A stack that outlives the window using it: the app's.
  UndoStack &other = rig.harness.App().UndoStack();
  InTurns(rig.harness,
          {[] {},
           [&] {
             Expect(rig.field.SetText("ab").has_value());
             rig.Type(old_stack, "ab");
           },
           [&] {
             Expect(old_stack.CanUndo());
             rig.window.SetUndoStack(other);
           },
           [&] {
             Expect(!old_stack.CanUndo() && &rig.window.UndoStack() == &other);
           }});
}

// jscpd:ignore-end

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestATypingStepWhoseUndoGivesTheTextBack();
  TestATextFieldLosingFocusDropsItsSteps();
  TestAFieldLeavingItsWindowDropsItsSteps();
  TestAWindowMovedToAnotherStackLeavesItsSteps();
  return check_status();
}
