// Covers: text-editor R6, R45
//
// `AreaLayout` as the lines an editor reads: the boundary nearest a point, a
// byte's caret place and visual line, the line above and below at an x, the
// ends of a visual line, the grapheme, word and paragraph around a byte, and
// moving across line breaks and between the spans of a long paragraph.
#include "scene/area_layout_lines.h"

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "../../../../../../tests/support/check.h"
#include "../../../../../../tests/support/cxx/expect.h"
#include "../../drawing/fixtures.h"
#include "rule_unicode.h"
#include "scene/area_layout.h"
#include "scene/area_lines.h"
#include "scene/text_layout.h"
#include "scene/text_rope.h"

// The numbers are the fake shaper's: 10 pixels for each code point and a line
// of 16, so that 100 pixels hold 10 code points.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

// jscpd:ignore-start (each test names the symbols it uses)
using solibre::display::AreaLayout;
using solibre::display::AreaLayoutLines;
using solibre::display::TextLayouter;
using solibre::display::scene::TextRope;
using solibre::display::testing::FakeShaper;
using solibre::display::testing::kSampleBodyId;
using solibre::display::testing::RuleUnicode;
using solibre::testing::Expect;
// jscpd:ignore-end

using Range = std::pair<std::size_t, std::size_t>;

// A layout over the fakes, 100 pixels wide, and the text it lays.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain value that every case reads.
struct Fixture {
  explicit Fixture(std::string_view text)
      : layouter(shaper, unicode, 1),
        area(layouter, unicode, kSampleBodyId, 100),
        rope(Make(text)),
        lines(area, rope) {}

  static TextRope Make(std::string_view text) {
    const auto made = TextRope::FromBytes(text);
    Expect(made.has_value());
    return made.value_or(TextRope());
  }

  FakeShaper shaper;
  RuleUnicode unicode;
  TextLayouter layouter;
  AreaLayout area;
  TextRope rope;
  AreaLayoutLines lines;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

// Two paragraphs: "aaaa bbbb " and "cccc" are the first's two lines, then "xy".
constexpr std::string_view kText = "aaaa bbbb cccc\nxy";

void TestTheBoundaryNearestAPointIsOnTheLineItIsOn() {
  Fixture f(kText);
  Expect(f.lines.BoundaryAt({.x = 24, .y = 5}) == 2);
  Expect(f.lines.BoundaryAt({.x = 26, .y = 5}) == 3);
  Expect(f.lines.BoundaryAt({.x = 4, .y = 20}) == 10);
  Expect(f.lines.BoundaryAt({.x = 4, .y = 40}) == 15);
  Expect(f.lines.BoundaryAt({.x = 1000, .y = 5}) == 9);
}

void TestAPointAboveOrBelowTheTextIsTheFirstOrLastLines() {
  Fixture f(kText);
  Expect(f.lines.BoundaryAt({.x = -5, .y = -50}) == 0);
  Expect(f.lines.BoundaryAt({.x = 1000, .y = 1000}) == 17);
  Expect(f.lines.BoundaryAt({.x = 0, .y = 1000}) == 15);
}

void TestTheGraphemeUnderAPointIsTheOneItsExtentHolds() {
  Fixture f(kText);
  Expect(f.lines.GraphemeAt({.x = 24, .y = 5}) == 2);
  Expect(f.lines.GraphemeAt({.x = 26, .y = 5}) == 2);
  Expect(f.lines.GraphemeAt({.x = 29.9, .y = 5}) == 2);
  Expect(f.lines.GraphemeAt({.x = 30, .y = 5}) == 3);
  // Past the paragraph's end it is the last grapheme.
  Expect(f.lines.GraphemeAt({.x = 500, .y = 40}) == 16);
}

void TestACaretPlaceIsItsXItsLineAndTheLinesEnds() {
  Fixture f(kText);
  auto place = f.lines.PlaceOf(12);
  Expect(place.x == 20 && place.top == 16 && place.height == 16);
  Expect(place.begin == 10 && place.end == 14);
  place = f.lines.PlaceOf(3);
  Expect(place.x == 30 && place.top == 0);
  Expect(place.begin == 0 && place.end == 9);
  place = f.lines.PlaceOf(10);
  Expect(place.x == 0 && place.top == 16);
  place = f.lines.PlaceOf(17);
  Expect(place.x == 20 && place.top == 32);
  Expect(place.begin == 15 && place.end == 17);
}

void TestAnEmptyTextHasOneEmptyLine() {
  Fixture f("");
  const auto place = f.lines.PlaceOf(0);
  Expect(place.x == 0 && place.top == 0 && place.height == 16);
  Expect(place.begin == 0 && place.end == 0);
  Expect(!f.lines.Above(0, 0).has_value());
  Expect(!f.lines.Below(0, 0).has_value());
  Expect(f.lines.BoundaryAt({.x = 50, .y = 50}) == 0);
}

void TestTheLineAboveAndBelowAreFoundAtTheNearestX() {
  Fixture f(kText);
  Expect(f.lines.Above(12, 20) == 2);
  Expect(f.lines.Below(2, 20) == 12);
  Expect(f.lines.Below(12, 20) == 17);
  Expect(f.lines.Above(17, 20) == 12);
  Expect(f.lines.Above(15, 0) == 10);
  Expect(f.lines.Below(12, 0) == 15);
  Expect(f.lines.Below(12, 1000) == 17);
}

void TestThereIsNoLineAboveTheFirstOrBelowTheLast() {
  Fixture f(kText);
  Expect(!f.lines.Above(2, 20).has_value());
  Expect(!f.lines.Above(0, 0).has_value());
  Expect(!f.lines.Below(16, 20).has_value());
  Expect(!f.lines.Below(17, 20).has_value());
}

void TestABlankLineHasABoundaryToMoveTo() {
  Fixture f("ab\n\ncd");
  Expect(f.lines.Below(1, 10) == 3);
  Expect(f.lines.Below(3, 10) == 5);
  Expect(f.lines.Above(3, 10) == 1);
}

void TestGraphemeBoundariesAreFoundAcrossLineBreaks() {
  Fixture f("ab\ncd");
  Expect(f.lines.After(0) == 1);
  Expect(f.lines.After(2) == 3);
  Expect(f.lines.Before(3) == 2);
  Expect(f.lines.Before(0) == 0);
  Expect(f.lines.After(5) == 5);
  Expect(f.lines.Before(5) == 4);
}

void TestAGraphemeOfSeveralCodePointsIsOneStep() {
  Fixture f("e\xCC\x81x");
  Expect(f.lines.After(0) == 3);
  Expect(f.lines.Before(3) == 0);
  Expect(f.lines.After(3) == 4);
}

void TestWordsArePassedOverAndNonWordSegmentsToo() {
  Fixture f("foo bar\nbaz");
  Expect(f.lines.WordBefore(7) == 4);
  Expect(f.lines.WordBefore(5) == 4);
  Expect(f.lines.WordBefore(4) == 0);
  Expect(f.lines.WordBefore(0) == 0);
  Expect(f.lines.WordAfter(0) == 3);
  Expect(f.lines.WordAfter(3) == 7);
  Expect(f.lines.WordAfter(11) == 11);
}

void TestWordMovesPassParagraphBreaksAndBlankLines() {
  Fixture f("foo bar\nbaz");
  Expect(f.lines.WordBefore(8) == 4);
  Expect(f.lines.WordAfter(7) == 11);
  Fixture breaks("foo\n\n\nbar");
  Expect(breaks.lines.WordBefore(6) == 0);
  Expect(breaks.lines.WordAfter(3) == 9);
  Fixture spaces("foo\n   bar");
  Expect(spaces.lines.WordBefore(7) == 0);
  Expect(spaces.lines.WordAfter(3) == 10);
  Fixture trailing("foo  \n");
  Expect(trailing.lines.WordAfter(3) == 6);
}

// Covers: text-editor R45, R42: a word move passes at most 256 spans, and
// ends at the edge of the last one it passed.
void TestAWordMoveStopsAfterPassing256Spans() {
  const std::string blanks(300, '\n');
  Fixture far("foo" + blanks + "bar");
  Expect(far.lines.WordAfter(3) == 3 + 256);
  Expect(far.lines.WordBefore(303) == 303 - 256);
  const std::string few(100, '\n');
  Fixture near("foo" + few + "bar");
  Expect(near.lines.WordAfter(3) == 106);
  Expect(near.lines.WordBefore(103) == 0);
}

void TestTheSegmentAroundAByteIsAWordOrAnOther() {
  Fixture f("foo bar\nbaz");
  Expect(f.lines.SegmentAt(5) == Range(4, 7));
  Expect(f.lines.SegmentAt(4) == Range(4, 7));
  Expect(f.lines.SegmentAt(3) == Range(3, 4));
  Expect(f.lines.SegmentAt(8) == Range(8, 11));
  Expect(f.lines.SegmentAt(7) == Range(7, 7));
  Expect(f.lines.SegmentAt(11) == Range(11, 11));
}

void TestTheParagraphAroundAByteIncludesItsLineBreak() {
  Fixture f("foo bar\nbaz");
  Expect(f.lines.ParagraphAround(1) == Range(0, 8));
  Expect(f.lines.ParagraphAround(7) == Range(0, 8));
  Expect(f.lines.ParagraphAround(8) == Range(8, 11));
  Expect(f.lines.ParagraphAround(11) == Range(8, 11));
}

void TestTheSizeAndTheContentHeightAreTheTextsAndTheLayouts() {
  Fixture f(kText);
  Expect(f.lines.Size() == 17);
  (void)f.lines.PlaceOf(17);
  Expect(f.lines.ContentHeight() == f.area.ContentHeight(f.rope));
}

void TestOnlyTheSpanOfAByteIsLaidOut() {
  std::string text;
  for (int i = 0; i < 2500; ++i) {
    text += "aaaaaaa ";
  }
  Fixture f(text);
  const auto place = f.lines.PlaceOf(10000);
  Expect(f.area.LaidCount() == 1);
  Expect(place.begin <= 10000 && 10000 <= place.end);
}

void TestTheLineAboveTheFirstOfASpanIsTheLastOfTheSpanBefore() {
  std::string text;
  for (int i = 0; i < 2500; ++i) {
    text += "aaaaaaa ";
  }
  Fixture f(text);
  const auto above = f.lines.Above(8192, 0);
  Expect(above.has_value());
  Expect(above.value_or(0) < 8192 && above.value_or(0) >= 8000);
  const auto below = f.lines.Below(8190, 0);
  Expect(below.has_value());
  Expect(below.value_or(0) >= 8192);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestTheBoundaryNearestAPointIsOnTheLineItIsOn();
  TestAPointAboveOrBelowTheTextIsTheFirstOrLastLines();
  TestTheGraphemeUnderAPointIsTheOneItsExtentHolds();
  TestACaretPlaceIsItsXItsLineAndTheLinesEnds();
  TestAnEmptyTextHasOneEmptyLine();
  TestTheLineAboveAndBelowAreFoundAtTheNearestX();
  TestThereIsNoLineAboveTheFirstOrBelowTheLast();
  TestABlankLineHasABoundaryToMoveTo();
  TestGraphemeBoundariesAreFoundAcrossLineBreaks();
  TestAGraphemeOfSeveralCodePointsIsOneStep();
  TestWordsArePassedOverAndNonWordSegmentsToo();
  TestWordMovesPassParagraphBreaksAndBlankLines();
  TestAWordMoveStopsAfterPassing256Spans();
  TestTheSegmentAroundAByteIsAWordOrAnOther();
  TestTheParagraphAroundAByteIncludesItsLineBreak();
  TestTheSizeAndTheContentHeightAreTheTextsAndTheLayouts();
  TestOnlyTheSpanOfAByteIsLaidOut();
  TestTheLineAboveTheFirstOfASpanIsTheLastOfTheSpanBefore();
  return check_status();
}
