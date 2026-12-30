// Covers: text-editor R2, R45
//
// A text area's layout by paragraph: `Breaks() + 1` paragraphs with the last
// possibly empty, wrapped at words; the height of what isn't laid out
// estimated from the rope's size and line breaks, and corrected as paragraphs
// are laid; only the paragraphs shown and the caret's laid out, with at most
// 64 more kept; an edit forgetting the paragraphs it touches and moving the
// rest; and the same bytes laid out and shaped whatever the text's size.
#include "scene/area_layout.h"

#include <cmath>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "../../../../../../tests/support/check.h"
#include "../../../../../../tests/support/cxx/expect.h"
#include "../../drawing/fixtures.h"
#include "rule_unicode.h"
#include "scene/text_layout.h"
#include "scene/text_rope.h"
#include "scene/unicode.h"

// The numbers are the fake shaper's: 10 pixels for each code point and a line
// of 16, so that 100 pixels hold 10 code points.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::AreaLayout;
// jscpd:ignore-start (each test names the symbols it uses)
using solibre::display::AreaShown;
using solibre::display::TextLayouter;
using solibre::display::scene::TextRope;
using solibre::display::testing::FakeShaper;
using solibre::display::testing::kSampleBodyId;
using solibre::display::testing::RuleUnicode;
using solibre::testing::Expect;
// jscpd:ignore-end

// The bytes handed to `shaper` so far.
std::size_t BytesShaped(const FakeShaper &shaper) {
  std::size_t bytes = 0;
  for (const auto &call : shaper.RunCalls()) {
    bytes += call.text.size();
  }
  return bytes;
}

// A layout over the fakes, 100 pixels wide.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain value that every case reads.
struct Fixture {
  explicit Fixture(double width = 100)
      : layouter(shaper, unicode, 1),
        area(layouter, unicode, kSampleBodyId, width) {}

  // The bytes handed to the shaper so far.
  [[nodiscard]] std::size_t Shaped() const { return BytesShaped(shaper); }

  FakeShaper shaper;
  RuleUnicode unicode;
  TextLayouter layouter;
  AreaLayout area;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

TextRope Rope(std::string_view text) {
  const auto rope = TextRope::FromBytes(text);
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

// Shows ten units at each of 180 offsets down the 200 paragraphs of `rope`.
void ScrollThroughMostOf(Fixture &f, const TextRope &rope) {
  for (std::size_t i = 0; i < 180; ++i) {
    (void)f.area.LinesIn(
        rope, f.area.ContentHeight(rope) * static_cast<double>(i) / 200, 10);
  }
}

void TestDroppingParagraphsAboveTheShownTextReportsTheHeightItLost() {
  Fixture f;
  const TextRope rope = Rope(Repeated(200));
  // Each paragraph: 10 code points laid in one line of 16, estimated at
  // 16 * (1 + 10 / 10).
  const double correction = 16 - 16 * (1 + 1.0);
  ScrollThroughMostOf(f, rope);
  const std::size_t before = f.area.LaidCount();
  const AreaShown far =
      f.area.LinesIn(rope, f.area.ContentHeight(rope) * 0.9, 10);
  const std::size_t dropped = before + 1 - f.area.LaidCount();
  Expect(dropped > 0);
  Expect(Near(far.shift, -correction * static_cast<double>(dropped)));
}

void TestTheLinesShownAreInTheCoordinatesAfterTheDroppedHeightIsShifted() {
  Fixture f;
  const TextRope rope = Rope(Repeated(200));
  ScrollThroughMostOf(f, rope);
  const double offset = f.area.ContentHeight(rope) * 0.9;
  const AreaShown far = f.area.LinesIn(rope, offset, 10);
  Expect(far.shift != 0 && !far.lines.empty());
  // Asked again at the shifted offset, the same lines are at the same tops.
  const AreaShown again = f.area.LinesIn(rope, offset + far.shift, 10);
  Expect(again.shift == 0 && again.lines.size() == far.lines.size());
  Expect(Near(again.lines.front().top, far.lines.front().top));
  Expect(again.lines.front().begin == far.lines.front().begin);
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

void TestAnEditInAParagraphThatReachesDownFromAboveTheOffsetShiftsNothing() {
  Fixture f;
  // The paragraph is 4 lines of 16 laid and 16 * (1 + 35 / 10) estimated, so
  // it has a correction; it starts above the offset and ends below it.
  const TextRope before = Rope("aa\naaaaaaaa bbbbbbbb cccccccc dddddddd");
  (void)f.area.LinesIn(before, 0, 1000);
  const TextRope after = Rope("aa\naaaaaaaa bbbbbbbb cccccccc ddddddddx");
  Expect(f.area.Edited(after, 38, 38, 1, 40) == 0);
}

// Covers: text-editor R45: the dropped paragraph's last visual line, which
// holds the offset, is part of what reaches down past it.
void TestAnEditWhoseParagraphEndsInTheOffsetsLineShiftsNothing() {
  Fixture f;
  const TextRope before = Rope("aa\naaaaaaaa bbbbbbbb cccccccc dddddddd");
  (void)f.area.LinesIn(before, 0, 1000);
  const TextRope after = Rope("aa\naaaaaaaa bbbbbbbb cccccccc ddddddddx");
  Expect(f.area.Edited(after, 38, 38, 1, 70) == 0);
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
    scans_.emplace_back(text);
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
    bidis_.emplace_back(paragraph, direction);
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

  // What each call was given, in order: the text of each line break scan, and
  // the paragraph and base direction of each bidi analysis.
  [[nodiscard]] const std::vector<std::string> &Scans() const { return scans_; }
  [[nodiscard]] const std::vector<
      std::pair<std::string, solibre::display::BaseDirection>> &
  Bidis() const {
    return bidis_;
  }

 private:
  std::vector<std::string> scans_;
  std::vector<std::pair<std::string, solibre::display::BaseDirection>> bidis_;
  RuleUnicode rules_;
};

// A layout over the fakes with those breaks.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain value that every case reads.
struct ScanFixture {
  ScanFixture()
      : layouter(shaper, unicode, 1),
        area(layouter, unicode, kSampleBodyId, 100) {}

  [[nodiscard]] std::size_t Shaped() const { return BytesShaped(shaper); }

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

// The text of 20000 bytes in one paragraph, laid at the start, the middle and
// the end, so that three spans of it are kept.
TextRope LaidInThreeSpans(ScanFixture &f) {
  const TextRope text = Rope(Fill("aaaaaaa ", 20000));
  (void)f.area.LinesIn(text, 0, 1);
  (void)f.area.LinesIn(text, 0, 1, 10000);
  (void)f.area.LinesIn(text, 0, 1, 19000);
  return text;
}

void TestAnEditDropsTheSpansOfItsParagraphFromTheOneItTouches() {
  ScanFixture f;
  const TextRope before = LaidInThreeSpans(f);
  Expect(f.area.LaidCount() == 3);
  const TextRope after =
      Rope(Fill("aaaaaaa ", 10000) + "x" + Fill("aaaaaaa ", 10000));
  (void)f.area.Edited(after, 10000, 10000, 1, 0);
  Expect(f.area.LaidCount() == 1);
}

// The bytes `[start, start + size)` of `text`.
std::string Part(const std::string &text, std::size_t start, std::size_t size) {
  return text.substr(start, size);
}

void TestTheScanReadsFromTheFirstCharacterStartToTheEndOfItsWindow() {
  ScanFixture f;
  // A three byte character over 8128, where the scan would begin.
  const std::string text =
      Fill("ab ", 8127) + "\xE2\x82\xAC" + Fill("ab ", 11000);
  const TextRope rope = Rope(text);
  (void)f.area.SpanOf(rope, 100);
  Expect(f.unicode.Scans().size() == 1);
  Expect(f.unicode.Scans().front() == Part(text, 8130, text.size()));
  ScanFixture g;
  const std::string longer = Fill("ab ", 40000);
  (void)g.area.SpanOf(Rope(longer), 100);
  Expect(g.unicode.Scans().size() == 1);
  Expect(g.unicode.Scans().front() == Part(longer, 8128, 16384));
}

void TestAnOpportunityFarFromTheEndOfAWindowIsTrusted() {
  ScanFixture f;
  std::string text(40000, 'a');
  text[9000] = ' ';
  Expect(f.area.SpanOf(Rope(text), 100) == Span(0, 9001));
  Expect(f.unicode.Scans().size() == 1);
}

void TestAnOpportunityWithinTheLastKiBOfAWindowIsLeftToTheNextOne() {
  ScanFixture f;
  // The window is 16384 bytes from 8128. An opportunity in its last 1024 bytes
  // may not stand; one just before them does.
  std::string text(40000, 'a');
  text[8128 + 15360] = ' ';
  Expect(f.area.SpanOf(Rope(text), 100) == Span(0, 8128 + 15360 + 1));
  Expect(f.unicode.Scans().size() == 2);
  Expect(f.unicode.Scans().at(0).size() == 16384);
  Expect(f.unicode.Scans().at(1).size() == 40000 - 8128);
  ScanFixture g;
  text.assign(40000, 'a');
  text[8128 + 15359] = ' ';
  Expect(g.area.SpanOf(Rope(text), 100) == Span(0, 8128 + 15359 + 1));
  Expect(g.unicode.Scans().size() == 1);
}

void TestAParagraphWithNoOpportunityAfterAMultipleIsOneSpan() {
  ScanFixture f;
  const TextRope rope = Rope(std::string(20000, 'a'));
  Expect(f.area.SpanOf(rope, 100) == Span(0, 20000));
  Expect(f.area.SpanOf(rope, 19999) == Span(0, 20000));
}

void TestSpansOfAParagraphAfterOthersAreOffsetByThem() {
  ScanFixture f;
  const std::string text = "ab\ncd\n" + Fill("aaaaaaa ", 20000) + "\nef";
  const TextRope rope = Rope(text);
  Expect(f.area.SpanOf(rope, 0) == Span(0, 2));
  Expect(f.area.SpanOf(rope, 6) == Span(6, 6 + 8192));
  Expect(f.area.SpanOf(rope, 6 + 8192) == Span(6 + 8192, 6 + 16384));
  Expect(f.area.SpanOf(rope, 6 + 19999) == Span(6 + 16384, 6 + 20000));
  Expect(f.area.SpanOf(rope, 6 + 20001) == Span(6 + 20001, 6 + 20003));
}

// The base direction of a paragraph over 16 KiB is read from its first 8 KiB,
// less a character the cut divides.
using solibre::display::BaseDirection;

const std::string &FirstAuto(const ScanFixture &f) {
  for (const auto &[paragraph, direction] : f.unicode.Bidis()) {
    if (direction == BaseDirection::kAuto) {
      return paragraph;
    }
  }
  return f.unicode.Scans().front();
}

void TestABaseDirectionIsReadFromWholeCharactersOfTheFirst8KiB() {
  // The cut falls after a two byte character's first byte.
  ScanFixture f;
  const std::string hebrew = " " + Fill("\xD7\x90", 20000);
  (void)f.area.LaidSpanOf(Rope(hebrew), 0);
  Expect(FirstAuto(f).size() == 8191);
  Expect(f.unicode.Bidis().back().second == BaseDirection::kRightToLeft);
  // After a three byte one's first two.
  ScanFixture g;
  (void)g.area.LaidSpanOf(Rope("aaa" + Fill("\xE0\xA4\x95", 20000)), 0);
  Expect(FirstAuto(g).size() == 8190);
  Expect(g.unicode.Bidis().back().second == BaseDirection::kLeftToRight);
  // After a whole character.
  ScanFixture h;
  (void)h.area.LaidSpanOf(Rope(std::string(20000, 'a')), 0);
  Expect(FirstAuto(h).size() == 8192);
  Expect(h.unicode.Bidis().back().second == BaseDirection::kLeftToRight);
}

void TestOnlyAParagraphOver16KiBHasItsBaseDirectionRead() {
  ScanFixture f;
  (void)f.area.LaidSpanOf(Rope(std::string(16384, 'a')), 0);
  Expect(f.unicode.Bidis().size() == 1);
  Expect(f.unicode.Bidis().front().second == BaseDirection::kAuto);
  ScanFixture g;
  (void)g.area.LaidSpanOf(Rope(std::string(16385, 'a')), 0);
  Expect(g.unicode.Bidis().size() == 2);
  // A short paragraph far into the text is laid out in the direction it has.
  ScanFixture h;
  const std::string far = Fill("ab\n", 20000) + "cd";
  (void)h.area.LaidSpanOf(Rope(far), far.size() - 1);
  Expect(h.unicode.Bidis().size() == 1);
}

void TestAHugeParagraphAfterAShortOneIsLaidByItsSpans() {
  ScanFixture a;
  ScanFixture b;
  const TextRope alone = Rope(Fill("word ", 100000));
  const TextRope after = Rope("ab\n" + Fill("word ", 100000));
  const double offset = 16.0 * 24580 / 10 + 20;
  const AreaShown shown_a = a.area.LinesIn(alone, offset, 30);
  // The paragraph before is a line and 2 bytes of estimate.
  const AreaShown shown_b = b.area.LinesIn(after, offset + 16 * 1.2, 30);
  Expect(!shown_a.lines.empty());
  Expect(shown_a.lines.size() == shown_b.lines.size());
  Expect(shown_a.lines.front().begin + 3 == shown_b.lines.front().begin);
  Expect(shown_a.lines.front().base + 3 == shown_b.lines.front().base);
  Expect(a.Shaped() == b.Shaped());
  Expect(b.area.LaidCount() == 1);
}

void TestAnEditAtTheOffsetGivesNoChange() {
  Fixture f;
  (void)f.area.LinesIn(Rope("aa\nbb"), 0, 1000);
  Expect(f.area.Edited(Rope("axa\nbb"), 1, 1, 1, 0) == 0);
}

void TestJoiningParagraphsLaysOutOnlyTheJoinedOne() {
  Fixture f;
  (void)f.area.LinesIn(Rope("aa\nbb\ncc\ndd"), 0, 1000);
  const TextRope after = Rope("aabb\ncc\ndd");
  (void)f.area.Edited(after, 2, 3, 0, 0);
  const std::size_t shaped = f.Shaped();
  (void)f.area.LinesIn(after, 0, 1000);
  Expect(f.Shaped() - shaped == 4 + 1);
}

void TestAReplacementMovesTheParagraphsAfterItByTheDifference() {
  Fixture f;
  (void)f.area.LinesIn(Rope("aaaa\nbb\ncc"), 0, 1000);
  const TextRope after = Rope("axyza\nbb\ncc");
  (void)f.area.Edited(after, 1, 3, 3, 0);
  Expect(f.area.LaidCount() == 2);
  const std::size_t shaped = f.Shaped();
  const AreaShown shown = f.area.LinesIn(after, 0, 1000);
  Expect(shown.lines.size() == 3);
  Expect(f.Shaped() - shaped == 5 + 1);
}

void TestAnEditThatJoinsParagraphsForgetsEachOfThem() {
  Fixture f;
  (void)f.area.LinesIn(Rope("aa\nbb\ncc"), 0, 1000);
  const TextRope after = Rope("ab\ncc");
  (void)f.area.Edited(after, 1, 4, 0, 0);
  Expect(f.area.LaidCount() == 1);
  const std::size_t shaped = f.Shaped();
  (void)f.area.LinesIn(after, 0, 1000);
  Expect(f.Shaped() - shaped == 2 + 1);
}

void TestAnEditThatSplitsParagraphsKeepsTheOnesAfterIt() {
  Fixture f;
  (void)f.area.LinesIn(Rope("aa\ncc"), 0, 1000);
  const TextRope after = Rope("aax\ny\ncc");
  (void)f.area.Edited(after, 2, 2, 3, 0);
  Expect(f.area.LaidCount() == 1);
  const std::size_t shaped = f.Shaped();
  (void)f.area.LinesIn(after, 0, 1000);
  Expect(f.Shaped() - shaped == 3 + 1 + 1 + 1);
}

void TestAnEditAtASpansStartForgetsTheSpanBeforeIt() {
  ScanFixture f;
  const TextRope before = LaidInThreeSpans(f);
  const TextRope after =
      Rope(Fill("aaaaaaa ", 8192) + "x" + Fill("aaaaaaa ", 20000 - 8192));
  (void)f.area.Edited(after, 8192, 8192, 1, 0);
  Expect(f.area.LaidCount() == 0);
}

void TestAnEditAtAParagraphsStartKeepsTheSpansBeforeIt() {
  ScanFixture f;
  const TextRope before = Rope("ab\n" + Fill("aaaaaaa ", 20000));
  (void)f.area.LinesIn(before, 0, 1);
  (void)f.area.LinesIn(before, 0, 1, 10000);
  Expect(f.area.LaidCount() == 2);
  const TextRope after = Rope("ab\nx" + Fill("aaaaaaa ", 20000));
  (void)f.area.Edited(after, 3, 3, 1, 0);
  Expect(f.area.LaidCount() == 1);
}

void TestALineJustAboveOrBelowTheShownRangeIsNotShown() {
  Fixture f;
  const TextRope rope = Rope("ab\ncd\nef");
  // Lines at 0, 16 and 32, each 16 high.
  AreaShown shown = f.area.LinesIn(rope, 16, 16);
  Expect(shown.lines.size() == 1);
  Expect(shown.lines.front().begin == 3);
  Fixture g;
  shown = g.area.LinesIn(rope, 0, 16);
  Expect(shown.lines.size() == 1);
  Expect(g.area.LaidCount() == 1);
}

void TestAParagraphIsFoundByItsTopWhenTheOffsetIsExactlyThere() {
  Fixture f;
  const TextRope rope = Rope(Repeated(100));
  // Each paragraph's estimate is 16 for its line and 16 for its 10 others.
  const AreaShown shown = f.area.LinesIn(rope, 32.0 * 50, 10);
  Expect(shown.lines.size() == 1);
  Expect(shown.lines.front().begin == rope.ParagraphStart(50));
  Expect(f.area.LaidCount() == 1);
}

void TestTheMostRecentlyUsedParagraphsAreTheOnesKept() {
  Fixture f;
  const TextRope rope = Rope(Repeated(200));
  for (std::size_t i = 0; i < 200; ++i) {
    (void)f.area.LinesIn(
        rope, f.area.ContentHeight(rope) * static_cast<double>(i) / 200, 10);
  }
  // The paragraph laid just before the last is still kept: no shaping to show
  // it, as the oldest ones are gone.
  const std::size_t shaped = f.Shaped();
  (void)f.area.LinesIn(rope, f.area.ContentHeight(rope) * 198.0 / 200, 10);
  Expect(f.Shaped() == shaped);
}

void TestDroppingWithNothingShownReportsTheHeightOfTheOnesAbove() {
  Fixture f;
  const TextRope rope = Rope(Repeated(100));
  // 90 paragraphs laid, the first the oldest, and none trimmed until now.
  for (std::size_t i = 0; i < 90; ++i) {
    (void)f.area.LaidSpanOf(rope, rope.ParagraphStart(i));
  }
  Expect(f.area.LaidCount() == 90);
  // Nothing shown, so the first paragraph is not above anything.
  const AreaShown none = f.area.LinesIn(rope, 0, 0);
  Expect(none.lines.empty());
  Expect(f.area.LaidCount() == AreaLayout::kExtraKept);
  Expect(Near(none.shift, 0));
}

void TestALineStartingWhereTheShownRangeEndsIsNotShown() {
  Fixture f;
  const AreaShown shown = f.area.LinesIn(Rope("aaaa bbbb cccc"), 0, 16);
  Expect(shown.lines.size() == 1);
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
  TestTheLinesShownAreInTheCoordinatesAfterTheDroppedHeightIsShifted();
  TestAnEditAboveTheOffsetGivesTheHeightChangeAboveIt();
  TestAnEditInAParagraphThatReachesDownFromAboveTheOffsetShiftsNothing();
  TestAnEditWhoseParagraphEndsInTheOffsetsLineShiftsNothing();
  TestAnEditAtOrBelowTheOffsetChangesNothingAbove();
  TestParagraphsAfterAnEditAreMovedNotLaidAgain();
  TestJoiningParagraphsForgetsBothAndMovesTheRest();
  TestSplittingAParagraphLaysBothHalvesOnDemand();
  TestANewTextOrWidthForgetsEverythingLaidOut();
  TestTheBytesLaidOutDoNotGrowWithTheTextsSize();
  TestTheScanReadsFromTheFirstCharacterStartToTheEndOfItsWindow();
  TestAnOpportunityFarFromTheEndOfAWindowIsTrusted();
  TestAnOpportunityWithinTheLastKiBOfAWindowIsLeftToTheNextOne();
  TestAParagraphWithNoOpportunityAfterAMultipleIsOneSpan();
  TestSpansOfAParagraphAfterOthersAreOffsetByThem();
  TestABaseDirectionIsReadFromWholeCharactersOfTheFirst8KiB();
  TestOnlyAParagraphOver16KiBHasItsBaseDirectionRead();
  TestAHugeParagraphAfterAShortOneIsLaidByItsSpans();
  TestAnEditAtTheOffsetGivesNoChange();
  TestJoiningParagraphsLaysOutOnlyTheJoinedOne();
  TestAReplacementMovesTheParagraphsAfterItByTheDifference();
  TestAnEditThatJoinsParagraphsForgetsEachOfThem();
  TestAnEditThatSplitsParagraphsKeepsTheOnesAfterIt();
  TestAnEditAtASpansStartForgetsTheSpanBeforeIt();
  TestAnEditAtAParagraphsStartKeepsTheSpansBeforeIt();
  TestALineJustAboveOrBelowTheShownRangeIsNotShown();
  TestAParagraphIsFoundByItsTopWhenTheOffsetIsExactlyThere();
  TestTheMostRecentlyUsedParagraphsAreTheOnesKept();
  TestDroppingWithNothingShownReportsTheHeightOfTheOnesAbove();
  TestALineStartingWhereTheShownRangeEndsIsNotShown();
  return check_status();
}
