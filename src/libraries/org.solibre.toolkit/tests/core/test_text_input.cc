// Covers: file-tracking R39, R40
//
// The input of an area: what is typed becomes one change of its model, a
// kept rope, a Typing step and a message to the worker, in order.
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

#include <solibre/undo/undo_stack.h>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../../tests/support/cxx/failing_memory.h"
#include "../support.h"
#include "core/area_copy.h"
#include "core/area_pending.h"
#include "core/field_model.h"
#include "core/text_input.h"
#include "core/text_keys.h"
#include "core/typing_record.h"
#include "core/typing_steps.h"
#include "drawing/geometry.h"
#include "scene/area_lines.h"
#include "scene/text_layout.h"
#include "scene/text_rope.h"

// The values are the cases' own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)
namespace {

using solibre::display::AreaLines;
using solibre::display::CaretStop;
using solibre::display::LinePlace;
using solibre::display::PointF;
using solibre::display::TextCommand;
using solibre::display::TextLayout;
using solibre::display::scene::TextRope;
using solibre::testing::Expect;
using solibre::testing::FailingMemory;
using solibre::toolkit::detail::AreaChangeOut;
using solibre::toolkit::detail::AreaCopy;
using solibre::toolkit::detail::AreaGeometry;
using solibre::toolkit::detail::AreaPending;
using solibre::toolkit::detail::AreaPoint;
using solibre::toolkit::detail::FieldKey;
using solibre::toolkit::detail::FieldLayouts;
using solibre::toolkit::detail::FieldModel;
using solibre::toolkit::detail::NoSteps;
using solibre::toolkit::detail::TextChange;
using solibre::toolkit::detail::TextInput;
using solibre::toolkit::detail::TextModel;
using solibre::toolkit::detail::TextOut;
using solibre::toolkit::detail::TypingSteps;
using solibre::toolkit::testing::FakeTextMemory;
using solibre::toolkit::testing::SeedArea;
using solibre::undo::UndoStack;

constexpr FieldKey kArea{.window = 1, .node = 3};
constexpr FieldKey kField{.window = 1, .node = 4};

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
  void SetCaret(const FieldKey & /*area*/, std::size_t caret,
                std::size_t anchor) override {
    carets.push_back(std::to_string(caret) + " " + std::to_string(anchor));
  }
  std::vector<std::string> lines;
  std::vector<std::string> fields;
  std::vector<std::string> carets;
  int submitted = 0;
};

/// A layout with a caret stop at each byte, 10 pixels wide each; the text is
/// ASCII. None while `ready` is false.
class ByteLayouts final : public FieldLayouts {
 public:
  std::shared_ptr<const TextLayout> Lay(const FieldKey & /*field*/,
                                        std::string_view text) override {
    if (!ready) {
      return nullptr;
    }
    auto layout = std::make_shared<TextLayout>();
    for (std::size_t byte = 0; byte <= text.size(); ++byte) {
      layout->stops.push_back(CaretStop{
          .byte = byte, .line = 0, .x = 10.0 * static_cast<double>(byte)});
    }
    return layout;
  }
  [[nodiscard]] double Scale() const override { return 1; }
  bool ready = true;
};

/// The lines of a text whose paragraphs are lines 20 pixels high, each byte
/// 10 pixels wide, as ASCII.
class RowLines final : public AreaLines {
 public:
  explicit RowLines(std::string text) : text_(std::move(text)) {}
  std::size_t BoundaryAt(const PointF &at) override {
    const std::size_t row = std::min(RowOfY(at.y), Starts().size() - 1);
    const double column = std::max(0.0, std::round(at.x / 10));
    return std::min(Starts()[row] + static_cast<std::size_t>(column),
                    EndOf(row));
  }
  std::size_t GraphemeAt(const PointF &at) override { return BoundaryAt(at); }
  LinePlace PlaceOf(std::size_t byte) override {
    const std::size_t row = RowOf(byte);
    return LinePlace{.x = 10.0 * static_cast<double>(byte - Starts()[row]),
                     .top = 20.0 * static_cast<double>(row),
                     .height = 20,
                     .begin = Starts()[row],
                     .end = EndOf(row)};
  }
  std::optional<std::size_t> Above(std::size_t byte, double x) override {
    const std::size_t row = RowOf(byte);
    if (row == 0) {
      return std::nullopt;
    }
    return BoundaryAt({.x = x, .y = 20.0 * static_cast<double>(row - 1)});
  }
  std::optional<std::size_t> Below(std::size_t byte, double x) override {
    const std::size_t row = RowOf(byte);
    if (row + 1 >= Starts().size()) {
      return std::nullopt;
    }
    return BoundaryAt({.x = x, .y = 20.0 * static_cast<double>(row + 1)});
  }
  std::size_t Before(std::size_t byte) override {
    return byte == 0 ? 0 : byte - 1;
  }
  std::size_t After(std::size_t byte) override {
    return std::min(byte + 1, text_.size());
  }
  std::size_t WordBefore(std::size_t byte) override { return Before(byte); }
  std::size_t WordAfter(std::size_t byte) override { return After(byte); }
  std::pair<std::size_t, std::size_t> SegmentAt(std::size_t byte) override {
    return {byte, After(byte)};
  }
  std::pair<std::size_t, std::size_t> ParagraphAround(
      std::size_t byte) override {
    const std::size_t row = RowOf(byte);
    return {Starts()[row], EndOf(row)};
  }
  std::size_t Size() override { return text_.size(); }
  double ContentHeight() override {
    return 20.0 * static_cast<double>(Starts().size());
  }

 private:
  [[nodiscard]] std::vector<std::size_t> Starts() const {
    std::vector<std::size_t> starts{0};
    for (std::size_t at = 0; at < text_.size(); ++at) {
      if (text_[at] == '\n') {
        starts.push_back(at + 1);
      }
    }
    return starts;
  }
  [[nodiscard]] std::size_t EndOf(std::size_t row) const {
    const auto starts = Starts();
    return row + 1 < starts.size() ? starts[row + 1] - 1 : text_.size();
  }
  [[nodiscard]] std::size_t RowOf(std::size_t byte) const {
    const auto starts = Starts();
    std::size_t row = 0;
    while (row + 1 < starts.size() && starts[row + 1] <= byte) {
      ++row;
    }
    return row;
  }
  [[nodiscard]] static std::size_t RowOfY(double y) {
    return y < 0 ? 0 : static_cast<std::size_t>(y / 20);
  }
  std::string text_;
};

/// The geometry of an area, made of `RowLines`, not ready while `ready` is
/// false.
class RowGeometry final : public AreaGeometry {
 public:
  std::unique_ptr<AreaLines> Lines(const TextRope &text) override {
    if (!ready) {
      return nullptr;
    }
    std::string bytes;
    text.ForEachChunk(0, text.Size(), [&bytes](std::string_view piece) {
      bytes.append(piece);
    });
    return std::make_unique<RowLines>(std::move(bytes));
  }
  [[nodiscard]] double Scale() const override { return 1; }
  [[nodiscard]] double ViewHeight() const override { return 100; }
  double ViewTop(const TextRope & /*text*/) override { return 0; }
  bool ready = true;
};

/// The model of the one area a test types in: the stack's steps put an edit
/// on its copy, or take it off. A field has none, and nothing happens.
class AreaModel final : public TextModel {
 public:
  void Hold(AreaCopy &copy) { copy_ = std::ref(copy); }
  void Apply(const FieldKey & /*field*/, const TextChange &change,
             bool reverse) override {
    if (copy_) {
      // A copy that cannot hold the text keeps the text it had.
      std::ignore = copy_->get().ApplyChange(change, reverse);
    }
  }

 private:
  std::optional<std::reference_wrapper<AreaCopy>> copy_;
};

/// An area holding `text`, its model, the stack's steps and an input.
struct Rig {
  explicit Rig(const std::string &text) : stack(memory), steps(stack, models) {
    SeedArea(copy, text, texts);
    models.Hold(copy);
    input.AddArea(kArea, copy, pending, geometry);
  }
  [[nodiscard]] std::string Text() const {
    return copy.Body()->Copy(0, copy.Body()->Size()).value();
  }

  FailingMemory memory;
  FakeTextMemory texts;
  AreaCopy copy;
  AreaPending pending;
  RowGeometry geometry;
  AreaModel models;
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
  Expect(!rig.input.Type(FieldKey{.window = 1, .node = 9}, "c", 100));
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
  AreaModel models;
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

// Covers: file-tracking R39, R40
void TestAFieldWithNoStackTypesAndLeavesNoStep() {
  NoSteps steps;
  Sent sent;
  FieldModel model;
  ByteLayouts layouts;
  TextInput input{steps, sent};
  input.AddField(kField, model, layouts, 100);
  Expect(input.TypeInField(kField, "c", 100));
  Expect(model.text == "c" && sent.fields == std::vector<std::string>{"c 1 1"});
  input.RemoveField(kField);
}

// Covers: file-tracking R39, R40
void TestAnEditStartsFromTheCaretTheModelHasNowNotTheEditorsOwn() {
  FieldRig rig("abc");
  // The app's undo or text set moved the model under the input.
  rig.model.text = "xyz";
  rig.model.caret = 1;
  rig.model.anchor = 1;
  Expect(rig.input.TypeInField(kField, "-", 100));
  Expect(rig.model.text == "x-yz" && rig.model.caret == 2);
  rig.stack.StandIns().Reset();
}

void TestEnterSubmitsAndATooLongTextIsRefused() {
  FieldRig rig("ab");
  Expect(rig.input.Enter(kField) && rig.sent.submitted == 1);
  Expect(!rig.input.Enter(FieldKey{.window = 1, .node = 9}) &&
         rig.sent.submitted == 1);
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

void TestAMoveKeyInAnAreaMovesTheCaretOnly() {
  Rig rig("ab");
  Expect(rig.input.KeyInArea(kArea, TextCommand::kRight, false, 100));
  Expect(rig.copy.Caret() == 1 && rig.copy.Anchor() == 1);
  Expect(rig.sent.carets == std::vector<std::string>{"1 1"});
  Expect(rig.sent.lines.empty() && rig.pending.Count() == 0);
  Expect(!rig.input.KeyInArea(kArea, TextCommand::kUndo, false, 200));
}

void TestBackspaceInAnAreaIsAChange() {
  Rig rig("ab");
  Expect(rig.input.KeyInArea(kArea, TextCommand::kTextEnd, false, 100));
  Expect(rig.input.KeyInArea(kArea, TextCommand::kBackspace, false, 200));
  Expect(rig.Text() == "a" && rig.copy.Caret() == 1);
  Expect(rig.sent.lines == std::vector<std::string>{"1 0 1 2  1"});
  Expect(rig.stack.CanUndo());
  rig.stack.StandIns().Reset();
}

void TestAPressPlacesTheCaretAndDownKeepsTheColumn() {
  Rig rig("abc\nd");
  const AreaPoint at{.serial = 0, .paragraph = 0, .x = 20, .y = 0};
  Expect(rig.input.PressInArea(kArea, at, false, 100));
  Expect(rig.copy.Caret() == 2);
  Expect(rig.input.KeyInArea(kArea, TextCommand::kDown, false, 200));
  Expect(rig.copy.Caret() == 5);
  Expect(rig.sent.carets == (std::vector<std::string>{"2 2", "5 5"}));
}

void TestAPressOnOlderTextIsMappedForwardOverTheChangesSinceIt() {
  Rig rig("ab\ncd");
  Expect(rig.input.Type(kArea, "xx", 100));
  // The worker placed it on the text before the change: paragraph "cd" at 3.
  const AreaPoint at{.serial = 0, .paragraph = 3, .x = 10, .y = 0};
  Expect(rig.input.PressInArea(kArea, at, false, 200));
  Expect(rig.Text() == "xxab\ncd" && rig.copy.Caret() == 6);
  rig.stack.StandIns().Reset();
}

void TestADragExtendsFromThePressUntilTheRelease() {
  Rig rig("abcdef");
  const AreaPoint press{.serial = 0, .paragraph = 0, .x = 10, .y = 0};
  const AreaPoint drag{.serial = 0, .paragraph = 0, .x = 40, .y = 0};
  Expect(rig.input.PressInArea(kArea, press, false, 100));
  Expect(rig.input.DragInArea(kArea, drag, 150));
  Expect(rig.copy.Caret() == 4 && rig.copy.Anchor() == 1);
  Expect(rig.sent.carets == (std::vector<std::string>{"1 1", "4 1"}));
  Expect(rig.input.ReleaseInArea(kArea));
  Expect(!rig.input.DragInArea(kArea, press, 200));
  Expect(rig.copy.Caret() == 4);
}

void TestInputWaitsForTheLayoutAndThenGoesInOrder() {
  Rig rig("ab");
  rig.geometry.ready = false;
  const AreaPoint at{.serial = 0, .paragraph = 0, .x = 10, .y = 0};
  Expect(!rig.input.PressInArea(kArea, at, false, 100));
  Expect(!rig.input.Type(kArea, "z", 200));
  Expect(!rig.input.KeyInArea(kArea, TextCommand::kRight, false, 300));
  Expect(rig.input.Waiting() == 3 && rig.Text() == "ab");
  rig.input.Resume();
  Expect(rig.input.Waiting() == 3);
  rig.geometry.ready = true;
  rig.input.Resume();
  Expect(rig.input.Waiting() == 0);
  Expect(rig.Text() == "azb" && rig.copy.Caret() == 3);
  Expect(rig.sent.lines.size() == 1);
  rig.stack.StandIns().Reset();
}

void TestAPressInAFieldPlacesTheCaretAndADragExtendsIt() {
  FieldRig rig("abc");
  Expect(rig.input.PressInField(kField, 20, false, 100));
  Expect(rig.model.caret == 2);
  Expect(rig.input.DragInField(kField, 30, 150));
  Expect(rig.model.caret == 3 && rig.model.anchor == 2);
  Expect(rig.sent.fields == (std::vector<std::string>{"abc 2 2", "abc 3 2"}));
}

void TestAFieldsInputWaitsForTheLayoutAndThenGoesInOrder() {
  FieldRig rig("ab");
  rig.layouts.ready = false;
  Expect(!rig.input.TypeInField(kField, "c", 100));
  Expect(!rig.input.PressInField(kField, 10, false, 200));
  Expect(rig.input.Waiting() == 2 && rig.model.text == "ab");
  rig.layouts.ready = true;
  rig.input.Resume();
  Expect(rig.input.Waiting() == 0);
  Expect(rig.sent.fields == (std::vector<std::string>{"abc 3 3", "abc 1 1"}));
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
  TestAFieldWithNoStackTypesAndLeavesNoStep();
  TestAnEditStartsFromTheCaretTheModelHasNowNotTheEditorsOwn();
  TestEnterSubmitsAndATooLongTextIsRefused();
  TestLosingFocusEndsTheFieldsSteps();
  TestAMoveKeyInAnAreaMovesTheCaretOnly();
  TestBackspaceInAnAreaIsAChange();
  TestAPressPlacesTheCaretAndDownKeepsTheColumn();
  TestAPressOnOlderTextIsMappedForwardOverTheChangesSinceIt();
  TestADragExtendsFromThePressUntilTheRelease();
  TestInputWaitsForTheLayoutAndThenGoesInOrder();
  TestAPressInAFieldPlacesTheCaretAndADragExtendsIt();
  TestAFieldsInputWaitsForTheLayoutAndThenGoesInOrder();
  return check_status();
}
