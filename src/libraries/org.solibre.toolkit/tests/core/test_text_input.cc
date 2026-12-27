// Covers: file-tracking R39, R40
//
// The input of an area: what is typed becomes one change of its model, a
// kept rope, a Typing step and a message to the worker, in order.
#include <cstddef>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include <solibre/undo/undo_stack.h>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../../tests/support/cxx/failing_memory.h"
#include "../support.h"
#include "core/area_copy.h"
#include "core/area_models.h"
#include "core/area_pending.h"
#include "core/field_model.h"
#include "core/text_input.h"
#include "core/typing_steps.h"
#include "protocol/app.h"
#include "scene/text_keys.h"
#include "scene/text_layout.h"

// The values are the cases' own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)
namespace {

namespace app = solibre::display::protocol::app;
using solibre::display::CaretStop;
using solibre::display::TextCommand;
using solibre::display::TextLayout;
using solibre::testing::Expect;
using solibre::testing::FailingMemory;
using solibre::toolkit::detail::AreaChangeOut;
using solibre::toolkit::detail::AreaCopy;
using solibre::toolkit::detail::AreaModels;
using solibre::toolkit::detail::AreaPending;
using solibre::toolkit::detail::FieldKey;
using solibre::toolkit::detail::FieldLayouts;
using solibre::toolkit::detail::FieldModel;
using solibre::toolkit::detail::TextInput;
using solibre::toolkit::detail::TextOut;
using solibre::toolkit::detail::TypingSteps;
using solibre::toolkit::testing::FakeTextMemory;
using solibre::undo::UndoStack;

constexpr FieldKey kArea{1, 3};
constexpr FieldKey kField{1, 4};

/// What the worker was told, as `serial after start end text`.
class Sent final : public TextOut {
 public:
  void ChangeArea(const FieldKey & /*area*/,
                  const AreaChangeOut &change) override {
    lines.push_back(
        std::to_string(change.serial) + " " + std::to_string(change.after) +
        " " + std::to_string(change.start) + " " + std::to_string(change.end) +
        " " + std::string(change.text) + " " + std::to_string(change.caret));
  }
  void SetField(const FieldKey & /*field*/, std::string_view text,
                std::size_t caret, std::size_t anchor) override {
    fields.push_back(std::string(text) + " " + std::to_string(caret) + " " +
                     std::to_string(anchor));
  }
  void Submitted(const FieldKey & /*field*/) override { submitted += 1; }
  std::vector<std::string> lines;
  std::vector<std::string> fields;
  int submitted = 0;
};

/// A layout with a caret stop at each byte, 10 pixels wide each; the text is
/// ASCII.
class ByteLayouts final : public FieldLayouts {
 public:
  std::shared_ptr<const TextLayout> Lay(const FieldKey & /*field*/,
                                        std::string_view text) override {
    auto layout = std::make_shared<TextLayout>();
    for (std::size_t byte = 0; byte <= text.size(); ++byte) {
      layout->stops.push_back(CaretStop{
          .byte = byte, .line = 0, .x = 10.0 * static_cast<double>(byte)});
    }
    return layout;
  }
  [[nodiscard]] double Scale() const override { return 1; }
};

/// An area holding `text`, its model, the stack's steps and an input.
struct Rig {
  explicit Rig(const std::string &text) : stack(memory), steps(stack, models) {
    app::AreaEdited edited;
    edited.serial = 1;
    edited.text = text;
    Expect(copy.Apply(edited, texts).has_value());
    models.Add(kArea, copy);
    input.AddArea(kArea, copy, pending);
  }
  [[nodiscard]] std::string Text() const {
    return copy.Body()->Copy(0, copy.Body()->Size()).value();
  }

  FailingMemory memory;
  FakeTextMemory texts;
  AreaCopy copy;
  AreaPending pending;
  AreaModels models;
  UndoStack stack;
  TypingSteps steps;
  Sent sent;
  TextInput input{steps, sent};
};

void TestTypingPutsTheTextOnTheModelAndSendsItWithItsSerial() {
  Rig rig("");
  Expect(rig.input.Type(kArea, "a", 100));
  Expect(rig.Text() == "a" && rig.copy.Caret() == 1);
  Expect(rig.sent.lines == std::vector<std::string>{"1 0 0 0 a 1"});
  Expect(rig.pending.Count() == 1);
}

void TestEachChangeNamesTheSerialBeforeItAsItsAfter() {
  Rig rig("xy");
  Expect(rig.input.Type(kArea, "a", 100));
  Expect(rig.input.Type(kArea, "b", 200));
  Expect(rig.sent.lines[1] == "2 1 1 1 b 2");
  Expect(rig.pending.Count() == 2);
}

void TestKeysWithinASecondAreOneTypingStepToUndo() {
  Rig rig("");
  Expect(rig.input.Type(kArea, "a", 100));
  Expect(rig.input.Type(kArea, "b", 600));
  Expect(rig.Text() == "ab");
  Expect(rig.stack.Undo().has_value());
  Expect(rig.Text().empty() && !rig.stack.CanUndo());
  rig.stack.StandIns().Reset();
}

void TestNothingTypedOrNoSuchAreaChangesNothing() {
  Rig rig("ab");
  Expect(!rig.input.Type(kArea, "", 100));
  Expect(!rig.input.Type(FieldKey{1, 9}, "c", 100));
  Expect(rig.Text() == "ab" && rig.sent.lines.empty());
  rig.input.RemoveArea(kArea);
  Expect(!rig.input.Type(kArea, "c", 100));
}

/// A field holding `text`, its caret at the end, and an input.
struct FieldRig {
  explicit FieldRig(const std::string &text)
      : stack(memory), steps(stack, models) {
    model.text = text;
    model.caret = text.size();
    model.anchor = text.size();
    input.AddField(kField, model, layouts, 100);
  }

  FailingMemory memory;
  AreaModels models;
  UndoStack stack;
  TypingSteps steps;
  Sent sent;
  FieldModel model;
  ByteLayouts layouts;
  TextInput input{steps, sent};
};

void TestTypingInAFieldPutsTheTextOnTheModelAndSendsItAll() {
  FieldRig rig("ab");
  Expect(rig.input.TypeInField(kField, "c", 100));
  Expect(rig.model.text == "abc" && rig.model.caret == 3);
  Expect(rig.sent.fields == std::vector<std::string>{"abc 3 3"});
  Expect(rig.stack.CanUndo());
  rig.stack.StandIns().Reset();
}

void TestBackspaceDeletesBeforeTheCaretAndAMoveSendsTheCaret() {
  FieldRig rig("abc");
  Expect(rig.input.KeyInField(kField, TextCommand::kBackspace, false, 100));
  Expect(rig.model.text == "ab" && rig.model.caret == 2);
  Expect(rig.input.KeyInField(kField, TextCommand::kLeft, false, 200));
  Expect(rig.model.text == "ab" && rig.model.caret == 1);
  Expect(rig.sent.fields == (std::vector<std::string>{"ab 2 2", "ab 1 1"}));
  Expect(!rig.input.KeyInField(kField, TextCommand::kUndo, false, 300));
  rig.stack.StandIns().Reset();
}

void TestEnterSubmitsAndATooLongTextIsRefused() {
  FieldRig rig("ab");
  Expect(rig.input.Enter(kField) && rig.sent.submitted == 1);
  Expect(!rig.input.Enter(FieldKey{1, 9}) && rig.sent.submitted == 1);
  const std::string longer(120, 'x');
  Expect(!rig.input.TypeInField(kField, longer, 100));
  Expect(rig.model.text == "ab" && rig.sent.fields.empty());
}

void TestLosingFocusEndsTheFieldsSteps() {
  FieldRig rig("ab");
  Expect(rig.input.TypeInField(kField, "c", 100));
  Expect(rig.stack.CanUndo());
  rig.input.FieldFocusLost(kField);
  Expect(!rig.stack.CanUndo());
  rig.stack.StandIns().Reset();
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)

int main() {
  TestTypingPutsTheTextOnTheModelAndSendsItWithItsSerial();
  TestEachChangeNamesTheSerialBeforeItAsItsAfter();
  TestKeysWithinASecondAreOneTypingStepToUndo();
  TestNothingTypedOrNoSuchAreaChangesNothing();
  TestTypingInAFieldPutsTheTextOnTheModelAndSendsItAll();
  TestBackspaceDeletesBeforeTheCaretAndAMoveSendsTheCaret();
  TestEnterSubmitsAndATooLongTextIsRefused();
  TestLosingFocusEndsTheFieldsSteps();
  return check_status();
}
