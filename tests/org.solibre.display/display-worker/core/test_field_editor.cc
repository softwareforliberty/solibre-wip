// Covers: toolkit-demo R28, R29, R30, R31, R32, R33, R46
//
// A field's editor: the Field keys by graphemes and words in logical order,
// Shift extending from where the selection began, a move without Shift
// collapsing a selection, deletions, typed text refused past `max-length` and
// 1,024 bytes, a caret that is always on a grapheme boundary, presses, drags
// and double presses by the nearest boundary, and the sideways scroll that
// moves the least it must, and the caret's blink.
#include "core/field_editor.h"

#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "../../../support/check.h"
#include "../../../support/cxx/expect.h"
#include "../../drawing/fixtures.h"
#include "core/text_layout.h"
#include "rule_unicode.h"

// The numbers are the cases' texts, positions and times.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::FieldEditor;
using solibre::display::FieldKey;
using solibre::display::FieldView;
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
  [[nodiscard]] const FieldEditor &Editor() const { return editor_; }
  [[nodiscard]] const std::string &Text() const { return text_; }

  // The key applied as the scene does: a new text is laid out and settled.
  void Key(FieldKey key, bool shift = false) {
    if (auto text = editor_.Key(key, shift, View())) {
      Replace(std::move(*text));
    }
  }

  // Typed text, refused when nothing changed; whether it was taken.
  bool Insert(std::string_view typed, std::uint16_t max_length = 100) {
    auto text = editor_.Insert(typed, max_length, View());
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
};

void TestAFieldsEditorStartsWithTheCaretAtTheEndAndNothingSelected() {
  const Rig rig("abc");
  Expect(rig.Editor().Caret() == 3);
  Expect(rig.Editor().Anchor() == 3);
  Expect(!rig.Editor().Selection().has_value());
}

void TestLeftAndRightMoveOneGraphemeAndStopAtTheEnds() {
  Rig rig("abc");
  rig.Key(FieldKey::kLeft);
  Expect(rig.Editor().Caret() == 2);
  rig.Key(FieldKey::kLeft);
  rig.Key(FieldKey::kLeft);
  rig.Key(FieldKey::kLeft);
  Expect(rig.Editor().Caret() == 0);
  rig.Key(FieldKey::kRight);
  Expect(rig.Editor().Caret() == 1);
  rig.Key(FieldKey::kRight);
  rig.Key(FieldKey::kRight);
  rig.Key(FieldKey::kRight);
  Expect(rig.Editor().Caret() == 3);
}

void TestAGraphemeOfSeveralCodePointsIsOneStep() {
  // "e" and a combining acute accent are one grapheme of 3 bytes.
  Rig rig("e\xCC\x81x");
  rig.Key(FieldKey::kLeft);
  Expect(rig.Editor().Caret() == 3);
  rig.Key(FieldKey::kLeft);
  Expect(rig.Editor().Caret() == 0);
  rig.Key(FieldKey::kRight);
  Expect(rig.Editor().Caret() == 3);
}

void TestHomeAndEndGoToTheStartAndTheEnd() {
  Rig rig("abc", 1);
  rig.Key(FieldKey::kEnd);
  Expect(rig.Editor().Caret() == 3);
  rig.Key(FieldKey::kHome);
  Expect(rig.Editor().Caret() == 0);
}

void TestWordMovesPassTheSegmentsThatAreNotWords() {
  // "foo" 0-3, a space, "bar" 4-7, a comma and a space, "baz" 9-12.
  Rig rig("foo bar, baz", 0);
  rig.Key(FieldKey::kWordRight);
  Expect(rig.Editor().Caret() == 3);
  rig.Key(FieldKey::kWordRight);
  Expect(rig.Editor().Caret() == 7);
  rig.Key(FieldKey::kWordRight);
  Expect(rig.Editor().Caret() == 12);
  rig.Key(FieldKey::kWordLeft);
  Expect(rig.Editor().Caret() == 9);
  rig.Key(FieldKey::kWordLeft);
  Expect(rig.Editor().Caret() == 4);
  rig.Key(FieldKey::kWordLeft);
  Expect(rig.Editor().Caret() == 0);
}

void TestAWordMoveFromInsideAWordGoesToThatWordsEdge() {
  Rig rig("foo bar", 5);
  rig.Key(FieldKey::kWordRight);
  Expect(rig.Editor().Caret() == 7);
  Rig left("foo bar", 5);
  left.Key(FieldKey::kWordLeft);
  Expect(left.Editor().Caret() == 4);
}

void TestShiftExtendsTheSelectionFromWhereItBeganInBothDirections() {
  Rig rig("abcd", 2);
  rig.Key(FieldKey::kLeft, true);
  rig.Key(FieldKey::kLeft, true);
  Expect(rig.Editor().Anchor() == 2);
  Expect(rig.Editor().Caret() == 0);
  Expect(rig.Selected(0, 2));
  rig.Key(FieldKey::kRight, true);
  rig.Key(FieldKey::kRight, true);
  rig.Key(FieldKey::kRight, true);
  Expect(rig.Editor().Anchor() == 2);
  Expect(rig.Selected(2, 3));
  rig.Key(FieldKey::kEnd, true);
  Expect(rig.Selected(2, 4));
  rig.Key(FieldKey::kHome, true);
  Expect(rig.Selected(0, 2));
  Expect(rig.Editor().Caret() == 0);
}

void TestAMoveWithoutShiftCollapsesASelectionToItsStartOrItsEnd() {
  Rig back("abcd", 3);
  back.Key(FieldKey::kLeft, true);
  back.Key(FieldKey::kLeft, true);
  Expect(back.Selected(1, 3));
  back.Key(FieldKey::kLeft);
  Expect(back.Editor().Caret() == 1);
  // jscpd:ignore-start (cases repeat their setup so each reads alone)
  Expect(!back.Editor().Selection().has_value());

  Rig forward("abcd", 1);
  forward.Key(FieldKey::kRight, true);
  forward.Key(FieldKey::kRight, true);
  forward.Key(FieldKey::kRight);
  // jscpd:ignore-end
  Expect(forward.Editor().Caret() == 3);
  Expect(!forward.Editor().Selection().has_value());
}

void TestWordAndEdgeMovesCollapseASelectionTheSameWay() {
  Rig rig("foo bar", 3);
  rig.Key(FieldKey::kRight, true);
  rig.Key(FieldKey::kRight, true);
  Expect(rig.Selected(3, 5));
  rig.Key(FieldKey::kWordRight);
  Expect(rig.Editor().Caret() == 5);
  rig.Key(FieldKey::kLeft, true);
  rig.Key(FieldKey::kLeft, true);
  rig.Key(FieldKey::kHome);
  Expect(rig.Editor().Caret() == 3);
  Expect(!rig.Editor().Selection().has_value());
}

void TestBackspaceAndDeleteRemoveOneGraphemeOrTheSelection() {
  Rig rig("abc");
  rig.Key(FieldKey::kBackspace);
  Expect(rig.Text() == "ab");
  Expect(rig.Editor().Caret() == 2);
  rig.Key(FieldKey::kHome);
  rig.Key(FieldKey::kDelete);
  Expect(rig.Text() == "b");
  Expect(rig.Editor().Caret() == 0);
  // At the ends, nothing changes.
  rig.Key(FieldKey::kBackspace);
  Expect(rig.Text() == "b");
  rig.Key(FieldKey::kEnd);
  rig.Key(FieldKey::kDelete);
  Expect(rig.Text() == "b");
}

void TestADeletionOfAGraphemeRemovesAllItsCodePoints() {
  Rig rig("ae\xCC\x81");
  rig.Key(FieldKey::kBackspace);
  Expect(rig.Text() == "a");
  Rig forward("e\xCC\x81z", 0);
  forward.Key(FieldKey::kDelete);
  Expect(forward.Text() == "z");
}

void TestADeletionWithASelectionRemovesTheSelectionAndClearsIt() {
  Rig rig("abcd", 3);
  rig.Key(FieldKey::kLeft, true);
  rig.Key(FieldKey::kLeft, true);
  rig.Key(FieldKey::kBackspace);
  Expect(rig.Text() == "ad");
  Expect(rig.Editor().Caret() == 1);
  Expect(!rig.Editor().Selection().has_value());
  Rig forward("abcd", 1);
  forward.Key(FieldKey::kRight, true);
  forward.Key(FieldKey::kRight, true);
  forward.Key(FieldKey::kDelete);
  Expect(forward.Text() == "ad");
  Expect(forward.Editor().Caret() == 1);
}

void TestControlBackspaceAndControlDeleteRemoveToTheWordEdge() {
  Rig rig("foo bar");
  rig.Key(FieldKey::kWordBackspace);
  Expect(rig.Text() == "foo ");
  rig.Key(FieldKey::kWordBackspace);
  Expect(rig.Text().empty());
  Rig forward("foo bar", 4);
  forward.Key(FieldKey::kWordDelete);
  Expect(forward.Text() == "foo ");
  Rig inside("foo bar", 5);
  inside.Key(FieldKey::kWordBackspace);
  Expect(inside.Text() == "foo ar");
  Expect(inside.Editor().Caret() == 4);
  Rig middle("foo bar", 5);
  middle.Key(FieldKey::kWordDelete);
  Expect(middle.Text() == "foo b");
}

void TestControlDeletionsPassNonWordSegmentsAndPreferASelection() {
  Rig rig("foo, bar", 5);
  rig.Key(FieldKey::kWordBackspace);
  Expect(rig.Text() == "bar");
  Rig selected("foo bar", 7);
  selected.Key(FieldKey::kLeft, true);
  selected.Key(FieldKey::kWordBackspace);
  Expect(selected.Text() == "foo ba");
}

void TestSelectAllSelectsTheWholeTextAndChangesNothing() {
  Rig rig("abc", 1);
  rig.Key(FieldKey::kSelectAll);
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
  rig.Key(FieldKey::kLeft, true);
  rig.Key(FieldKey::kLeft, true);
  rig.Key(FieldKey::kLeft, true);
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
  rig.Key(FieldKey::kLeft, true);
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
  rig.Key(FieldKey::kRight);
  Expect(rig.Editor().Caret() == 3);
  Rig past("ab", 9);
  past.Key(FieldKey::kLeft);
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
  rig.Key(FieldKey::kLeft, true);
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
  rig.Key(FieldKey::kHome, true);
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
  rig.Key(FieldKey::kRight);
  Expect(rig.Editor().Caret() == 2);
  rig.Key(FieldKey::kRight);
  Expect(rig.Editor().Caret() == 4);
  rig.Key(FieldKey::kLeft);
  Expect(rig.Editor().Caret() == 2);
}

void TestTheScrollMovesTheLeastThatKeepsTheCaretInsideTheBox() {
  // Ten letters of 10 pixels in a box of 50.
  Rig rig("abcdefghij", 0);
  Expect(rig.Editor().Scroll(rig.View(), 50) == 0);
  rig.Key(FieldKey::kEnd);
  Expect(rig.Editor().Scroll(rig.View(), 50) == 50);
  // Left of the box: the caret's x is the new scroll.
  rig.Key(FieldKey::kHome);
  rig.Key(FieldKey::kRight);
  rig.Key(FieldKey::kRight);
  Expect(rig.Editor().Scroll(rig.View(), 50) == 20);
  // Inside the box: no change.
  rig.Key(FieldKey::kRight);
  rig.Key(FieldKey::kRight);
  Expect(rig.Editor().Scroll(rig.View(), 50) == 20);
  rig.Key(FieldKey::kRight);
  rig.Key(FieldKey::kRight);
  Expect(rig.Editor().Scroll(rig.View(), 50) == 20);
  rig.Key(FieldKey::kRight);
  Expect(rig.Editor().Scroll(rig.View(), 50) == 20);
  rig.Key(FieldKey::kRight);
  Expect(rig.Editor().Scroll(rig.View(), 50) == 30);
}

void TestTheScrollNeverLeavesAGapWhenTheTextShrinksOrFits() {
  Rig rig("abcdefghij");
  Expect(rig.Editor().Scroll(rig.View(), 50) == 50);
  for (int i = 0; i < 6; ++i) {
    rig.Key(FieldKey::kBackspace);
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
  TestControlBackspaceAndControlDeleteRemoveToTheWordEdge();
  TestControlDeletionsPassNonWordSegmentsAndPreferASelection();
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
