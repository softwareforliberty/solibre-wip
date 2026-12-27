// Covers: toolkit-demo R28, R29, R30, R31, R32, R33, R46; text-editor R42, R44
//
// A field's editor: the Field keys by graphemes and words in logical order,
// Shift extending from where the selection began, a move without Shift
// collapsing a selection, deletions, typed text refused past `max-length` and
// 1,024 bytes, a caret that is always on a grapheme boundary, presses, drags
// and double presses by the nearest boundary, and the sideways scroll that
// moves the least it must, and the caret's blink.
#include "scene/field_editor.h"
#include "scene/text_keys.h"

#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "../../../../../../tests/support/check.h"
#include "../../../../../../tests/support/cxx/expect.h"
#include "../../drawing/fixtures.h"
#include "rule_unicode.h"
#include "scene/text_layout.h"

// The numbers are the cases' texts, positions and times.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::FieldEditor;
using solibre::display::FieldView;
using solibre::display::TextCommand;
using solibre::display::TextLayout;
using solibre::display::TextLayouter;
using solibre::display::TextSpec;
using solibre::display::testing::FakeShaper;
using solibre::display::testing::RuleUnicode;
using solibre::testing::Expect;

constexpr std::int64_t kMs = 1000;
constexpr std::int64_t kSecond = 1000 * kMs;

// A field's text, laid out as the worker does with the test shaper, whose
// glyph for each code point is 10 pixels wide, and its editor.
class Rig {
 public:
  explicit Rig(std::string text, std::optional<std::size_t> caret = {})
      : layouter_(shaper_, unicode_, 1),
        text_(std::move(text)),
        editor_(caret.value_or(text_.size())) {
    Lay();
  }

  [[nodiscard]] FieldView View() const { return {text_, layout_.get(), 1}; }
  [[nodiscard]] FieldEditor &Editor() { return editor_; }
  // The time of the next key, in microseconds.
  void SetTime(std::int64_t microseconds) { clock_us_ = microseconds; }
  [[nodiscard]] const FieldEditor &Editor() const { return editor_; }
  [[nodiscard]] const std::string &Text() const { return text_; }

  // The key applied as the scene does: a new text is laid out and settled.
  // The text the key gave, if it changed it, which the app is told.
  std::optional<std::string> Key(TextCommand key, bool shift = false) {
    auto text = editor_.Key(key, shift, View(), clock_us_);
    if (text) {
      Replace(*text);
    }
    return text;
  }

  // Typed text, refused when nothing changed; whether it was taken.
  bool Insert(std::string_view typed, std::uint16_t max_length = 100) {
    auto text = editor_.Insert(typed, max_length, View(), clock_us_);
    if (!text) {
      return false;
    }
    Replace(std::move(*text));
    return true;
  }

  void Press(double x, bool shift = false, std::int64_t now = 0) {
    editor_.PressAt(x, shift, now, View());
  }

  void Drag(double x) { editor_.DragTo(x, View()); }

  [[nodiscard]] bool Selected(std::size_t first, std::size_t last) const {
    return editor_.Selection() == std::pair{first, last};
  }

 private:
  void Lay() {
    TextSpec spec;
    spec.text = text_;
    layout_ = layouter_.Lay(spec, std::numeric_limits<double>::infinity());
  }

  void Replace(std::string text) {
    text_ = std::move(text);
    Lay();
    editor_.Settle(View());
  }

  FakeShaper shaper_;
  RuleUnicode unicode_;
  TextLayouter layouter_;
  std::string text_;
  std::shared_ptr<const TextLayout> layout_;
  FieldEditor editor_;
  std::int64_t clock_us_ = 0;
};

void TestAFieldsEditorStartsWithTheCaretAtTheEndAndNothingSelected() {
  const Rig rig("abc");
  Expect(rig.Editor().Caret() == 3);
  Expect(rig.Editor().Anchor() == 3);
  Expect(!rig.Editor().Selection().has_value());
}

void TestLeftAndRightMoveOneGraphemeAndStopAtTheEnds() {
  Rig rig("abc");
  rig.Key(TextCommand::kLeft);
  Expect(rig.Editor().Caret() == 2);
  rig.Key(TextCommand::kLeft);
  rig.Key(TextCommand::kLeft);
  rig.Key(TextCommand::kLeft);
  Expect(rig.Editor().Caret() == 0);
  rig.Key(TextCommand::kRight);
  Expect(rig.Editor().Caret() == 1);
  rig.Key(TextCommand::kRight);
  rig.Key(TextCommand::kRight);
  rig.Key(TextCommand::kRight);
  Expect(rig.Editor().Caret() == 3);
}

void TestAGraphemeOfSeveralCodePointsIsOneStep() {
  // "e" and a combining acute accent are one grapheme of 3 bytes.
  Rig rig("e\xCC\x81x");
  rig.Key(TextCommand::kLeft);
  Expect(rig.Editor().Caret() == 3);
  rig.Key(TextCommand::kLeft);
  Expect(rig.Editor().Caret() == 0);
  rig.Key(TextCommand::kRight);
  Expect(rig.Editor().Caret() == 3);
}

void TestHomeAndEndGoToTheStartAndTheEnd() {
  Rig rig("abc", 1);
  rig.Key(TextCommand::kLineEnd);
  Expect(rig.Editor().Caret() == 3);
  rig.Key(TextCommand::kLineStart);
  Expect(rig.Editor().Caret() == 0);
}

void TestWordMovesPassTheSegmentsThatAreNotWords() {
  // "foo" 0-3, a space, "bar" 4-7, a comma and a space, "baz" 9-12.
  Rig rig("foo bar, baz", 0);
  rig.Key(TextCommand::kWordRight);
  Expect(rig.Editor().Caret() == 3);
  rig.Key(TextCommand::kWordRight);
  Expect(rig.Editor().Caret() == 7);
  rig.Key(TextCommand::kWordRight);
  Expect(rig.Editor().Caret() == 12);
  rig.Key(TextCommand::kWordLeft);
  Expect(rig.Editor().Caret() == 9);
  rig.Key(TextCommand::kWordLeft);
  Expect(rig.Editor().Caret() == 4);
  rig.Key(TextCommand::kWordLeft);
  Expect(rig.Editor().Caret() == 0);
}

void TestAWordMoveFromInsideAWordGoesToThatWordsEdge() {
  Rig rig("foo bar", 5);
  rig.Key(TextCommand::kWordRight);
  Expect(rig.Editor().Caret() == 7);
  Rig left("foo bar", 5);
  left.Key(TextCommand::kWordLeft);
  Expect(left.Editor().Caret() == 4);
}

void TestShiftExtendsTheSelectionFromWhereItBeganInBothDirections() {
  Rig rig("abcd", 2);
  rig.Key(TextCommand::kLeft, true);
  rig.Key(TextCommand::kLeft, true);
  Expect(rig.Editor().Anchor() == 2);
  Expect(rig.Editor().Caret() == 0);
  Expect(rig.Selected(0, 2));
  rig.Key(TextCommand::kRight, true);
  rig.Key(TextCommand::kRight, true);
  rig.Key(TextCommand::kRight, true);
  Expect(rig.Editor().Anchor() == 2);
  Expect(rig.Selected(2, 3));
  rig.Key(TextCommand::kLineEnd, true);
  Expect(rig.Selected(2, 4));
  rig.Key(TextCommand::kLineStart, true);
  Expect(rig.Selected(0, 2));
  Expect(rig.Editor().Caret() == 0);
}

// Selects the two code points after the caret, going forward.
void SelectTwoForward(Rig &rig) {
  rig.Key(TextCommand::kRight, true);
  rig.Key(TextCommand::kRight, true);
}

void TestAMoveWithoutShiftCollapsesASelectionToItsStartOrItsEnd() {
  Rig back("abcd", 3);
  back.Key(TextCommand::kLeft, true);
  back.Key(TextCommand::kLeft, true);
  Expect(back.Selected(1, 3));
  back.Key(TextCommand::kLeft);
  Expect(back.Editor().Caret() == 1);
  Expect(!back.Editor().Selection().has_value());

  Rig forward("abcd", 1);
  SelectTwoForward(forward);
  forward.Key(TextCommand::kRight);
  Expect(forward.Editor().Caret() == 3);
  Expect(!forward.Editor().Selection().has_value());
}

void TestWordAndEdgeMovesCollapseASelectionTheSameWay() {
  Rig rig("foo bar", 3);
  rig.Key(TextCommand::kRight, true);
  rig.Key(TextCommand::kRight, true);
  Expect(rig.Selected(3, 5));
  rig.Key(TextCommand::kWordRight);
  Expect(rig.Editor().Caret() == 5);
  rig.Key(TextCommand::kLeft, true);
  rig.Key(TextCommand::kLeft, true);
  rig.Key(TextCommand::kLineStart);
  Expect(rig.Editor().Caret() == 3);
  Expect(!rig.Editor().Selection().has_value());
}

void TestBackspaceAndDeleteRemoveOneGraphemeOrTheSelection() {
  Rig rig("abc");
  rig.Key(TextCommand::kBackspace);
  Expect(rig.Text() == "ab");
  Expect(rig.Editor().Caret() == 2);
  rig.Key(TextCommand::kLineStart);
  rig.Key(TextCommand::kDelete);
  Expect(rig.Text() == "b");
  Expect(rig.Editor().Caret() == 0);
  // At the ends, nothing changes.
  rig.Key(TextCommand::kBackspace);
  Expect(rig.Text() == "b");
  rig.Key(TextCommand::kLineEnd);
  rig.Key(TextCommand::kDelete);
  Expect(rig.Text() == "b");
}

void TestADeletionOfAGraphemeRemovesAllItsCodePoints() {
  Rig rig("ae\xCC\x81");
  rig.Key(TextCommand::kBackspace);
  Expect(rig.Text() == "a");
  Rig forward("e\xCC\x81z", 0);
  forward.Key(TextCommand::kDelete);
  Expect(forward.Text() == "z");
}

void TestADeletionWithASelectionRemovesTheSelectionAndClearsIt() {
  Rig rig("abcd", 3);
  rig.Key(TextCommand::kLeft, true);
  rig.Key(TextCommand::kLeft, true);
  rig.Key(TextCommand::kBackspace);
  Expect(rig.Text() == "ad");
  Expect(rig.Editor().Caret() == 1);
  Expect(!rig.Editor().Selection().has_value());
  Rig forward("abcd", 1);
  SelectTwoForward(forward);
  forward.Key(TextCommand::kDelete);
  Expect(forward.Text() == "ad");
  Expect(forward.Editor().Caret() == 1);
}

void TestAltBackspaceAndAltDeleteRemoveToTheWordEdge() {
  Rig rig("foo bar");
  rig.Key(TextCommand::kWordBackspace);
  Expect(rig.Text() == "foo ");
  rig.Key(TextCommand::kWordBackspace);
  Expect(rig.Text().empty());
  Rig forward("foo bar", 4);
  forward.Key(TextCommand::kWordDelete);
  Expect(forward.Text() == "foo ");
  Rig inside("foo bar", 5);
  inside.Key(TextCommand::kWordBackspace);
  Expect(inside.Text() == "foo ar");
  Expect(inside.Editor().Caret() == 4);
  Rig middle("foo bar", 5);
  middle.Key(TextCommand::kWordDelete);
  Expect(middle.Text() == "foo b");
}

void TestAltDeletionsPassNonWordSegmentsAndPreferASelection() {
  Rig rig("foo, bar", 5);
  rig.Key(TextCommand::kWordBackspace);
  Expect(rig.Text() == "bar");
  Rig selected("foo bar", 7);
  selected.Key(TextCommand::kLeft, true);
  selected.Key(TextCommand::kWordBackspace);
  Expect(selected.Text() == "foo ba");
}

void TestTheTextKeysMoveToTheEndsOfTheText() {
  Rig rig("ab cd", 2);
  rig.Key(TextCommand::kTextStart);
  Expect(rig.Editor().Caret() == 0);
  rig.Key(TextCommand::kTextEnd);
  Expect(rig.Editor().Caret() == 5);
  rig.Key(TextCommand::kLineStart, true);
  Expect(rig.Selected(0, 5));
}

void TestTheAreaKeysDoNothingInAField() {
  Rig rig("abc", 1);
  for (const TextCommand key : {TextCommand::kUp, TextCommand::kDown,
                                TextCommand::kPageUp, TextCommand::kPageDown}) {
    rig.Key(key);
    Expect(rig.Editor().Caret() == 1);
    Expect(!rig.Editor().Selection().has_value());
  }
  Expect(rig.Text() == "abc");
}

void TestUndoRestoresTheTextTheCaretAndTheSelection() {
  Rig rig("abcd", 1);
  rig.Key(TextCommand::kRight, true);
  rig.Key(TextCommand::kRight, true);
  Expect(rig.Selected(1, 3));
  rig.Key(TextCommand::kBackspace);
  Expect(rig.Text() == "ad");
  rig.Key(TextCommand::kUndo);
  Expect(rig.Text() == "abcd");
  Expect(rig.Editor().Anchor() == 1 && rig.Editor().Caret() == 3);
  rig.Key(TextCommand::kRedo);
  Expect(rig.Text() == "ad");
  Expect(rig.Editor().Caret() == 1 && !rig.Editor().Selection().has_value());
}

void TestUndoAndRedoGiveTheNewTextSoTheAppIsToldOfEach() {
  Rig rig("abc");
  Expect(rig.Insert("d"));
  Expect(rig.Key(TextCommand::kUndo) == "abc");
  Expect(rig.Key(TextCommand::kRedo) == "abcd");
}

void TestWithNothingToUndoOrRedoTheKeyDoesNothing() {
  Rig rig("abc");
  Expect(!rig.Key(TextCommand::kUndo).has_value());
  Expect(!rig.Key(TextCommand::kRedo).has_value());
  Expect(rig.Editor().Caret() == 3);
}

void TestTypingInARowIsOneStepUntilAPauseOrAnotherKey() {
  Rig rig("");
  Expect(rig.Insert("a"));
  rig.SetTime(100 * kMs);
  Expect(rig.Insert("b"));
  rig.SetTime(200 * kMs);
  Expect(rig.Insert("c"));
  rig.SetTime(2 * kSecond);
  Expect(rig.Insert("d"));
  rig.Key(TextCommand::kLeft);
  Expect(rig.Insert("e"));
  Expect(rig.Text() == "abced");
  rig.Key(TextCommand::kUndo);
  Expect(rig.Text() == "abcd");
  rig.Key(TextCommand::kUndo);
  Expect(rig.Text() == "abc");
  rig.Key(TextCommand::kUndo);
  Expect(rig.Text().empty());
}

void TestAPressBreaksTheTypingStep() {
  Rig rig("");
  Expect(rig.Insert("a"));
  rig.Press(10);
  Expect(rig.Insert("b"));
  rig.Key(TextCommand::kUndo);
  Expect(rig.Text() == "a");
}

void TestANewEditDropsTheRedo() {
  Rig rig("abc");
  rig.Key(TextCommand::kBackspace);
  rig.Key(TextCommand::kUndo);
  Expect(rig.Text() == "abc");
  Expect(rig.Insert("x"));
  rig.Key(TextCommand::kRedo);
  Expect(rig.Text() == "abcx");
}

void TestAHundredUndoStepsAreKept() {
  Rig rig(std::string(150, 'a'));
  for (int i = 0; i < 150; ++i) {
    rig.Key(TextCommand::kBackspace);
  }
  Expect(rig.Text().empty());
  for (int i = 0; i < 120; ++i) {
    rig.Key(TextCommand::kUndo);
  }
  Expect(rig.Text().size() == 100);
}

void TestATextSetByTheAppClearsTheUndoSteps() {
  Rig rig("abc");
  rig.Key(TextCommand::kBackspace);
  rig.Editor().TextChanged(rig.View());
  rig.Key(TextCommand::kUndo);
  Expect(rig.Text() == "ab");
}

void TestSelectPutsTheCaretAndAnchorWhereTheModelHasThemOnBoundaries() {
  Rig rig("a\xC3\xA9z", 0);
  rig.Editor().Select(1, 3, rig.View());
  Expect(rig.Editor().Caret() == 1);
  Expect(rig.Editor().Anchor() == 3);
  // Byte 2 is inside the two-byte letter: the editor snaps before it.
  rig.Editor().Select(2, 2, rig.View());
  Expect(rig.Editor().Caret() == 1);
  Expect(rig.Editor().Anchor() == 1);
}

void TestSelectAllSelectsTheWholeTextAndChangesNothing() {
  Rig rig("abc", 1);
  rig.Key(TextCommand::kSelectAll);
  Expect(rig.Text() == "abc");
  Expect(rig.Selected(0, 3));
  Expect(rig.Editor().Anchor() == 0);
  Expect(rig.Editor().Caret() == 3);
}

void TestTypedTextIsInsertedAtTheCaretAndReplacesTheSelection() {
  Rig rig("ab", 1);
  Expect(rig.Insert("X"));
  Expect(rig.Text() == "aXb");
  Expect(rig.Editor().Caret() == 2);
  Expect(!rig.Editor().Selection().has_value());
  rig.Key(TextCommand::kLeft, true);
  rig.Key(TextCommand::kLeft, true);
  rig.Key(TextCommand::kLeft, true);
  Expect(rig.Selected(0, 2));
  Expect(rig.Insert("é"));
  Expect(rig.Text() == "éb");
  Expect(rig.Editor().Caret() == 2);
  Expect(!rig.Editor().Selection().has_value());
}

void TestTextThatIsNotPrintableIsRefused() {
  Rig rig("ab");
  Expect(!rig.Insert(""));
  Expect(!rig.Insert("\n"));
  Expect(!rig.Insert("a\tb"));
  Expect(!rig.Insert("\x7f"));
  Expect(!rig.Insert("\xC2\x85"));
  // Not well-formed UTF-8: a lone continuation byte and an overlong form.
  Expect(!rig.Insert("\x80"));
  Expect(!rig.Insert("\xC0\xAF"));
  Expect(rig.Text() == "ab");
}

void TestTextPastMaxLengthCodePointsIsRefusedAndTheLimitCountsCodePoints() {
  Rig rig("éé");
  Expect(rig.Insert("é", 3));
  Expect(rig.Text() == "ééé");
  Expect(!rig.Insert("a", 3));
  Expect(rig.Text() == "ééé");
  // A selection that is replaced leaves room.
  rig.Key(TextCommand::kLeft, true);
  Expect(rig.Insert("ab", 4));
  Expect(rig.Text() == "ééab");
}

void TestTextPastAThousandAndTwentyFourBytesIsRefused() {
  Rig rig(std::string(1023, 'a'));
  Expect(!rig.Insert("é", 2000));
  Expect(rig.Text().size() == 1023);
  Expect(rig.Insert("b", 2000));
  Expect(rig.Text().size() == 1024);
  Expect(!rig.Insert("d", 2000));
}

void TestACaretOffAGraphemeBoundaryOfTheTextIsMovedBeforeIt() {
  // The caret was inside the grapheme "e" and its accent.
  Rig rig("e\xCC\x81x", 1);
  rig.Key(TextCommand::kRight);
  Expect(rig.Editor().Caret() == 3);
  Rig past("ab", 9);
  past.Key(TextCommand::kLeft);
  Expect(past.Editor().Caret() == 1);
}

void TestTypedTextThatJoinsTheGraphemeAfterItLeavesTheCaretOnABoundary() {
  // An "a" typed before an accent joins it, so the caret cannot stay after it.
  Rig rig("\xCC\x81", 0);
  Expect(rig.Insert("a"));
  Expect(rig.Text() == "a\xCC\x81");
  Expect(rig.Editor().Caret() == 0);
}

void TestSettleKeepsACaretThatIsStillOnABoundaryAndClampsOneThatIsNot() {
  Rig rig("abcd", 3);
  rig.Editor().Settle({"ab", rig.View().layout, 1});
  Expect(rig.Editor().Caret() == 2);
}

void TestANewTextFromTheAppPutsTheCaretAtItsEndAndClearsTheSelection() {
  Rig rig("abcd", 3);
  rig.Key(TextCommand::kLeft, true);
  Expect(rig.Selected(2, 3));
  const Rig next("xyz");
  rig.Editor().TextChanged(next.View());
  Expect(rig.Editor().Caret() == 3);
  Expect(!rig.Editor().Selection().has_value());
}

void TestAPressPutsTheCaretAtTheBoundaryNearestThePointer() {
  Rig rig("abcd", 0);
  rig.Press(26);
  Expect(rig.Editor().Caret() == 3);
  Expect(!rig.Editor().Selection().has_value());
  rig.Press(2, false, 1000 * kMs);
  Expect(rig.Editor().Caret() == 0);
  rig.Press(400, false, 2000 * kMs);
  Expect(rig.Editor().Caret() == 4);
}

void TestAPressWithShiftExtendsTheSelectionToTheNearestBoundary() {
  Rig rig("abcd", 1);
  rig.Press(40, true);
  Expect(rig.Selected(1, 4));
  Expect(rig.Editor().Anchor() == 1);
  rig.Press(0, true, 1000 * kMs);
  Expect(rig.Selected(0, 1));
}

void TestAPressWithoutShiftClearsASelection() {
  Rig rig("abcd", 3);
  rig.Key(TextCommand::kLineStart, true);
  Expect(rig.Selected(0, 3));
  rig.Press(21);
  Expect(!rig.Editor().Selection().has_value());
  Expect(rig.Editor().Caret() == 2);
}

void TestDraggingSelectsFromThePressToTheNearestBoundary() {
  Rig rig("abcd", 0);
  rig.Press(12);
  rig.Drag(38);
  Expect(rig.Selected(1, 4));
  rig.Drag(0);
  Expect(rig.Selected(0, 1));
  Expect(rig.Editor().Anchor() == 1);
  rig.Drag(12);
  Expect(!rig.Editor().Selection().has_value());
}

void TestASecondPressWithinHalfASecondAndFourUnitsSelectsTheWordUnderIt() {
  // "foo" is at x 0 to 30, a space to 40, "bar" to 70.
  Rig rig("foo bar", 0);
  rig.Press(45, false, 100 * kMs);
  rig.Press(47, false, 100 * kMs + 500 * kMs);
  Expect(rig.Selected(4, 7));
  Expect(rig.Editor().Anchor() == 4);
  Expect(rig.Editor().Caret() == 7);
}

void TestASecondPressOnTheLeftOfAWordAndOnTheRightHalfOfALetterBothFindIt() {
  Rig rig("foo bar", 0);
  rig.Press(28, false, 0);
  rig.Press(28, false, 10 * kMs);
  Expect(rig.Selected(0, 3));
}

void TestASecondPressOnNonWordSegmentsSelectsThatSegment() {
  Rig rig("foo bar", 0);
  rig.Press(35, false, 0);
  rig.Press(35, false, 10 * kMs);
  Expect(rig.Selected(3, 4));
}

void TestASecondPressTooLateTooFarOrWithShiftIsAnotherSinglePress() {
  Rig late("foo bar", 0);
  late.Press(45, false, 0);
  late.Press(45, false, 500 * kMs + 1);
  Expect(!late.Editor().Selection().has_value());

  Rig far("foo bar", 0);
  far.Press(45, false, 0);
  far.Press(45 + 4 + 1, false, 10 * kMs);
  Expect(!far.Editor().Selection().has_value());

  Rig shifted("foo bar", 0);
  shifted.Press(45, false, 0);
  shifted.Press(45, true, 10 * kMs);
  Expect(!shifted.Selected(4, 7));
}

void TestAThirdQuickPressIsASinglePressAgain() {
  Rig rig("foo bar", 0);
  rig.Press(45, false, 0);
  rig.Press(45, false, 10 * kMs);
  Expect(rig.Selected(4, 7));
  rig.Press(45, false, 20 * kMs);
  Expect(!rig.Editor().Selection().has_value());
}

void TestARightToLeftGraphemesCaretStopIsItsVisualEdge() {
  // Two Hebrew letters read right to left: the caret after the first, in
  // logical order, is on the left of it.
  Rig rig("\xD7\x90\xD7\x91", 0);
  rig.Key(TextCommand::kRight);
  Expect(rig.Editor().Caret() == 2);
  rig.Key(TextCommand::kRight);
  Expect(rig.Editor().Caret() == 4);
  rig.Key(TextCommand::kLeft);
  Expect(rig.Editor().Caret() == 2);
}

void TestTheScrollMovesTheLeastThatKeepsTheCaretInsideTheBox() {
  // Ten letters of 10 pixels in a box of 50.
  Rig rig("abcdefghij", 0);
  Expect(rig.Editor().Scroll(rig.View(), 50) == 0);
  rig.Key(TextCommand::kLineEnd);
  Expect(rig.Editor().Scroll(rig.View(), 50) == 50);
  // Left of the box: the caret's x is the new scroll.
  rig.Key(TextCommand::kLineStart);
  rig.Key(TextCommand::kRight);
  rig.Key(TextCommand::kRight);
  Expect(rig.Editor().Scroll(rig.View(), 50) == 20);
  // Inside the box: no change.
  rig.Key(TextCommand::kRight);
  rig.Key(TextCommand::kRight);
  Expect(rig.Editor().Scroll(rig.View(), 50) == 20);
  rig.Key(TextCommand::kRight);
  rig.Key(TextCommand::kRight);
  Expect(rig.Editor().Scroll(rig.View(), 50) == 20);
  rig.Key(TextCommand::kRight);
  Expect(rig.Editor().Scroll(rig.View(), 50) == 20);
  rig.Key(TextCommand::kRight);
  Expect(rig.Editor().Scroll(rig.View(), 50) == 30);
}

void TestTheScrollNeverLeavesAGapWhenTheTextShrinksOrFits() {
  Rig rig("abcdefghij");
  Expect(rig.Editor().Scroll(rig.View(), 50) == 50);
  for (int i = 0; i < 6; ++i) {
    rig.Key(TextCommand::kBackspace);
  }
  Expect(rig.Text() == "abcd");
  Expect(rig.Editor().Scroll(rig.View(), 50) == 0);
  Expect(rig.Editor().Scroll(rig.View(), 500) == 0);
}

void TestPrintableTextAndCodePointsFollowDisplayCoresRule() {
  Expect(solibre::display::IsPrintable("a"));
  Expect(solibre::display::IsPrintable("é€😀"));
  Expect(!solibre::display::IsPrintable(""));
  Expect(!solibre::display::IsPrintable("\x1f"));
  Expect(!solibre::display::IsPrintable("\xC2\x9F"));
  Expect(solibre::display::IsPrintable("\xC2\xA0"));
  Expect(solibre::display::CodePoints("é€😀") == 3);
  Expect(solibre::display::CodePoints("abc") == 3);
}

// Covers: toolkit-demo R28: shown 500 ms, hidden 500 ms, in turn, starting
// shown when the field takes the focus.
void TestTheCaretIsShownFirstThenBlinksEvery500Milliseconds() {
  FieldEditor editor;
  editor.TakeFocus(3 * kSecond);
  Expect(editor.CaretShown(3 * kSecond, true));
  Expect(editor.CaretShown(3 * kSecond + 499 * kMs, true));
  Expect(!editor.CaretShown(3 * kSecond + 500 * kMs, true));
  Expect(!editor.CaretShown(3 * kSecond + 999 * kMs, true));
  Expect(editor.CaretShown(4 * kSecond, true));
  Expect(!editor.CaretShown(4 * kSecond + 500 * kMs, true));
  // Taking the focus again starts it shown again.
  editor.TakeFocus(4 * kSecond + 600 * kMs);
  Expect(editor.CaretShown(4 * kSecond + 600 * kMs, true));
  Expect(!editor.CaretShown(5 * kSecond + 100 * kMs, true));
}

// Covers: toolkit-demo R28, spike-1 bug-reviewer 21: no caret in a window
// without keyboard focus, and no deadline.
void TestThereIsNoCaretAndNoDeadlineInAWindowWithoutKeyboardFocus() {
  FieldEditor editor;
  editor.TakeFocus(0);
  Expect(!editor.CaretShown(0, false));
  Expect(!editor.CaretShown(20 * kSecond, false));
  Expect(!editor.NextBlink(0, false).has_value());
}

// Covers: toolkit-demo R28, R46: the deadline is the next change.
void TestTheNextBlinkIsTheNextTimeTheCaretChanges() {
  FieldEditor editor;
  editor.TakeFocus(1 * kSecond);
  Expect(editor.NextBlink(1 * kSecond, true) == 1 * kSecond + 500 * kMs);
  Expect(editor.NextBlink(1 * kSecond + 499 * kMs, true) ==
         1 * kSecond + 500 * kMs);
  Expect(editor.NextBlink(1 * kSecond + 500 * kMs, true) == 2 * kSecond);
  Expect(editor.NextBlink(1 * kSecond + 700 * kMs, true) == 2 * kSecond);
}

// Covers: toolkit-demo R28, R46: 10 seconds after the later of the last
// event and the focus the caret stays shown, and nothing blinks.
void TestTheCaretStaysShownForGoodTenSecondsAfterTheLastEvent() {
  FieldEditor editor;
  editor.TakeFocus(0);
  editor.Touch(7 * kSecond + 700 * kMs);
  // At 17.7 s the phase is hidden, yet the caret is shown for good.
  Expect(!editor.CaretShown(17 * kSecond + 690 * kMs, true));
  Expect(editor.CaretShown(17 * kSecond + 700 * kMs, true));
  Expect(editor.CaretShown(40 * kSecond + 700 * kMs, true));
  // The deadline stops at that moment, and there is none after it.
  Expect(editor.NextBlink(17 * kSecond + 200 * kMs, true) ==
         17 * kSecond + 500 * kMs);
  Expect(editor.NextBlink(17 * kSecond + 500 * kMs, true) ==
         17 * kSecond + 700 * kMs);
  Expect(!editor.NextBlink(17 * kSecond + 700 * kMs, true).has_value());
  Expect(!editor.NextBlink(60 * kSecond, true).has_value());
}

// Covers: toolkit-demo R28: the next event after that makes it blink again,
// for another 10 seconds.
void TestAnEventAfterTheCaretSettledMakesItBlinkAgain() {
  FieldEditor editor;
  editor.TakeFocus(0);
  editor.Touch(20 * kSecond + 600 * kMs);
  Expect(!editor.CaretShown(20 * kSecond + 600 * kMs, true));
  Expect(editor.NextBlink(20 * kSecond + 600 * kMs, true) == 21 * kSecond);
  Expect(!editor.CaretShown(30 * kSecond + 500 * kMs, true));
  Expect(editor.CaretShown(30 * kSecond + 600 * kMs, true));
  Expect(!editor.NextBlink(30 * kSecond + 600 * kMs, true).has_value());
}

// Covers: toolkit-demo R28: taking the focus is an event too.
void TestTakingTheFocusLaterRestartsTheTenSeconds() {
  FieldEditor editor;
  editor.TakeFocus(0);
  editor.TakeFocus(15 * kSecond);
  Expect(!editor.CaretShown(24 * kSecond + 700 * kMs, true));
  Expect(editor.NextBlink(24 * kSecond + 700 * kMs, true) == 25 * kSecond);
  Expect(editor.CaretShown(25 * kSecond, true));
  Expect(!editor.NextBlink(25 * kSecond, true).has_value());
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestAFieldsEditorStartsWithTheCaretAtTheEndAndNothingSelected();
  TestLeftAndRightMoveOneGraphemeAndStopAtTheEnds();
  TestAGraphemeOfSeveralCodePointsIsOneStep();
  TestHomeAndEndGoToTheStartAndTheEnd();
  TestWordMovesPassTheSegmentsThatAreNotWords();
  TestAWordMoveFromInsideAWordGoesToThatWordsEdge();
  TestShiftExtendsTheSelectionFromWhereItBeganInBothDirections();
  TestAMoveWithoutShiftCollapsesASelectionToItsStartOrItsEnd();
  TestWordAndEdgeMovesCollapseASelectionTheSameWay();
  TestBackspaceAndDeleteRemoveOneGraphemeOrTheSelection();
  TestADeletionOfAGraphemeRemovesAllItsCodePoints();
  TestADeletionWithASelectionRemovesTheSelectionAndClearsIt();
  TestAltBackspaceAndAltDeleteRemoveToTheWordEdge();
  TestAltDeletionsPassNonWordSegmentsAndPreferASelection();
  TestTheTextKeysMoveToTheEndsOfTheText();
  TestTheAreaKeysDoNothingInAField();
  TestUndoRestoresTheTextTheCaretAndTheSelection();
  TestUndoAndRedoGiveTheNewTextSoTheAppIsToldOfEach();
  TestWithNothingToUndoOrRedoTheKeyDoesNothing();
  TestTypingInARowIsOneStepUntilAPauseOrAnotherKey();
  TestAPressBreaksTheTypingStep();
  TestANewEditDropsTheRedo();
  TestAHundredUndoStepsAreKept();
  TestATextSetByTheAppClearsTheUndoSteps();
  TestSelectPutsTheCaretAndAnchorWhereTheModelHasThemOnBoundaries();
  TestSelectAllSelectsTheWholeTextAndChangesNothing();
  TestTypedTextIsInsertedAtTheCaretAndReplacesTheSelection();
  TestTextThatIsNotPrintableIsRefused();
  TestTextPastMaxLengthCodePointsIsRefusedAndTheLimitCountsCodePoints();
  TestTextPastAThousandAndTwentyFourBytesIsRefused();
  TestACaretOffAGraphemeBoundaryOfTheTextIsMovedBeforeIt();
  TestTypedTextThatJoinsTheGraphemeAfterItLeavesTheCaretOnABoundary();
  TestSettleKeepsACaretThatIsStillOnABoundaryAndClampsOneThatIsNot();
  TestANewTextFromTheAppPutsTheCaretAtItsEndAndClearsTheSelection();
  TestAPressPutsTheCaretAtTheBoundaryNearestThePointer();
  TestAPressWithShiftExtendsTheSelectionToTheNearestBoundary();
  TestAPressWithoutShiftClearsASelection();
  TestDraggingSelectsFromThePressToTheNearestBoundary();
  TestASecondPressWithinHalfASecondAndFourUnitsSelectsTheWordUnderIt();
  TestASecondPressOnTheLeftOfAWordAndOnTheRightHalfOfALetterBothFindIt();
  TestASecondPressOnNonWordSegmentsSelectsThatSegment();
  TestASecondPressTooLateTooFarOrWithShiftIsAnotherSinglePress();
  TestAThirdQuickPressIsASinglePressAgain();
  TestARightToLeftGraphemesCaretStopIsItsVisualEdge();
  TestTheScrollMovesTheLeastThatKeepsTheCaretInsideTheBox();
  TestTheScrollNeverLeavesAGapWhenTheTextShrinksOrFits();
  TestPrintableTextAndCodePointsFollowDisplayCoresRule();
  TestTheCaretIsShownFirstThenBlinksEvery500Milliseconds();
  TestThereIsNoCaretAndNoDeadlineInAWindowWithoutKeyboardFocus();
  TestTheNextBlinkIsTheNextTimeTheCaretChanges();
  TestTheCaretStaysShownForGoodTenSecondsAfterTheLastEvent();
  TestAnEventAfterTheCaretSettledMakesItBlinkAgain();
  TestTakingTheFocusLaterRestartsTheTenSeconds();
  return check_status();
}
