// Covers: text-editor R2, R45
//
// A text area's layout by paragraph: `Breaks() + 1` paragraphs with the last
// possibly empty, wrapped at words; the height of what isn't laid out
// estimated from the rope's size and line breaks, and corrected as paragraphs
// are laid; only the paragraphs shown and the caret's laid out, with at most
// 64 more kept; an edit forgetting the paragraphs it touches and moving the
// rest; and the same bytes laid out and shaped whatever the text's size.
#include "core/area_layout.h"

#include <cmath>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

#include "../../../support/check.h"
#include "../../../support/cxx/expect.h"
#include "../../drawing/fixtures.h"
#include "core/text_layout.h"
#include "rule_unicode.h"
#include "scene/text_rope.h"

// The numbers are the fake shaper's: 10 pixels for each code point and a line
// of 16, so that 100 pixels hold 10 code points.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::AreaLayout;
using solibre::display::AreaShown;
using solibre::display::TextLayouter;
using solibre::display::scene::TextRope;
using solibre::display::testing::FakeShaper;
using solibre::display::testing::kSampleBodyId;
using solibre::display::testing::RuleUnicode;
using solibre::testing::Expect;

// A layout over the fakes, 100 pixels wide.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain value that every case reads.
struct Fixture {
  explicit Fixture(double width = 100)
      : layouter(shaper, unicode, 1),
        area(layouter, unicode, kSampleBodyId, width) {}

  // The bytes handed to the shaper so far.
  [[nodiscard]] std::size_t Shaped() const {
    std::size_t bytes = 0;
    for (const auto &call : shaper.RunCalls()) {
      bytes += call.text.size();
    }
    return bytes;
  }

  FakeShaper shaper;
  RuleUnicode unicode;
  TextLayouter layouter;
  AreaLayout area;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

TextRope Rope(std::string_view text) {
  auto rope = TextRope::FromBytes(text);
  Expect(rope.has_value());
  return rope.value_or(TextRope());
}

bool Near(double a, double b) { return std::abs(a - b) < 1e-6; }

// `count` paragraphs of the same 11 bytes.
std::string Repeated(std::size_t count) {
  std::string text;
  for (std::size_t i = 0; i < count; ++i) {
    text += "abc def gh\n";
  }
  return text;
}

void TestAParagraphIsTheTextBetweenLineBreaksAndTheLastMayBeEmpty() {
  Fixture f;
  const TextRope rope = Rope("ab\ncd\n");
  const AreaShown shown = f.area.LinesIn(rope, 0, 1000);
  Expect(shown.lines.size() == 3);
  Expect(shown.lines.at(0).begin == 0 && shown.lines.at(0).end == 2);
  Expect(shown.lines.at(1).begin == 3 && shown.lines.at(1).end == 5);
  Expect(shown.lines.at(2).begin == 6 && shown.lines.at(2).end == 6);
  Expect(shown.lines.at(0).top == 0);
  Expect(shown.lines.at(1).top == 16);
  Expect(shown.lines.at(2).top == 32);
  Expect(shown.lines.at(2).Line().height == 16);
  Expect(shown.shift == 0);
}

void TestAnEmptyTextIsOneEmptyLine() {
  Fixture f;
  const TextRope rope;
  const AreaShown shown = f.area.LinesIn(rope, 0, 100);
  Expect(shown.lines.size() == 1);
  Expect(shown.lines.at(0).begin == 0 && shown.lines.at(0).end == 0);
  Expect(Near(f.area.ContentHeight(rope), 16));
}

void TestALongParagraphIsWrappedAtWordsInTheAreasWidth() {
  Fixture f;
  const TextRope rope = Rope("aaaa bbbb cccc");
  const AreaShown shown = f.area.LinesIn(rope, 0, 1000);
  Expect(shown.lines.size() == 2);
  Expect(shown.lines.at(0).begin == 0 && shown.lines.at(0).end == 10);
  Expect(shown.lines.at(1).begin == 10 && shown.lines.at(1).end == 14);
  Expect(shown.lines.at(1).top == 16);
  Expect(Near(f.area.ContentHeight(rope), 32));
}

void TestTheHeightIsEstimatedFromTheTextUntilParagraphsAreLaid() {
  Fixture f;
  const TextRope rope = Rope("ab\ncd\nef");
  // Three paragraphs a line each and 6 other bytes at 10 to a line.
  Expect(Near(f.area.ContentHeight(rope), 16 * (3 + 0.6)));
  (void)f.area.LinesIn(rope, 0, 1000);
  Expect(Near(f.area.ContentHeight(rope), 48));
  // A paragraph laid is corrected, the others are still estimated.
  Fixture g;
  (void)g.area.LinesIn(rope, 0, 10);
  Expect(Near(g.area.ContentHeight(rope), 16 + 16 * (2 + 0.4)));
}

void TestOnlyTheParagraphsShownAreLaidOut() {
  Fixture f;
  const TextRope rope = Rope(Repeated(1000));
  const double middle = f.area.ContentHeight(rope) / 2;
  const AreaShown shown = f.area.LinesIn(rope, middle, 40);
  Expect(!shown.lines.empty());
  Expect(shown.lines.front().top <= middle);
  Expect(shown.lines.front().top + 16 > middle);
  Expect(f.area.LaidCount() <= 6);
  // The paragraph is found by its place, whatever it was laid after.
  Expect(shown.lines.front().begin ==
         rope.ParagraphStart(rope.ParagraphOf(shown.lines.front().begin)));
}

void TestTheCaretsParagraphIsLaidOutToo() {
  Fixture f;
  const TextRope rope = Rope(Repeated(100));
  const AreaShown shown = f.area.LinesIn(rope, 0, 10, rope.ParagraphStart(60));
  Expect(shown.lines.size() == 1);
  Expect(f.area.LaidCount() == 2);
}

void TestAtMost64ParagraphsBesidesTheShownAreKept() {
  Fixture f;
  const TextRope rope = Rope(Repeated(300));
  for (std::size_t i = 0; i < 300; ++i) {
    (void)f.area.LinesIn(
        rope, f.area.ContentHeight(rope) * static_cast<double>(i) / 300, 10);
    Expect(f.area.LaidCount() <= 6 + AreaLayout::kExtraKept);
  }
  Expect(f.area.LaidCount() >= AreaLayout::kExtraKept);
}

void TestDroppingParagraphsAboveTheShownTextReportsTheHeightItLost() {
  Fixture f;
  const TextRope rope = Rope(Repeated(200));
  // Each paragraph: 10 code points laid in one line of 16, estimated at
  // 16 * (1 + 10 / 10).
  const double correction = 16 - 16 * (1 + 1.0);
  for (std::size_t i = 0; i < 180; ++i) {
    (void)f.area.LinesIn(
        rope, f.area.ContentHeight(rope) * static_cast<double>(i) / 200, 10);
  }
  const std::size_t before = f.area.LaidCount();
  const AreaShown far =
      f.area.LinesIn(rope, f.area.ContentHeight(rope) * 0.9, 10);
  const std::size_t dropped = before + 1 - f.area.LaidCount();
  Expect(dropped > 0);
  Expect(Near(far.shift, -correction * static_cast<double>(dropped)));
}

void TestAnEditAboveTheOffsetGivesTheHeightChangeAboveIt() {
  Fixture f;
  const TextRope before = Rope("aa\nbb\ncc\ndd\nee");
  (void)f.area.LinesIn(before, 0, 1000);
  const TextRope after = Rope("axa\nbb\ncc\ndd\nee");
  // The paragraph was 16 laid and is 16 * (1 + 3 / 10) estimated.
  Expect(Near(f.area.Edited(after, 1, 1, 1, 32), 16 * 1.3 - 16));
  Expect(f.area.LaidCount() == 4);
}

void TestAnEditAtOrBelowTheOffsetChangesNothingAbove() {
  Fixture f;
  const TextRope before = Rope("aa\nbb\ncc\ndd\nee");
  (void)f.area.LinesIn(before, 0, 1000);
  const TextRope after = Rope("aa\nbb\ncc\nddx\nee");
  Expect(f.area.Edited(after, 11, 11, 1, 32) == 0);
  Expect(f.area.LaidCount() == 4);
}

void TestParagraphsAfterAnEditAreMovedNotLaidAgain() {
  Fixture f;
  const TextRope before = Rope("aa\nbb\ncc\ndd\nee");
  (void)f.area.LinesIn(before, 0, 1000);
  const TextRope after = Rope("axa\nbb\ncc\ndd\nee");
  (void)f.area.Edited(after, 1, 1, 1, 0);
  const std::size_t shaped = f.Shaped();
  const AreaShown shown = f.area.LinesIn(after, 0, 1000);
  Expect(shown.lines.size() == 5);
  Expect(shown.lines.at(1).begin == 4 && shown.lines.at(1).end == 6);
  Expect(shown.lines.at(4).begin == 13);
  // Only the first paragraph, which was forgotten, was laid out again.
  Expect(f.Shaped() - shaped == 3 + 1);
}

void TestJoiningParagraphsForgetsBothAndMovesTheRest() {
  Fixture f;
  const TextRope before = Rope("aa\nbb\ncc\ndd");
  (void)f.area.LinesIn(before, 0, 1000);
  const TextRope after = Rope("aabb\ncc\ndd");
  (void)f.area.Edited(after, 2, 3, 0, 0);
  Expect(f.area.LaidCount() == 2);
  const AreaShown shown = f.area.LinesIn(after, 0, 1000);
  Expect(shown.lines.size() == 3);
  Expect(shown.lines.at(0).begin == 0 && shown.lines.at(0).end == 4);
  Expect(shown.lines.at(1).begin == 5);
}

void TestSplittingAParagraphLaysBothHalvesOnDemand() {
  Fixture f;
  const TextRope before = Rope("aabb\ncc");
  (void)f.area.LinesIn(before, 0, 1000);
  const TextRope after = Rope("aa\nbb\ncc");
  (void)f.area.Edited(after, 2, 2, 1, 0);
  const AreaShown shown = f.area.LinesIn(after, 0, 1000);
  Expect(shown.lines.size() == 3);
  Expect(shown.lines.at(1).begin == 3 && shown.lines.at(1).end == 5);
}

void TestANewTextOrWidthForgetsEverythingLaidOut() {
  Fixture f;
  const TextRope rope = Rope("aa\nbb");
  (void)f.area.LinesIn(rope, 0, 1000);
  Expect(f.area.LaidCount() == 2);
  f.area.SetText(rope);
  Expect(f.area.LaidCount() == 0);
  (void)f.area.LinesIn(rope, 0, 1000);
  f.area.SetWidth(50);
  Expect(f.area.LaidCount() == 0);
  // 5 code points to the line now.
  Expect(Near(f.area.ContentHeight(Rope("aaaaa bbbbb")), 16 * (1 + 11.0 / 5)));
}

// R45: the bytes laid out and shaped for the same paragraphs shown are the
// same in a small text and in a text a hundred times larger.
void TestTheBytesLaidOutDoNotGrowWithTheTextsSize() {
  Fixture small;
  Fixture large;
  const TextRope little = Rope(Repeated(100));
  const TextRope big = Rope(Repeated(10000));
  for (const double part : {0.0, 20.0, 40.0}) {
    const std::size_t small_before = small.Shaped();
    const std::size_t large_before = large.Shaped();
    const AreaShown a = small.area.LinesIn(little, 32 * part, 40);
    const AreaShown b = large.area.LinesIn(big, 32 * part, 40);
    Expect(a.lines.size() == b.lines.size());
    Expect(small.Shaped() - small_before == large.Shaped() - large_before);
    Expect(small.Shaped() - small_before > 0);
  }
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestAParagraphIsTheTextBetweenLineBreaksAndTheLastMayBeEmpty();
  TestAnEmptyTextIsOneEmptyLine();
  TestALongParagraphIsWrappedAtWordsInTheAreasWidth();
  TestTheHeightIsEstimatedFromTheTextUntilParagraphsAreLaid();
  TestOnlyTheParagraphsShownAreLaidOut();
  TestTheCaretsParagraphIsLaidOutToo();
  TestAtMost64ParagraphsBesidesTheShownAreKept();
  TestDroppingParagraphsAboveTheShownTextReportsTheHeightItLost();
  TestAnEditAboveTheOffsetGivesTheHeightChangeAboveIt();
  TestAnEditAtOrBelowTheOffsetChangesNothingAbove();
  TestParagraphsAfterAnEditAreMovedNotLaidAgain();
  TestJoiningParagraphsForgetsBothAndMovesTheRest();
  TestSplittingAParagraphLaysBothHalvesOnDemand();
  TestANewTextOrWidthForgetsEverythingLaidOut();
  TestTheBytesLaidOutDoNotGrowWithTheTextsSize();
  return check_status();
}
