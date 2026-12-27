// Covers: text-editor R5, R8, R9, R39; toolkit-parts R51
//
// A text area's editor: typed text, Enter and Tab, the Text keys and Area keys
// over the area's real lines, the horizontal place Up and Down keep, page
// moves, a selection collapsing or moving from its start or end, undo and
// redo of rope slices with typing merged, and an edit the memory can't hold
// changing nothing.
#include "scene/area_editor.h"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "../../../../../../tests/support/check.h"
#include "../../../../../../tests/support/cxx/expect.h"
#include "../../drawing/fixtures.h"
#include "rule_unicode.h"
#include "scene/area_layout.h"
#include "scene/area_layout_lines.h"
#include "scene/text_keys.h"
#include "scene/text_layout.h"
#include "scene/text_rope.h"
#include "scene/undo_history.h"

// The numbers are the fake shaper's: 10 pixels for each code point and a line
// of 16, so that 100 pixels hold 10 code points, and the cases' texts.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

// jscpd:ignore-start (each test names the symbols it uses)
using solibre::display::AreaChange;
using solibre::display::AreaEditor;
using solibre::display::AreaLayout;
using solibre::display::AreaLayoutLines;
using solibre::display::TextCommand;
using solibre::display::TextLayouter;
using solibre::display::TextStepEvent;
using solibre::display::TextStepKind;
using solibre::display::scene::DefaultRopeAllocator;
using solibre::display::scene::RopeAllocator;
using solibre::display::scene::TextRope;
using solibre::display::testing::FakeShaper;
using solibre::display::testing::kSampleBodyId;
using solibre::display::testing::RuleUnicode;
using solibre::testing::Expect;
// jscpd:ignore-end

constexpr std::int64_t kMs = 1000;
constexpr std::int64_t kSecond = 1000 * kMs;

using Range = std::pair<std::size_t, std::size_t>;

// An allocator that gives memory until it is told it has none.
class SometimesFailing final : public RopeAllocator {
 public:
  [[nodiscard]] void *Allocate(std::size_t bytes) override {
    return failing ? nullptr : DefaultRopeAllocator().Allocate(bytes);
  }
  void Deallocate(void *memory, std::size_t bytes) override {
    DefaultRopeAllocator().Deallocate(memory, bytes);
  }

  // NOLINTNEXTLINE(misc-non-private-member-variables-in-classes)
  bool failing = false;
};

std::string Contents(const TextRope &rope) {
  std::string text;
  rope.ForEachChunk(0, rope.Size(),
                    [&text](std::string_view piece) { text.append(piece); });
  return text;
}

// The change an edit made, a failed check for none.
AreaChange Made(const std::optional<AreaChange> &change) {
  Expect(change.has_value());
  return change.value_or(AreaChange{});
}

// An area's text, its layout over the fakes (100 pixels wide) and its editor,
// the owner's part played as the worker's scene does: an edit is applied to
// the rope and told to the layout.
class Rig {
 public:
  explicit Rig(std::string_view text,
               RopeAllocator &allocator = DefaultRopeAllocator())
      : layouter_(shaper_, unicode_, 1),
        area_(layouter_, unicode_, kSampleBodyId, 100),
        editor_(allocator) {
    auto made = TextRope::FromBytes(text);
    Expect(made.has_value());
    rope_ = made.value_or(TextRope());
    editor_.Select(0, 0);
    // Every line is laid out, as the shown ones are, so that the places are
    // measured, not estimated.
    (void)area_.LinesIn(rope_, 0, 1e9);
  }

  [[nodiscard]] AreaEditor &Editor() { return editor_; }
  [[nodiscard]] std::string Text() const { return Contents(rope_); }
  [[nodiscard]] std::size_t Caret() const { return editor_.Caret(); }
  void At(std::size_t caret) { editor_.Select(caret, caret); }
  void Select(std::size_t anchor, std::size_t caret) {
    editor_.Select(anchor, caret);
  }
  [[nodiscard]] bool Selected(std::size_t first, std::size_t last) const {
    return editor_.Selection() == Range(first, last);
  }
  void SetTime(std::int64_t microseconds) { clock_ = microseconds; }

  std::optional<AreaChange> Key(TextCommand key, bool shift = false,
                                double page = 48) {
    AreaLayoutLines lines(area_, rope_);
    return Applied(editor_.Key(key, shift, clock_, rope_, lines, page));
  }

  std::optional<AreaChange> UndoSerial(std::uint32_t serial, bool redo) {
    return Applied(editor_.UndoSerial(serial, redo, rope_));
  }

  std::optional<AreaChange> Insert(std::string_view typed) {
    return Applied(editor_.Insert(typed, clock_, rope_));
  }

  void Press(double x, double y, bool shift = false, std::int64_t time = 0) {
    AreaLayoutLines lines(area_, rope_);
    editor_.PressAt({x, y}, shift, time, 1, lines);
  }

  void Drag(double x, double y, std::int64_t now = 0, double top = kViewTop,
            double height = kViewHeight) {
    AreaLayoutLines lines(area_, rope_);
    editor_.DragTo({x, y}, top, height, now, lines);
  }

  std::optional<double> AutoScroll(std::int64_t now, double top = kViewTop) {
    AreaLayoutLines lines(area_, rope_);
    return editor_.AutoScroll(now, top, kViewHeight, lines);
  }

  std::optional<double> Reveal(double offset, double view_height) {
    AreaLayoutLines lines(area_, rope_);
    return editor_.Reveal(offset, view_height, lines);
  }

  // The area shows three lines, the fourth to the sixth.
  static constexpr double kViewTop = 48;
  static constexpr double kViewHeight = 48;

 private:
  std::optional<AreaChange> Applied(std::optional<AreaChange> change) {
    if (change) {
      rope_ = change->text;
      (void)area_.Edited(rope_, change->start, change->end,
                         change->inserted.Size(), 0);
    }
    return change;
  }

  FakeShaper shaper_;
  RuleUnicode unicode_;
  TextLayouter layouter_;
  AreaLayout area_;
  AreaEditor editor_;
  TextRope rope_;
  std::int64_t clock_ = 0;
};

// Presses the key, and checks that the caret is then at `caret`.
void ExpectCaretAfterKey(Rig &rig, TextCommand key, std::size_t caret) {
  (void)rig.Key(key);
  Expect(rig.Caret() == caret);
}

// Whether the key made no edit.
bool IsIgnored(Rig &rig, TextCommand key) { return !rig.Key(key).has_value(); }

void TestTypedTextIsInsertedAtTheCaretAndTheCaretGoesAfterIt() {
  Rig rig("abc");
  rig.At(3);
  const AreaChange change = Made(rig.Insert("d"));
  Expect(change.start == 3 && change.end == 3);
  Expect(Contents(change.inserted) == "d");
  Expect(rig.Text() == "abcd");
  Expect(rig.Caret() == 4 && !rig.Editor().Selection().has_value());
  Expect(rig.Insert("\xC3\xA9").has_value());
  Expect(rig.Text() == "abcd\xC3\xA9" && rig.Caret() == 6);
}

void TestTypedTextReplacesTheSelection() {
  Rig rig("abcd");
  rig.Select(3, 1);
  const AreaChange change = Made(rig.Insert("X"));
  Expect(change.start == 1 && change.end == 3);
  Expect(rig.Text() == "aXd");
  Expect(rig.Caret() == 2 && !rig.Editor().Selection().has_value());
}

void TestEnterAndTabAreTextInsertedLikeAnyOther() {
  Rig rig("ab");
  rig.At(1);
  Expect(rig.Insert("\n").has_value());
  Expect(rig.Insert("\t").has_value());
  Expect(rig.Text() == "a\n\tb" && rig.Caret() == 3);
}

void TestNothingTypedChangesNothing() {
  Rig rig("ab");
  Expect(!rig.Insert("").has_value());
  Expect(rig.Text() == "ab");
}

void TestBackspaceAndDeleteRemoveAGraphemeOrTheSelection() {
  Rig rig("abc");
  rig.At(2);
  AreaChange change = Made(rig.Key(TextCommand::kBackspace));
  Expect(change.start == 1 && change.end == 2 && change.inserted.Size() == 0);
  Expect(rig.Text() == "ac" && rig.Caret() == 1);
  Expect(rig.Key(TextCommand::kDelete).has_value());
  Expect(rig.Text() == "a" && rig.Caret() == 1);
  Expect(!rig.Key(TextCommand::kDelete).has_value());
  rig.At(0);
  Expect(!rig.Key(TextCommand::kBackspace).has_value());
  Rig selected("abcd");
  selected.Select(1, 3);
  change = Made(selected.Key(TextCommand::kDelete));
  Expect(change.start == 1 && change.end == 3);
  Expect(selected.Text() == "ad" && selected.Caret() == 1);
}

void TestADeletionOfAGraphemeRemovesAllItsCodePoints() {
  Rig rig("e\xCC\x81x");
  rig.At(3);
  Expect(rig.Key(TextCommand::kBackspace).has_value());
  Expect(rig.Text() == "x");
  Rig forward("e\xCC\x81x");
  forward.At(0);
  Expect(forward.Key(TextCommand::kDelete).has_value());
  Expect(forward.Text() == "x");
}

void TestDeletionsCrossLineBreaks() {
  Rig back("ab\ncd");
  back.At(3);
  Expect(back.Key(TextCommand::kBackspace).has_value());
  Expect(back.Text() == "abcd" && back.Caret() == 2);
  Rig forward("ab\ncd");
  forward.At(2);
  Expect(forward.Key(TextCommand::kDelete).has_value());
  Expect(forward.Text() == "abcd");
}

void TestWordDeletionsGoToTheWordsEdges() {
  Rig back("foo bar");
  back.At(7);
  Expect(back.Key(TextCommand::kWordBackspace).has_value());
  Expect(back.Text() == "foo ");
  Expect(back.Key(TextCommand::kWordBackspace).has_value());
  Expect(back.Text().empty());
  Rig forward("foo bar");
  forward.At(4);
  Expect(forward.Key(TextCommand::kWordDelete).has_value());
  Expect(forward.Text() == "foo ");
  Rig selected("foo bar");
  selected.Select(5, 7);
  Expect(selected.Key(TextCommand::kWordBackspace).has_value());
  Expect(selected.Text() == "foo b");
}

void TestWordDeletionsPassAParagraphBreak() {
  Rig back("foo\nbar");
  back.At(4);
  Expect(back.Key(TextCommand::kWordBackspace).has_value());
  Expect(back.Text() == "bar");
  Rig forward("foo\nbar");
  forward.At(3);
  Expect(forward.Key(TextCommand::kWordDelete).has_value());
  Expect(forward.Text() == "foo");
}

void TestLeftAndRightMoveByGraphemesAndWordsAndStopAtTheEnds() {
  Rig rig("foo bar");
  rig.At(5);
  Expect(!rig.Key(TextCommand::kLeft).has_value());
  Expect(rig.Caret() == 4);
  ExpectCaretAfterKey(rig, TextCommand::kRight, 5);
  ExpectCaretAfterKey(rig, TextCommand::kWordLeft, 4);
  ExpectCaretAfterKey(rig, TextCommand::kWordRight, 7);
  ExpectCaretAfterKey(rig, TextCommand::kRight, 7);
  rig.At(0);
  ExpectCaretAfterKey(rig, TextCommand::kLeft, 0);
}

void TestShiftExtendsTheSelectionFromWhereItBegan() {
  Rig rig("abcdef");
  rig.At(3);
  (void)rig.Key(TextCommand::kRight, true);
  (void)rig.Key(TextCommand::kRight, true);
  Expect(rig.Selected(3, 5) && rig.Caret() == 5);
  (void)rig.Key(TextCommand::kLeft, true);
  (void)rig.Key(TextCommand::kLeft, true);
  (void)rig.Key(TextCommand::kLeft, true);
  Expect(rig.Selected(2, 3) && rig.Caret() == 2);
}

void TestAMoveWithoutShiftCollapsesASelectionToItsStartOrEnd() {
  Rig rig("abcdef");
  rig.Select(4, 1);
  (void)rig.Key(TextCommand::kLeft);
  Expect(rig.Caret() == 1 && !rig.Editor().Selection().has_value());
  rig.Select(1, 4);
  ExpectCaretAfterKey(rig, TextCommand::kLeft, 1);
  rig.Select(1, 4);
  (void)rig.Key(TextCommand::kRight);
  Expect(rig.Caret() == 4 && !rig.Editor().Selection().has_value());
  rig.Select(4, 1);
  ExpectCaretAfterKey(rig, TextCommand::kWordRight, 4);
}

void TestHomeAndEndGoToTheEndsOfTheVisualLine() {
  Rig rig("aaaa bbbb cccc");
  rig.At(12);
  ExpectCaretAfterKey(rig, TextCommand::kLineStart, 10);
  ExpectCaretAfterKey(rig, TextCommand::kLineEnd, 14);
  rig.At(5);
  ExpectCaretAfterKey(rig, TextCommand::kLineEnd, 9);
  ExpectCaretAfterKey(rig, TextCommand::kLineStart, 0);
  (void)rig.Key(TextCommand::kLineEnd, true);
  Expect(rig.Selected(0, 9));
}

void TestSuperUpAndDownGoToTheEndsOfTheText() {
  Rig rig("ab\ncd\nef");
  rig.At(4);
  ExpectCaretAfterKey(rig, TextCommand::kTextStart, 0);
  (void)rig.Key(TextCommand::kTextEnd, true);
  Expect(rig.Selected(0, 8));
}

void TestSelectAllSelectsTheWholeTextAndChangesNothing() {
  Rig rig("ab\ncd");
  rig.At(1);
  Expect(!rig.Key(TextCommand::kSelectAll).has_value());
  Expect(rig.Selected(0, 5) && rig.Caret() == 5);
  Expect(rig.Text() == "ab\ncd");
}

// "abcdef", "ab" and "abcdef": 10 pixels a code point.
constexpr std::string_view kThreeLines = "abcdef\nab\nabcdef";

void TestUpAndDownKeepTheHorizontalPlaceFromTheMoveBefore() {
  Rig rig(kThreeLines);
  rig.At(5);
  ExpectCaretAfterKey(rig, TextCommand::kDown, 9);
  ExpectCaretAfterKey(rig, TextCommand::kDown, 15);
  ExpectCaretAfterKey(rig, TextCommand::kUp, 9);
  ExpectCaretAfterKey(rig, TextCommand::kUp, 5);
}

void TestAnotherKeyEndsTheHorizontalPlace() {
  Rig rig(kThreeLines);
  rig.At(5);
  ExpectCaretAfterKey(rig, TextCommand::kDown, 9);
  ExpectCaretAfterKey(rig, TextCommand::kLeft, 8);
  ExpectCaretAfterKey(rig, TextCommand::kDown, 11);
}

void TestUpOnTheFirstLineGoesToTheStartAndDownOnTheLastToTheEnd() {
  Rig rig(kThreeLines);
  rig.At(3);
  ExpectCaretAfterKey(rig, TextCommand::kUp, 0);
  rig.At(12);
  ExpectCaretAfterKey(rig, TextCommand::kDown, 16);
  (void)rig.Key(TextCommand::kUp, true);
  Expect(rig.Selected(9, 16) && rig.Caret() == 9);
}

void TestWithASelectionAndNoShiftUpMovesFromItsStartAndDownFromItsEnd() {
  Rig rig(kThreeLines);
  rig.Select(12, 8);
  (void)rig.Key(TextCommand::kUp);
  // From byte 8, the second grapheme of "ab", at x 10.
  Expect(rig.Caret() == 1 && !rig.Editor().Selection().has_value());
  rig.Select(8, 12);
  ExpectCaretAfterKey(rig, TextCommand::kUp, 1);
  rig.Select(0, 8);
  (void)rig.Key(TextCommand::kDown);
  // From byte 8, x 10, one line down: "abcdef" at x 10.
  Expect(rig.Caret() == 11 && !rig.Editor().Selection().has_value());
}

void TestShiftWithUpAndDownMovesTheCaretFromWhereItIs() {
  Rig rig(kThreeLines);
  rig.Select(5, 8);
  (void)rig.Key(TextCommand::kDown, true);
  Expect(rig.Caret() == 11 && rig.Selected(5, 11));
  (void)rig.Key(TextCommand::kUp, true);
  (void)rig.Key(TextCommand::kUp, true);
  Expect(rig.Caret() == 1 && rig.Selected(1, 5));
}

// Ten one line paragraphs: "l0" to "l9", 3 bytes each.
constexpr std::string_view kTen = "l0\nl1\nl2\nl3\nl4\nl5\nl6\nl7\nl8\nl9";

void TestAPageMovesByTheHeightAsUpAndDownDo() {
  Rig rig(kTen);
  rig.At(15);
  (void)rig.Key(TextCommand::kPageDown, false, 48);
  Expect(rig.Caret() == 24);
  (void)rig.Key(TextCommand::kPageUp, false, 48);
  Expect(rig.Caret() == 15);
  (void)rig.Key(TextCommand::kPageUp, false, 48);
  Expect(rig.Caret() == 6);
}

void TestAPageBeyondTheTextGoesToItsStartOrEnd() {
  Rig rig(kTen);
  rig.At(3);
  (void)rig.Key(TextCommand::kPageUp, false, 48);
  Expect(rig.Caret() == 0);
  rig.At(24);
  (void)rig.Key(TextCommand::kPageDown, false, 48);
  Expect(rig.Caret() == 29);
  (void)rig.Key(TextCommand::kPageUp, true, 48);
  // The horizontal place, 0, is kept from the page before.
  Expect(rig.Selected(18, 29) && rig.Caret() == 18);
}

void TestPageMovesFromTheSelectionsStartAndEndAndKeepTheHorizontalPlace() {
  Rig rig(kTen);
  rig.Select(15, 10);
  (void)rig.Key(TextCommand::kPageUp, false, 48);
  Expect(rig.Caret() == 1);
  rig.Select(6, 12);
  (void)rig.Key(TextCommand::kPageDown, false, 48);
  Expect(rig.Caret() == 21);
}

void TestUndoRestoresTheTextTheCaretAndTheSelection() {
  Rig rig("abcd");
  rig.Select(1, 3);
  Expect(rig.Key(TextCommand::kBackspace).has_value());
  Expect(rig.Text() == "ad");
  const AreaChange undone = Made(rig.Key(TextCommand::kUndo));
  Expect(undone.start == 1 && undone.end == 1);
  Expect(Contents(undone.inserted) == "bc");
  Expect(rig.Text() == "abcd");
  Expect(rig.Caret() == 3 && rig.Selected(1, 3));
  const AreaChange redone = Made(rig.Key(TextCommand::kRedo));
  Expect(redone.start == 1 && redone.end == 3);
  Expect(redone.inserted.Size() == 0);
  Expect(rig.Text() == "ad" && rig.Caret() == 1);
}

void TestWithNothingToUndoOrRedoTheKeyDoesNothing() {
  Rig rig("abc");
  Expect(IsIgnored(rig, TextCommand::kUndo));
  Expect(IsIgnored(rig, TextCommand::kRedo));
  Expect(rig.Text() == "abc");
}

void TestTypingInARowIsOneStepUntilAPauseOrAnotherKey() {
  Rig rig("");
  Expect(rig.Insert("a").has_value());
  rig.SetTime(100 * kMs);
  Expect(rig.Insert("b").has_value());
  rig.SetTime(200 * kMs);
  Expect(rig.Insert("c").has_value());
  rig.SetTime(2 * kSecond);
  Expect(rig.Insert("d").has_value());
  (void)rig.Key(TextCommand::kLeft);
  Expect(rig.Insert("e").has_value());
  Expect(rig.Text() == "abced");
  (void)rig.Key(TextCommand::kUndo);
  Expect(rig.Text() == "abcd");
  (void)rig.Key(TextCommand::kUndo);
  Expect(rig.Text() == "abc");
  (void)rig.Key(TextCommand::kUndo);
  Expect(rig.Text().empty());
}

void TestEnterEndsAStepOfTyping() {
  Rig rig("");
  Expect(rig.Insert("a").has_value());
  Expect(rig.Insert("\n").has_value());
  Expect(rig.Insert("b").has_value());
  Expect(rig.Insert("c").has_value());
  (void)rig.Key(TextCommand::kUndo);
  Expect(rig.Text() == "a\n");
  (void)rig.Key(TextCommand::kUndo);
  Expect(rig.Text() == "a");
}

void TestAPauseOfASecondEndsAStepAndOneOf999MillisecondsDoesNot() {
  Rig rig("");
  Expect(rig.Insert("a").has_value());
  rig.SetTime(999 * kMs);
  Expect(rig.Insert("b").has_value());
  rig.SetTime(999 * kMs + kSecond);
  Expect(rig.Insert("c").has_value());
  (void)rig.Key(TextCommand::kUndo);
  Expect(rig.Text() == "ab");
  (void)rig.Key(TextCommand::kUndo);
  Expect(rig.Text().empty());
}

void TestANewEditDropsTheRedo() {
  Rig rig("abc");
  rig.At(3);
  (void)rig.Key(TextCommand::kBackspace);
  (void)rig.Key(TextCommand::kUndo);
  Expect(rig.Insert("x").has_value());
  Expect(!rig.Key(TextCommand::kRedo).has_value());
  Expect(rig.Text() == "abcx");
}

void TestAHundredStepsAreKept() {
  Rig many(std::string(150, 'a'));
  many.At(150);
  for (int i = 0; i < 150; ++i) {
    (void)many.Key(TextCommand::kBackspace);
  }
  for (int i = 0; i < 130; ++i) {
    (void)many.Key(TextCommand::kUndo);
  }
  Expect(many.Text().size() == 100);
}

void TestATextSetByTheAppPutsTheCaretAtTheStartAndForgetsTheSteps() {
  Rig rig("abc");
  rig.At(3);
  (void)rig.Key(TextCommand::kBackspace);
  rig.Editor().TextSet();
  Expect(rig.Caret() == 0 && !rig.Editor().Selection().has_value());
  Expect(!rig.Key(TextCommand::kUndo).has_value());
}

void TestAnEditTheMemoryCantHoldChangesNothing() {
  SometimesFailing allocator;
  Rig rig("abcd", allocator);
  rig.At(2);
  allocator.failing = true;
  Expect(!rig.Insert("x").has_value());
  Expect(!rig.Key(TextCommand::kBackspace).has_value());
  Expect(rig.Text() == "abcd" && rig.Caret() == 2);
  allocator.failing = false;
  Expect(rig.Insert("x").has_value());
  Expect(rig.Text() == "abxcd");
  // An undo that can't be held leaves the step to try again.
  allocator.failing = true;
  Expect(!rig.Key(TextCommand::kUndo).has_value());
  Expect(rig.Text() == "abxcd" && rig.Caret() == 3);
  allocator.failing = false;
  Expect(rig.Key(TextCommand::kUndo).has_value());
  Expect(rig.Text() == "abcd" && rig.Caret() == 2);
}

// "foo bar" and "baz": 10 pixels a code point; the first line is y 0 to 16.
constexpr std::string_view kWords = "foo bar\nbaz";

void TestAPressPutsTheCaretAtTheNearestBoundary() {
  Rig rig(kWords);
  rig.Press(24, 5);
  Expect(rig.Caret() == 2 && !rig.Editor().Selection().has_value());
  rig.Press(26, 5, false, kSecond);
  Expect(rig.Caret() == 3);
  rig.Press(4, 20, false, 2 * kSecond);
  Expect(rig.Caret() == 8);
}

void TestAPressWithShiftExtendsTheSelectionToTheNearestBoundary() {
  Rig rig(kWords);
  rig.Press(24, 5);
  rig.Press(54, 5, true, kSecond);
  Expect(rig.Selected(2, 5) && rig.Caret() == 5);
  rig.Press(4, 5, true, 2 * kSecond);
  Expect(rig.Selected(0, 2) && rig.Caret() == 0);
}

void TestASecondPressSelectsTheSegmentUnderItAWordOrNot() {
  Rig rig(kWords);
  rig.Press(55, 5, false, 0);
  rig.Press(55, 5, false, 100 * kMs);
  Expect(rig.Selected(4, 7) && rig.Caret() == 7);
  Rig blank(kWords);
  blank.Press(35, 5, false, 0);
  blank.Press(35, 5, false, 100 * kMs);
  Expect(blank.Selected(3, 4));
}

void TestAThirdPressSelectsTheParagraphWithItsLineBreak() {
  Rig rig(kWords);
  rig.Press(55, 5, false, 0);
  rig.Press(55, 5, false, 100 * kMs);
  rig.Press(55, 5, false, 200 * kMs);
  Expect(rig.Selected(0, 8) && rig.Caret() == 8);
  rig.Press(55, 5, false, 300 * kMs);
  Expect(rig.Selected(0, 8));
  Rig last(kWords);
  last.Press(15, 20, false, 0);
  last.Press(15, 20, false, 100 * kMs);
  last.Press(15, 20, false, 200 * kMs);
  Expect(last.Selected(8, 11));
}

void TestAPressTooLateOrTooFarCountsOneAgain() {
  Rig late(kWords);
  late.Press(55, 5, false, 0);
  late.Press(55, 5, false, 501 * kMs);
  Expect(late.Caret() == 5 && !late.Editor().Selection().has_value());
  Rig far(kWords);
  far.Press(55, 5, false, 0);
  far.Press(61, 5, false, 100 * kMs);
  Expect(!far.Editor().Selection().has_value());
  Rig other_line(kWords);
  other_line.Press(5, 5, false, 0);
  other_line.Press(5, 20, false, 100 * kMs);
  Expect(!other_line.Editor().Selection().has_value());
}

void TestAPressWithShiftIsASinglePressWhateverItsCount() {
  Rig rig(kWords);
  rig.Press(55, 5, false, 0);
  rig.Press(56, 5, true, 100 * kMs);
  Expect(rig.Selected(5, 6) && rig.Caret() == 6);
}

void TestDraggingSelectsFromThePressToTheNearestBoundary() {
  Rig rig(kWords);
  rig.Press(24, 5);
  rig.Drag(64, 5, 0, 0, 48);
  Expect(rig.Selected(2, 6) && rig.Caret() == 6);
  rig.Drag(-100, 5, 0, 0, 48);
  Expect(rig.Selected(0, 2) && rig.Caret() == 0);
  rig.Drag(40, 20, 0, 0, 48);
  Expect(rig.Selected(2, 11) && rig.Caret() == 11);
}

// Ten one line paragraphs again, three of them shown (y 48 to 96).
void TestHoldingAboveTheShownLinesScrollsALineEvery50Milliseconds() {
  Rig rig(kTen);
  rig.Press(0, 72, false, 0);
  Expect(rig.Caret() == 12);
  rig.Drag(0, 10, 1000 * kMs);
  Expect(rig.Caret() == 9);
  Expect(rig.Editor().NextDeadline() == 1050 * kMs);
  Expect(!rig.AutoScroll(1049 * kMs).has_value());
  Expect(rig.AutoScroll(1050 * kMs) == -16);
  Expect(rig.Caret() == 6);
  Expect(rig.Editor().NextDeadline() == 1100 * kMs);
  Expect(rig.Selected(6, 12));
  Expect(!rig.AutoScroll(1099 * kMs, 32).has_value());
  // The area has scrolled a line, so its first shown line is one higher.
  Expect(rig.AutoScroll(1100 * kMs, 32) == -16);
  Expect(rig.Caret() == 3);
}

void TestHoldingBelowTheShownLinesScrollsDown() {
  Rig rig(kTen);
  rig.Press(0, 72, false, 0);
  rig.Drag(0, 200, 1000 * kMs);
  Expect(rig.Caret() == 15);
  Expect(rig.AutoScroll(1050 * kMs) == 16);
  Expect(rig.Caret() == 18);
  Expect(rig.Selected(12, 18));
}

void TestMovingBackInsideOrReleasingStopsTheScroll() {
  Rig rig(kTen);
  rig.Press(0, 72, false, 0);
  rig.Drag(0, 10, 1000 * kMs);
  Expect(rig.Editor().NextDeadline().has_value());
  rig.Drag(0, 60, 1010 * kMs);
  Expect(!rig.Editor().NextDeadline().has_value());
  Expect(!rig.AutoScroll(2000 * kMs).has_value());
  rig.Drag(0, 10, 1020 * kMs);
  rig.Editor().Release();
  Expect(!rig.Editor().NextDeadline().has_value());
  Expect(!rig.AutoScroll(2000 * kMs).has_value());
  const std::size_t caret = rig.Caret();
  rig.Drag(0, 200, 3000 * kMs);
  Expect(rig.Caret() == caret);
}

void TestEnteringAndLeavingTheShownLinesTimesTheScrollFromTheMoveOut() {
  Rig rig(kTen);
  rig.Press(0, 72, false, 0);
  rig.Drag(0, 10, 1000 * kMs);
  rig.Drag(0, 5, 1030 * kMs);
  Expect(rig.Editor().NextDeadline() == 1050 * kMs);
}

// Whether a scroll is `expected`, give or take what estimates add up to.
bool Scrolls(const std::optional<double> &scroll, double expected) {
  return scroll.has_value() && std::abs(*scroll - expected) < 1e-6;
}

void TestRevealScrollsTheLeastToShowTheCaretsWholeLine() {
  Rig rig(kTen);
  rig.At(15);
  Expect(Scrolls(rig.Reveal(0, 48), 48));
  Expect(rig.Reveal(48, 48) == std::nullopt);
  Expect(Scrolls(rig.Reveal(40, 48), 48));
  rig.At(3);
  Expect(Scrolls(rig.Reveal(32, 48), 16));
  Expect(!rig.Reveal(0, 48).has_value());
  rig.At(27);
  Expect(Scrolls(rig.Reveal(0, 100), 60));
}

void TestTheCaretBlinksAsAFieldsDoes() {
  Rig rig("a");
  rig.Editor().TakeFocus(2 * kSecond);
  Expect(rig.Editor().CaretShown(2 * kSecond, true));
  Expect(!rig.Editor().CaretShown(2 * kSecond + 500 * kMs, true));
  Expect(!rig.Editor().CaretShown(2 * kSecond, false));
  Expect(rig.Editor().NextBlink(2 * kSecond, true) == 2 * kSecond + 500 * kMs);
  rig.Editor().Touch(3 * kSecond);
  Expect(rig.Editor().CaretShown(13 * kSecond, true));
  Expect(!rig.Editor().NextBlink(13 * kSecond, true).has_value());
}

// Covers: toolkit-parts R51: a joined area reports each step, undoes the
// step the app names and none other, and reports a text set as cleared.
void TestAJoinedAreaReportsItsStepsAndUndoesTheOneNamed() {
  Rig rig("");
  rig.Editor().JoinUndo(true);
  (void)rig.Insert("a");
  (void)rig.Insert("b");
  const auto steps = rig.Editor().TakeEvents();
  Expect(steps.size() == 2);
  Expect(steps.at(0) == TextStepEvent{TextStepKind::kAdded, 1});
  Expect(steps.at(1) == TextStepEvent{TextStepKind::kMerged, 1});
  Expect(!rig.UndoSerial(9, false).has_value());
  Expect(rig.Text() == "ab");
  Expect(rig.UndoSerial(1, false).has_value());
  Expect(rig.Text().empty());
  Expect(rig.UndoSerial(1, true).has_value());
  Expect(rig.Text() == "ab");
  const auto after = rig.Editor().TakeEvents();
  Expect(after.size() == 3);
  Expect(after.at(0) == TextStepEvent{TextStepKind::kStale, 9});
  Expect(after.at(1) == TextStepEvent{TextStepKind::kUndone, 1});
  Expect(after.at(2) == TextStepEvent{TextStepKind::kRedone, 1});
  rig.Editor().TextSet();
  const auto cleared = rig.Editor().TakeEvents();
  Expect(cleared.size() == 1);
  Expect(cleared.at(0) == TextStepEvent{TextStepKind::kCleared, 0});
}

// Covers: toolkit-parts R51: an area kept out reports nothing.
void TestAnAreaKeptOutReportsNothing() {
  Rig rig("");
  (void)rig.Insert("a");
  Expect(rig.Editor().TakeEvents().empty());
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestAJoinedAreaReportsItsStepsAndUndoesTheOneNamed();
  TestAnAreaKeptOutReportsNothing();
  TestTypedTextIsInsertedAtTheCaretAndTheCaretGoesAfterIt();
  TestTypedTextReplacesTheSelection();
  TestEnterAndTabAreTextInsertedLikeAnyOther();
  TestNothingTypedChangesNothing();
  TestBackspaceAndDeleteRemoveAGraphemeOrTheSelection();
  TestADeletionOfAGraphemeRemovesAllItsCodePoints();
  TestDeletionsCrossLineBreaks();
  TestWordDeletionsGoToTheWordsEdges();
  TestWordDeletionsPassAParagraphBreak();
  TestLeftAndRightMoveByGraphemesAndWordsAndStopAtTheEnds();
  TestShiftExtendsTheSelectionFromWhereItBegan();
  TestAMoveWithoutShiftCollapsesASelectionToItsStartOrEnd();
  TestHomeAndEndGoToTheEndsOfTheVisualLine();
  TestSuperUpAndDownGoToTheEndsOfTheText();
  TestSelectAllSelectsTheWholeTextAndChangesNothing();
  TestUpAndDownKeepTheHorizontalPlaceFromTheMoveBefore();
  TestAnotherKeyEndsTheHorizontalPlace();
  TestUpOnTheFirstLineGoesToTheStartAndDownOnTheLastToTheEnd();
  TestWithASelectionAndNoShiftUpMovesFromItsStartAndDownFromItsEnd();
  TestShiftWithUpAndDownMovesTheCaretFromWhereItIs();
  TestAPageMovesByTheHeightAsUpAndDownDo();
  TestAPageBeyondTheTextGoesToItsStartOrEnd();
  TestPageMovesFromTheSelectionsStartAndEndAndKeepTheHorizontalPlace();
  TestUndoRestoresTheTextTheCaretAndTheSelection();
  TestWithNothingToUndoOrRedoTheKeyDoesNothing();
  TestTypingInARowIsOneStepUntilAPauseOrAnotherKey();
  TestEnterEndsAStepOfTyping();
  TestAPauseOfASecondEndsAStepAndOneOf999MillisecondsDoesNot();
  TestANewEditDropsTheRedo();
  TestAHundredStepsAreKept();
  TestATextSetByTheAppPutsTheCaretAtTheStartAndForgetsTheSteps();
  TestAnEditTheMemoryCantHoldChangesNothing();
  TestAPressPutsTheCaretAtTheNearestBoundary();
  TestAPressWithShiftExtendsTheSelectionToTheNearestBoundary();
  TestASecondPressSelectsTheSegmentUnderItAWordOrNot();
  TestAThirdPressSelectsTheParagraphWithItsLineBreak();
  TestAPressTooLateOrTooFarCountsOneAgain();
  TestAPressWithShiftIsASinglePressWhateverItsCount();
  TestDraggingSelectsFromThePressToTheNearestBoundary();
  TestHoldingAboveTheShownLinesScrollsALineEvery50Milliseconds();
  TestHoldingBelowTheShownLinesScrollsDown();
  TestMovingBackInsideOrReleasingStopsTheScroll();
  TestEnteringAndLeavingTheShownLinesTimesTheScrollFromTheMoveOut();
  TestRevealScrollsTheLeastToShowTheCaretsWholeLine();
  TestTheCaretBlinksAsAFieldsDoes();
  return check_status();
}
