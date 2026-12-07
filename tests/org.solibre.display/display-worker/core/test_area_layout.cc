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
#include <utility>
#include <vector>

#include "../../../support/check.h"
#include "../../../support/cxx/expect.h"
#include "../../drawing/fixtures.h"
#include "core/text_layout.h"
#include "core/unicode.h"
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

// Line breaks that depend on what came before, as UAX #14's do, so that the
// scan an anchor is found by is tested from where it begins: a space or a run
// of them is a break opportunity after the run unless the run follows `(`
// (the scan's first byte has no byte before it), and each pair of `R`s in a
// run, counted from where the run begins, is one: a letter pair before an
// opportunity, as regional indicators are.
class ScanUnicode final : public solibre::display::UnicodeText {
 public:
  [[nodiscard]] std::vector<solibre::display::LineBreak> LineBreaks(
      std::string_view text) override {
    using solibre::display::LineBreak;
    std::vector<LineBreak> breaks(text.size(), LineBreak::kNone);
    for (std::size_t i = 0; i < text.size();) {
      std::size_t end = i + 1;
      while (end < text.size() && text[end] == text[i]) {
        ++end;
      }
      if (text[i] == ' ') {
        if (i == 0 || text[i - 1] != '(') {
          breaks.at(end - 1) = LineBreak::kAllowed;
        }
      } else if (text[i] == 'R') {
        for (std::size_t k = i + 2; k <= end; k += 2) {
          breaks.at(k - 1) = LineBreak::kAllowed;
        }
      }
      i = end;
    }
    if (!breaks.empty()) {
      breaks.back() = LineBreak::kMandatory;
    }
    return breaks;
  }
  [[nodiscard]] std::vector<bool> Graphemes(std::string_view text) override {
    return rules_.Graphemes(text);
  }
  [[nodiscard]] std::vector<solibre::display::Segment> Words(
      std::string_view text) override {
    return rules_.Words(text);
  }
  [[nodiscard]] solibre::display::BidiParagraph Bidi(
      std::string_view paragraph,
      solibre::display::BaseDirection direction) override {
    return rules_.Bidi(paragraph, direction);
  }
  [[nodiscard]] std::vector<solibre::display::VisualRun> Reorder(
      const solibre::display::BidiParagraph &paragraph, std::size_t begin,
      std::size_t end) override {
    return rules_.Reorder(paragraph, begin, end);
  }
  [[nodiscard]] std::vector<solibre::display::ScriptTag> Scripts(
      std::string_view text) override {
    return rules_.Scripts(text);
  }

 private:
  RuleUnicode rules_;
};

// A layout over the fakes with those breaks.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain value that every case reads.
struct ScanFixture {
  ScanFixture()
      : layouter(shaper, unicode, 1),
        area(layouter, unicode, kSampleBodyId, 100) {}

  [[nodiscard]] std::size_t Shaped() const {
    std::size_t bytes = 0;
    for (const auto &call : shaper.RunCalls()) {
      bytes += call.text.size();
    }
    return bytes;
  }

  FakeShaper shaper;
  ScanUnicode unicode;
  TextLayouter layouter;
  AreaLayout area;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

using Span = std::pair<std::size_t, std::size_t>;

// `text` repeated up to `size` bytes.
std::string Fill(std::string_view unit, std::size_t size) {
  std::string text;
  while (text.size() + unit.size() <= size) {
    text += unit;
  }
  return text;
}

void TestAParagraphUnder16KiBIsOneSpan() {
  ScanFixture f;
  const TextRope rope = Rope(Fill("aaaaaaa ", 16384));
  Expect(f.area.SpanOf(rope, 0) == Span(0, 16384));
  Expect(f.area.SpanOf(rope, 16000) == Span(0, 16384));
}

void TestAnAnchorIsTheFirstOpportunityAtOrAfterEachMultipleOf8KiB() {
  ScanFixture f;
  const TextRope rope = Rope(Fill("aaaaaaa ", 20000));
  Expect(f.area.SpanOf(rope, 0) == Span(0, 8192));
  Expect(f.area.SpanOf(rope, 8191) == Span(0, 8192));
  Expect(f.area.SpanOf(rope, 8192) == Span(8192, 16384));
  Expect(f.area.SpanOf(rope, 19999) == Span(16384, 20000));
}

void TestTheScanBeginsAtTheFirstCharacterStart64BytesBeforeTheMultiple() {
  ScanFixture f;
  // A `(` and 200 spaces over the first multiple: from 64 bytes before it
  // the spaces have no `(` before them, so the run is an opportunity at its
  // end; a scan of the whole paragraph would have none there.
  const std::string text = Fill("ab ", 8100) + "(" + std::string(200, ' ') +
                           "z" + Fill("ab ", 11000);
  const TextRope rope = Rope(text);
  Expect(f.area.SpanOf(rope, 8200) == Span(0, 8301));
  Expect(f.area.SpanOf(rope, 8301).first == 8301);
}

void TestTheScanStartsOnACharacterStartNotInsideACharacter() {
  ScanFixture f;
  // The 64 bytes before 8192 start inside a two byte character.
  const std::string text = Fill("ab ", 8127) + "\xC3\xA9" + Fill("ab ", 11000);
  const TextRope rope = Rope(text);
  const Span span = f.area.SpanOf(rope, 100);
  Expect(span.first == 0);
  Expect(span.second >= 8192);
}

void TestAPairsPhaseIsCountedFromWhereTheScanBegins() {
  ScanFixture f;
  // 400 `R`s from 8001: counted from there pairs end at odd offsets, counted
  // from 8128, where the scan begins, at even ones, so the first is 8192.
  const std::string text =
      Fill("ab ", 8001) + std::string(400, 'R') + Fill("ab ", 11000);
  const TextRope rope = Rope(text);
  Expect(f.area.SpanOf(rope, 8100) == Span(0, 8192));
  Expect(f.area.SpanOf(rope, 8200).first == 8192);
}

void TestOpportunitiesOver16KiBApartGiveTheOneAnchorAndNoneAfterIt() {
  ScanFixture f;
  const std::string text =
      std::string(30000, 'a') + " " + std::string(9999, 'a');
  const TextRope rope = Rope(text);
  Expect(f.area.SpanOf(rope, 100) == Span(0, 30001));
  Expect(f.area.SpanOf(rope, 30000) == Span(0, 30001));
  Expect(f.area.SpanOf(rope, 30001) == Span(30001, 40000));
  Expect(f.area.SpanOf(rope, 39999) == Span(30001, 40000));
}

void TestSpansAreTheSameWhateverWasLaidOrDroppedBefore() {
  const std::string text = Fill("ab ", 8100) + "(" + std::string(200, ' ') +
                           "z" + Fill("ab ", 11000);
  const TextRope rope = Rope(text);
  const std::vector<std::size_t> bytes = {0,     8200,  8301,  10000,
                                          15000, 16400, 19000, 19400};
  ScanFixture fresh;
  std::vector<Span> expected;
  expected.reserve(bytes.size());
  for (const std::size_t byte : bytes) {
    expected.push_back(fresh.area.SpanOf(rope, byte));
  }
  ScanFixture worn;
  for (std::size_t i = bytes.size(); i > 0; --i) {
    (void)worn.area.LinesIn(rope, 100.0 * static_cast<double>(i * i), 30,
                            bytes.at(i - 1));
    (void)worn.area.SpanOf(rope, bytes.at(i - 1));
  }
  worn.area.SetWidth(80);
  worn.area.SetWidth(100);
  for (std::size_t i = 0; i < bytes.size(); ++i) {
    Expect(worn.area.SpanOf(rope, bytes.at(i)) == expected.at(i));
  }
}

void TestOnlyTheShownSpanOfAHugeParagraphIsLaidOut() {
  const TextRope small = Rope(Fill("word ", 100000));
  const TextRope large = Rope(Fill("word ", 800000));
  ScanFixture a;
  ScanFixture b;
  // The top of the third span by the estimate: 16 for each 10 bytes.
  const double offset = 16.0 * 24580 / 10 + 20;
  const AreaShown shown_a = a.area.LinesIn(small, offset, 30);
  const AreaShown shown_b = b.area.LinesIn(large, offset, 30);
  Expect(!shown_a.lines.empty());
  Expect(shown_a.lines.size() == shown_b.lines.size());
  Expect(a.Shaped() == b.Shaped());
  // A span, laid with its space, and no more.
  Expect(a.Shaped() < 9000);
  Expect(a.area.LaidCount() == 1);
  Expect(shown_a.lines.front().begin >= 8192);
}

void TestAnEditDropsTheSpansOfItsParagraphFromTheOneItTouches() {
  ScanFixture f;
  const TextRope before = Rope(Fill("aaaaaaa ", 20000));
  (void)f.area.LinesIn(before, 0, 1);
  (void)f.area.LinesIn(before, 0, 1, 10000);
  (void)f.area.LinesIn(before, 0, 1, 19000);
  Expect(f.area.LaidCount() == 3);
  const TextRope after =
      Rope(Fill("aaaaaaa ", 10000) + "x" + Fill("aaaaaaa ", 10000));
  (void)f.area.Edited(after, 10000, 10000, 1, 0);
  Expect(f.area.LaidCount() == 1);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestAParagraphUnder16KiBIsOneSpan();
  TestAnAnchorIsTheFirstOpportunityAtOrAfterEachMultipleOf8KiB();
  TestTheScanBeginsAtTheFirstCharacterStart64BytesBeforeTheMultiple();
  TestTheScanStartsOnACharacterStartNotInsideACharacter();
  TestAPairsPhaseIsCountedFromWhereTheScanBegins();
  TestOpportunitiesOver16KiBApartGiveTheOneAnchorAndNoneAfterIt();
  TestSpansAreTheSameWhateverWasLaidOrDroppedBefore();
  TestOnlyTheShownSpanOfAHugeParagraphIsLaidOut();
  TestAnEditDropsTheSpansOfItsParagraphFromTheOneItTouches();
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
