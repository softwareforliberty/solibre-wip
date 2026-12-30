// Covers: toolkit-demo R13, R16, R17, R18, R19
//
// The text layouter over a fake shaper and simple rules for breaks, levels and
// scripts: paragraphs, filling and cutting lines, wrap none, max-lines and the
// ellipsis, alignment by each paragraph's direction, itemising by face, script
// and direction, one shaping call for each run, the caret's stops, hit tests,
// the sizes R13 wants, and the bounded cache.
#include "scene/text_layout.h"

#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "../../../../../../tests/support/check.h"
#include "../../../../../../tests/support/cxx/expect.h"
#include "../../drawing/fixtures.h"
#include "drawing/glyphs.h"
#include "protocol/app.h"
#include "rule_unicode.h"
#include "scene/unicode.h"

// The advances, widths and positions are the fake shaper's own: 10 pixels for
// each code point, a body line of 16 (12 above the baseline, 4 below) and a
// title line of 20.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::BaseDirection;
using solibre::display::Direction;
using solibre::display::FaceRef;
using solibre::display::TextLayout;
// jscpd:ignore-start (each file names the symbols it uses)
using solibre::display::TextLayouter;
using solibre::display::TextMode;
using solibre::display::TextSpec;
using solibre::display::protocol::app::Overflow;
using solibre::display::protocol::app::TextAlign;
using solibre::display::protocol::app::TextWrap;
using solibre::display::testing::FakeShaper;
// jscpd:ignore-end
using solibre::display::testing::kSampleBodyId;
using solibre::display::testing::kSampleTitleId;
using solibre::display::testing::RuleUnicode;
using solibre::testing::Expect;

constexpr double kInfinity = std::numeric_limits<double>::infinity();
constexpr char32_t kEllipsis = 0x2026;
const std::string kEllipsisText = "\xE2\x80\xA6";
const std::string kAlef = "\xD7\x90";
const std::string kBet = "\xD7\x91";
const std::string kGimel = "\xD7\x92";
const std::string kDalet = "\xD7\x93";
constexpr std::uint32_t kLatinTag = 0x4C61746E;
constexpr std::uint32_t kHebrewTag = 0x48656272;

// A layouter over the fakes, the Hebrew letters covered by fallback 0 as the
// shipped theme's Noto fonts are, and the shaper kept for its calls.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain value that every case reads.
struct Fixture {
  explicit Fixture(std::size_t capacity = 512, double scale = 1)
      : shaper(scale), layouter(shaper, unicode, scale, capacity) {
    shaper.SetFallbackCount(1);
    shaper.SetCovers(std::nullopt, [](char32_t c) { return c < 0x590; });
    shaper.SetCovers(0, [](char32_t c) { return c >= 0x590 && c < 0x600; });
  }

  std::shared_ptr<const TextLayout> Lay(const TextSpec &spec, double width) {
    return layouter.Lay(spec, width);
  }

  FakeShaper shaper;
  RuleUnicode unicode;
  TextLayouter layouter;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

TextSpec Spec(std::string text, TextWrap wrap = TextWrap::kNone,
              TextAlign align = TextAlign::kStart, int max_lines = 0,
              Overflow overflow = Overflow::kClip) {
  TextSpec spec;
  spec.text = std::move(text);
  spec.font = kSampleBodyId;
  spec.wrap = wrap;
  spec.align = align;
  spec.max_lines = max_lines;
  spec.overflow = overflow;
  return spec;
}

std::size_t GlyphsOf(const solibre::display::TextLine &line) {
  std::size_t count = 0;
  for (const auto &run : line.runs) {
    count += run.run->glyphs.size();
  }
  return count;
}

// The layout's caret stops are `stops`: a byte and the x of its edge.
template <typename Layout>
void ExpectStops(const Layout &layout,
                 const std::vector<std::pair<std::size_t, double>> &stops) {
  Expect(layout.stops.size() == stops.size());
  for (std::size_t i = 0; i < stops.size(); ++i) {
    Expect(layout.stops.at(i).byte == stops.at(i).first);
    Expect(layout.stops.at(i).x == stops.at(i).second);
  }
}

// Covers: toolkit-demo R13, R17: in a box too narrow for any grapheme, each
// line holds one, and a line of nothing but spaces and tabs, which a cut can
// leave, is laid out empty with the ellipsis too (a fuzzer's find).
void TestALineOfOnlyBlanksIsLaidOutEmpty() {
  Fixture f;
  const auto layout =
      f.Lay(Spec(std::string("\x01raphZ\x19yyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyy8yy"
                             "Ryyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyyy"
                             "yyyyyyyyyyyyy\x04- hyphen-ated \x09\x00-m\x09o",
                             129 - 3),
                 TextWrap::kWords, TextAlign::kStart, 0, Overflow::kEllipsis),
            0);
  Expect(!layout->lines.empty());
  Expect(layout->stops.back().byte == 126);
}

void TestAnEmptyTextIsOneLineHighAndNoWidth() {
  Fixture f;
  const auto layout = f.Lay(Spec("", TextWrap::kWords), 100);
  Expect(layout->lines.size() == 1);
  Expect(layout->lines.at(0).height == 16);
  Expect(layout->lines.at(0).ascender == 12);
  Expect(layout->lines.at(0).width == 0);
  Expect(layout->lines.at(0).runs.empty());
  Expect(layout->width == 0);
  Expect(layout->height == 16);
  Expect(layout->stops.size() == 1);
  Expect(layout->stops.at(0).byte == 0);
  Expect(layout->stops.at(0).x == 0);
  Expect(layout->HitTest(50) == 0);
  Expect(f.shaper.RunCalls().empty());
}

void TestOneLineHasItsRunItsWidthAndItsStops() {
  Fixture f;
  const auto layout = f.Lay(Spec("abc"), kInfinity);
  Expect(layout->lines.size() == 1);
  const auto &line = layout->lines.at(0);
  Expect(line.width == 30);
  Expect(line.height == 16);
  Expect(line.ascender == 12);
  Expect(line.top == 0);
  Expect(line.begin == 0);
  Expect(line.end == 3);
  Expect(line.runs.size() == 1);
  Expect(line.runs.at(0).x == 0);
  Expect(line.runs.at(0).run->glyphs.size() == 3);
  Expect(line.runs.at(0).run->advance == 30);
  Expect(layout->width == 30);
  Expect(layout->height == 16);
  Expect(layout->stops.size() == 4);
  for (std::size_t i = 0; i < 4; ++i) {
    Expect(layout->stops.at(i).byte == i);
    Expect(layout->stops.at(i).x == static_cast<double>(i) * 10);
    Expect(layout->stops.at(i).line == 0);
  }
}

void TestAMandatoryBreakStartsAParagraphWhateverTheWrap() {
  Fixture f;
  const auto layout = f.Lay(Spec("ab\ncd\n\ne"), kInfinity);
  Expect(layout->lines.size() == 4);
  const std::vector<std::pair<std::size_t, std::size_t>> ranges = {
      {0, 3}, {3, 6}, {6, 7}, {7, 8}};
  const std::vector<double> widths = {20, 20, 0, 10};
  for (std::size_t i = 0; i < 4; ++i) {
    Expect(layout->lines.at(i).begin == ranges.at(i).first);
    Expect(layout->lines.at(i).end == ranges.at(i).second);
    Expect(layout->lines.at(i).width == widths.at(i));
    Expect(layout->lines.at(i).top == static_cast<double>(i) * 16);
  }
  Expect(layout->height == 64);
  Expect(layout->width == 20);
  // The line feed is no ink: the caret before it is at the line's end, and the
  // one after it at the next line's start.
  Expect(layout->stops.size() == 9);
  Expect(layout->stops.at(2).byte == 2);
  Expect(layout->stops.at(2).x == 20);
  Expect(layout->stops.at(2).line == 0);
  Expect(layout->stops.at(3).byte == 3);
  Expect(layout->stops.at(3).x == 0);
  Expect(layout->stops.at(3).line == 1);
  Expect(layout->stops.at(6).line == 2);
  Expect(layout->stops.at(7).line == 3);
  // A carriage return and a line feed are one break.
  const auto crlf = f.Lay(Spec("ab\r\ncd"), kInfinity);
  Expect(crlf->lines.size() == 2);
  Expect(crlf->lines.at(0).end == 4);
  Expect(crlf->lines.at(0).width == 20);
}

void TestLinesAreFilledAtOpportunitiesAndTrailingSpacesHang() {
  Fixture f;
  const TextSpec spec = Spec("aaa bbb ccc", TextWrap::kWords);
  const auto fits = f.Lay(spec, 70);
  Expect(fits->lines.size() == 2);
  Expect(fits->lines.at(0).end == 8);
  Expect(fits->lines.at(0).width == 70);
  Expect(fits->lines.at(1).begin == 8);
  Expect(fits->lines.at(1).width == 30);
  const auto narrower = f.Lay(spec, 69);
  Expect(narrower->lines.size() == 3);
  for (std::size_t i = 0; i < 3; ++i) {
    Expect(narrower->lines.at(i).width == 30);
    Expect(narrower->lines.at(i).begin == i * 4);
  }
  Expect(narrower->width == 30);
  Expect(f.Lay(spec, 1000)->lines.size() == 1);
  Expect(f.Lay(spec, 1000)->lines.at(0).width == 110);
  // A hyphen is an opportunity too.
  const auto hyphen = f.Lay(Spec("ab-cd", TextWrap::kWords), 35);
  Expect(hyphen->lines.size() == 2);
  Expect(hyphen->lines.at(0).end == 3);
}

void TestTheLastLinesTrailingSpacesCountInItsWidth() {
  Fixture f;
  const auto layout = f.Lay(Spec("ab  ", TextWrap::kWords), 100);
  Expect(layout->lines.size() == 1);
  Expect(layout->lines.at(0).width == 40);
}

void TestARunWiderThanTheLineIsCutBetweenGraphemes() {
  Fixture f;
  const TextSpec spec = Spec("abcdefgh", TextWrap::kWords);
  const auto layout = f.Lay(spec, 35);
  Expect(layout->lines.size() == 3);
  Expect(layout->lines.at(0).width == 30);
  Expect(layout->lines.at(1).width == 30);
  Expect(layout->lines.at(2).width == 20);
  Expect(layout->lines.at(2).begin == 6);
  // A grapheme wider than the line has a line of its own.
  const auto narrow = f.Lay(spec, 5);
  Expect(narrow->lines.size() == 8);
  Expect(narrow->lines.at(7).width == 10);
  // A letter and its accent are one grapheme, never cut apart.
  const auto accented = f.Lay(Spec("a\xCC\x81"
                                   "bcd",
                                   TextWrap::kWords),
                              25);
  Expect(accented->lines.size() == 3);
  Expect(accented->lines.at(0).end == 3);
  Expect(accented->lines.at(0).width == 20);
  Expect(accented->lines.at(1).width == 20);
}

void TestWrapNoneBreaksOnlyAtMandatoryBreaks() {
  Fixture f;
  const auto layout = f.Lay(Spec("aaa bbb ccc\nd"), 20);
  Expect(layout->lines.size() == 2);
  Expect(layout->lines.at(0).width == 110);
  Expect(layout->width == 110);
}

void TestMaxLinesCutsTheLinesOrKeepsThemAllAtZero() {
  Fixture f;
  const std::string text = "aaa bbb ccc ddd";
  Expect(f.Lay(Spec(text, TextWrap::kWords), 35)->lines.size() == 4);
  const auto two =
      f.Lay(Spec(text, TextWrap::kWords, TextAlign::kStart, 2), 35);
  Expect(two->lines.size() == 2);
  Expect(two->lines.at(1).begin == 4);
  Expect(two->height == 32);
  Expect(f.Lay(Spec(text, TextWrap::kWords, TextAlign::kStart, 10), 35)
             ->lines.size() == 4);
  // Clipped, no ellipsis is drawn.
  Expect(GlyphsOf(two->lines.at(1)) == 3);
}

void TestEllipsisEndsTheLastLineAfterTheLastGraphemeThatLeavesRoom() {
  Fixture f;
  const auto cut = f.Lay(Spec("aaa bbb ccc ddd", TextWrap::kWords,
                              TextAlign::kStart, 2, Overflow::kEllipsis),
                         35);
  Expect(cut->lines.size() == 2);
  // "bb" and the ellipsis: 30 of 35; "bbb" would leave no room for it.
  Expect(cut->lines.at(1).width == 30);
  Expect(GlyphsOf(cut->lines.at(1)) == 3);
  // The first line is whole, its trailing space hanging out of it.
  Expect(cut->lines.at(0).width == 30);
  Expect(GlyphsOf(cut->lines.at(0)) == 3);
  // The ellipsis is shaped on its own, as U+2026.
  bool shaped = false;
  for (const auto &call : f.shaper.RunCalls()) {
    shaped = shaped || call.text == kEllipsisText;
  }
  Expect(shaped);
}

void TestEllipsisAlsoEndsALineCutByTheBoxsWidthWhenWrapIsNone() {
  Fixture f;
  const auto cut = f.Lay(Spec("aaa bbb ccc", TextWrap::kNone, TextAlign::kStart,
                              0, Overflow::kEllipsis),
                         45);
  Expect(cut->lines.size() == 1);
  Expect(cut->lines.at(0).width == 40);
  Expect(GlyphsOf(cut->lines.at(0)) == 4);
  // A text that fits is left whole.
  const auto fits = f.Lay(
      Spec("aaa", TextWrap::kNone, TextAlign::kStart, 0, Overflow::kEllipsis),
      30);
  Expect(fits->lines.at(0).width == 30);
  Expect(GlyphsOf(fits->lines.at(0)) == 3);
}

void TestEllipsisNeverSplitsAGrapheme() {
  Fixture f;
  // "a", "b" with its accent (20), "c", "d": the cut after "a" and not
  // between the "b" and its accent.
  const auto cut =
      f.Lay(Spec("ab\xCC\x81"
                 "cd",
                 TextWrap::kNone, TextAlign::kStart, 0, Overflow::kEllipsis),
            30);
  Expect(cut->lines.at(0).width == 20);
  Expect(GlyphsOf(cut->lines.at(0)) == 2);
}

void TestEllipsisAloneWhenNothingElseLeavesRoom() {
  Fixture f;
  const auto cut = f.Lay(Spec("abc def", TextWrap::kWords, TextAlign::kStart, 1,
                              Overflow::kEllipsis),
                         5);
  Expect(cut->lines.size() == 1);
  Expect(GlyphsOf(cut->lines.at(0)) == 1);
}

void TestEllipsisAfterMaxLinesEvenWhenTheLastLineFits() {
  Fixture f;
  const auto cut = f.Lay(Spec("ab\ncd", TextWrap::kWords, TextAlign::kStart, 1,
                              Overflow::kEllipsis),
                         100);
  Expect(cut->lines.size() == 1);
  Expect(cut->lines.at(0).width == 30);
  const auto whole = f.Lay(Spec("ab\ncd", TextWrap::kWords, TextAlign::kStart,
                                2, Overflow::kEllipsis),
                           100);
  Expect(whole->lines.size() == 2);
  Expect(whole->lines.at(1).width == 20);
}

void TestTheEllipsisTakesTheFirstFaceThatMapsIt() {
  Fixture f;
  f.shaper.SetCovers(std::nullopt, [](char32_t c) { return c != kEllipsis; });
  f.shaper.SetCovers(0, [](char32_t c) { return c == kEllipsis; });
  const auto cut = f.Lay(
      Spec("aaaa", TextWrap::kNone, TextAlign::kStart, 0, Overflow::kEllipsis),
      25);
  Expect(cut->lines.at(0).width == 20);
  bool in_fallback = false;
  for (const auto &call : f.shaper.RunCalls()) {
    in_fallback =
        in_fallback || (call.text == kEllipsisText &&
                        call.face.fallback == std::optional<std::size_t>(0));
  }
  Expect(in_fallback);
}

void TestEachRunIsShapedInTheFirstFaceThatMapsItsGraphemes() {
  Fixture f;
  f.shaper.SetFallbackCount(2);
  f.shaper.SetCovers(0, [](char32_t) { return false; });
  f.shaper.SetCovers(1, [](char32_t c) { return c >= 0x590 && c < 0x600; });
  const auto layout = f.Lay(Spec("ab" + kAlef + kBet + "cd"), kInfinity);
  const auto &calls = f.shaper.RunCalls();
  Expect(calls.size() == 3);
  Expect(calls.at(0).text == "ab");
  Expect(calls.at(0).face ==
         (FaceRef{.token = kSampleBodyId, .fallback = std::nullopt}));
  Expect(calls.at(0).direction == Direction::kLeftToRight);
  Expect(calls.at(0).script == kLatinTag);
  Expect(calls.at(1).text == kAlef + kBet);
  Expect(calls.at(1).face == (FaceRef{.token = kSampleBodyId, .fallback = 1}));
  Expect(calls.at(1).direction == Direction::kRightToLeft);
  Expect(calls.at(1).script == kHebrewTag);
  Expect(calls.at(2).text == "cd");
  Expect(layout->lines.at(0).runs.size() == 3);
}

void TestAGraphemeNeedsAFaceThatMapsEveryCodePointOfIt() {
  Fixture f;
  f.shaper.SetFallbackCount(2);
  f.shaper.SetCovers(std::nullopt, [](char32_t c) { return c == U'e'; });
  f.shaper.SetCovers(0, [](char32_t c) { return c == 0x301; });
  f.shaper.SetCovers(1, [](char32_t c) { return c == U'e' || c == 0x301; });
  static_cast<void>(f.Lay(Spec("e\xCC\x81"), kInfinity));
  Expect(f.shaper.RunCalls().size() == 1);
  Expect(f.shaper.RunCalls().at(0).face ==
         (FaceRef{.token = kSampleBodyId, .fallback = 1}));
}

// The text was shaped in one run, in the node's own font.
void ExpectShapedOnceInTheNodesFont(const Fixture &f) {
  Expect(f.shaper.RunCalls().size() == 1);
  Expect(f.shaper.RunCalls().at(0).face ==
         (FaceRef{.token = kSampleBodyId, .fallback = std::nullopt}));
}

void TestAGraphemeNoFaceMapsIsDrawnInTheNodesFont() {
  Fixture f;
  f.shaper.SetCovers(std::nullopt, [](char32_t c) { return c < 0x80; });
  f.shaper.SetCovers(0, [](char32_t) { return false; });
  static_cast<void>(f.Lay(Spec("a\xF0\x9F\x98\x80"
                               "b"),
                          kInfinity));
  ExpectShapedOnceInTheNodesFont(f);
}

void TestCodePointsThatNeedNoGlyphDoNotCountAgainstAFace() {
  Fixture f;
  f.shaper.SetCovers(std::nullopt, [](char32_t c) { return c < 0x80; });
  // A zero width joiner is no font's business.
  static_cast<void>(f.Lay(Spec("a\xE2\x80\x8D"
                               "b"),
                          kInfinity));
  ExpectShapedOnceInTheNodesFont(f);
}

void TestAFallbackIsShapedForTheNodesFontAndNoOtherToken() {
  Fixture f;
  TextSpec spec = Spec("ab" + kAlef);
  spec.font = kSampleTitleId;
  static_cast<void>(f.Lay(spec, kInfinity));
  Expect(f.shaper.RunCalls().at(0).face.token == kSampleTitleId);
  Expect(f.shaper.RunCalls().at(1).face ==
         (FaceRef{.token = kSampleTitleId,
                  .fallback = std::optional<std::size_t>(0)}));
  const auto layout = f.Lay(spec, kInfinity);
  Expect(layout->lines.at(0).height == 20);
  Expect(layout->lines.at(0).ascender == 16);
}

void TestALineIsAsWideAsItsRunShapedOnceKeepingKerningAcrossSpaces() {
  Fixture f;
  f.shaper.SetKerning(U' ', U'V', -3);
  const TextSpec spec = Spec("aa Vb", TextWrap::kWords);
  const auto whole = f.Lay(spec, kInfinity);
  Expect(f.shaper.RunCalls().size() == 1);
  Expect(f.shaper.RunCalls().at(0).text == "aa Vb");
  Expect(whole->lines.at(0).width == 47);
  Expect(whole->lines.at(0).runs.at(0).run->advance == 47);
  // Wrapped, the line holds the same run's glyphs and no more calls are made.
  const auto wrapped = f.Lay(spec, 30);
  Expect(f.shaper.RunCalls().size() == 2);
  Expect(wrapped->lines.size() == 2);
  Expect(wrapped->lines.at(0).width == 20);
  Expect(wrapped->lines.at(1).width == 20);
  Expect(f.Lay(spec, 47)->lines.size() == 1);
  Expect(f.Lay(spec, 45)->lines.size() == 2);
}

void TestShapingIsOneCallForEachRunHoweverManyLinesItFills() {
  Fixture f;
  const auto word = f.Lay(Spec(std::string(1024, 'a'), TextWrap::kWords), 30);
  Expect(word->lines.size() == 342);
  Expect(f.shaper.RunCalls().size() == 1);
  std::size_t glyphs = 0;
  for (const auto &line : word->lines) {
    glyphs += GlyphsOf(line);
  }
  Expect(glyphs == 1024);
  f.shaper.ForgetCalls();
  std::string words;
  while (words.size() < 1024) {
    words += "ab ";
  }
  words.resize(1024);
  static_cast<void>(f.Lay(Spec(words, TextWrap::kWords), 100));
  Expect(f.shaper.RunCalls().size() == 1);
  f.shaper.ForgetCalls();
  static_cast<void>(f.Lay(Spec("a\nb\nc\nd", TextWrap::kWords), 100));
  Expect(f.shaper.RunCalls().size() == 4);
}

void TestARightToLeftParagraphsCaretIsAfterEachGraphemeAtItsLeftEdge() {
  Fixture f;
  const std::string text = kAlef + kBet + kGimel;
  const auto layout = f.Lay(Spec(text), kInfinity);
  Expect(layout->lines.at(0).width == 30);
  Expect(layout->stops.size() == 4);
  const std::vector<std::size_t> bytes = {0, 2, 4, 6};
  const std::vector<double> xs = {30, 20, 10, 0};
  for (std::size_t i = 0; i < 4; ++i) {
    Expect(layout->stops.at(i).byte == bytes.at(i));
    Expect(layout->stops.at(i).x == xs.at(i));
  }
  Expect(layout->CaretX(4) == 10);
  Expect(f.shaper.RunCalls().at(0).direction == Direction::kRightToLeft);
}

void TestStartAndEndFollowTheParagraphsDirection() {
  Fixture f;
  const std::string hebrew = kAlef + kBet + kGimel;
  struct Case {
    std::string text;
    TextAlign align;
    double x;
  };
  const std::vector<Case> cases = {
      {.text = "abc", .align = TextAlign::kStart, .x = 0},
      {.text = "abc", .align = TextAlign::kEnd, .x = 70},
      {.text = "abc", .align = TextAlign::kCentre, .x = 35},
      {.text = hebrew, .align = TextAlign::kStart, .x = 70},
      {.text = hebrew, .align = TextAlign::kEnd, .x = 0},
      {.text = hebrew, .align = TextAlign::kCentre, .x = 35},
  };
  for (const Case &one : cases) {
    const auto layout = f.Lay(Spec(one.text, TextWrap::kWords, one.align), 100);
    Expect(layout->lines.at(0).x == one.x);
  }
  const auto rtl = f.Lay(Spec(hebrew, TextWrap::kWords), 100);
  Expect(rtl->stops.at(0).x == 100);
  Expect(rtl->stops.at(3).x == 70);
}

void TestEachLineIsAlignedByItsOwnParagraphsDirection() {
  Fixture f;
  const std::string text = "abc\n" + kAlef + kBet + kGimel;
  const auto start = f.Lay(Spec(text, TextWrap::kWords), 100);
  Expect(start->lines.at(0).x == 0);
  Expect(start->lines.at(1).x == 70);
  const auto end = f.Lay(Spec(text, TextWrap::kWords, TextAlign::kEnd), 100);
  Expect(end->lines.at(0).x == 70);
  Expect(end->lines.at(1).x == 0);
  const auto centre =
      f.Lay(Spec(text, TextWrap::kWords, TextAlign::kCentre), 100);
  Expect(centre->lines.at(0).x == 35);
  Expect(centre->lines.at(1).x == 35);
}

void TestAMixedLinesRunsAreInVisualOrderAndItsCaretStopsFollowThem() {
  Fixture f;
  const std::string text = "ab" + kAlef + kBet + "cd";
  const auto layout = f.Lay(Spec(text), kInfinity);
  const auto &line = layout->lines.at(0);
  Expect(line.width == 60);
  Expect(line.runs.size() == 3);
  Expect(line.runs.at(0).x == 0);
  Expect(line.runs.at(1).x == 20);
  Expect(line.runs.at(2).x == 40);
  // After each grapheme, at its trailing edge: a Hebrew grapheme's is its
  // visual left.
  const std::vector<std::pair<std::size_t, double>> stops = {
      {0, 0}, {1, 10}, {2, 20}, {4, 30}, {6, 20}, {7, 50}, {8, 60}};
  ExpectStops(*layout, stops);
  Expect(layout->HitTest(33) == 4);
  Expect(layout->HitTest(57) == 8);
  Expect(layout->HitTest(13) == 1);
  Expect(layout->HitTest(-4) == 0);
  Expect(layout->HitTest(1000) == 8);
}

void TestARightToLeftParagraphWithLatinInItIsOrderedByLevels() {
  Fixture f;
  const std::string text = kAlef + kBet + " ab " + kGimel + kDalet;
  const auto layout = f.Lay(Spec(text), kInfinity);
  Expect(layout->lines.at(0).width == 80);
  // Left to right: dalet, gimel, a space, "ab", a space, bet, alef.
  const std::vector<std::pair<std::size_t, double>> stops = {
      {0, 80}, {2, 70}, {4, 60},  {5, 50}, {6, 40},
      {7, 50}, {8, 20}, {10, 10}, {12, 0}};
  ExpectStops(*layout, stops);
}

void TestAHitTestFindsTheNearestStop() {
  Fixture f;
  const auto layout = f.Lay(Spec("abc"), kInfinity);
  Expect(layout->HitTest(4) == 0);
  Expect(layout->HitTest(6) == 1);
  Expect(layout->HitTest(24) == 2);
  Expect(layout->HitTest(26) == 3);
  Expect(layout->HitTest(100) == 3);
  Expect(layout->HitTest(-5) == 0);
}

void TestCaretXOfAByteIsItsStopsAndTheLastBeforeOthers() {
  Fixture f;
  const auto layout = f.Lay(Spec("a\xCC\x81"
                                 "b"),
                            kInfinity);
  // Bytes 0, 3 and 4 are boundaries; the accent's byte 1 is not.
  Expect(layout->stops.size() == 3);
  Expect(layout->CaretX(0) == 0);
  Expect(layout->CaretX(3) == 20);
  Expect(layout->CaretX(4) == 30);
  Expect(layout->CaretX(1) == 0);
}

void TestTheWordSegmentsAreTheTextsOwn() {
  Fixture f;
  const auto layout = f.Lay(Spec("ab cd"), kInfinity);
  Expect(layout->words.size() == 3);
  Expect(layout->words.at(0).word);
  Expect(!layout->words.at(1).word);
  Expect(layout->words.at(2).begin == 3);
}

void TestMaxContentIsTheWidestParagraphAndAllTheLines() {
  Fixture f;
  auto size = f.layouter.MaxContent(Spec("ab\ncdef", TextWrap::kWords));
  Expect(size.width == 40);
  Expect(size.height == 32);
  size = f.layouter.MaxContent(Spec(""));
  Expect(size.width == 0);
  Expect(size.height == 16);
  size = f.layouter.MaxContent(Spec("aaa bbb ccc", TextWrap::kWords));
  Expect(size.width == 110);
  Expect(size.height == 16);
  size = f.layouter.MaxContent(Spec("ab\ncd", TextWrap::kWords,
                                    TextAlign::kStart, 1, Overflow::kEllipsis));
  Expect(size.width == 30);
  Expect(size.height == 16);
  size = f.layouter.MaxContent(
      Spec("ab\ncd", TextWrap::kWords, TextAlign::kStart, 1, Overflow::kClip));
  Expect(size.width == 20);
  Expect(size.height == 16);
}

void TestALayoutIsSharedForTheSameSpecAndWidth() {
  Fixture f;
  const TextSpec spec = Spec("aaa bbb", TextWrap::kWords);
  const auto first = f.Lay(spec, 50);
  Expect(f.Lay(spec, 50) == first);
  Expect(f.shaper.RunCalls().size() == 1);
  Expect(f.Lay(spec, 51) != first);
  TextSpec other = spec;
  other.text = "aaa bbc";
  Expect(f.Lay(other, 50) != first);
  other = spec;
  other.font = kSampleTitleId;
  Expect(f.Lay(other, 50) != first);
  other = spec;
  other.align = TextAlign::kEnd;
  Expect(f.Lay(other, 50) != first);
  other = spec;
  other.wrap = TextWrap::kNone;
  Expect(f.Lay(other, 50) != first);
  other = spec;
  other.max_lines = 1;
  Expect(f.Lay(other, 50) != first);
  other = spec;
  other.overflow = Overflow::kEllipsis;
  Expect(f.Lay(other, 50) != first);
  Expect(f.Lay(spec, 50) == first);
}

void TestTheCacheIsBoundedAndEvictsTheLeastRecentlyUsed() {
  Fixture f(2);
  const auto a = f.Lay(Spec("a"), 10);
  const auto b = f.Lay(Spec("b"), 10);
  Expect(f.layouter.CachedCount() == 2);
  // Using A makes B the least recently used.
  Expect(f.Lay(Spec("a"), 10) == a);
  const auto c = f.Lay(Spec("c"), 10);
  Expect(f.layouter.CachedCount() == 2);
  Expect(f.Lay(Spec("a"), 10) == a);
  Expect(f.Lay(Spec("c"), 10) == c);
  Expect(f.Lay(Spec("b"), 10) != b);
  Expect(f.layouter.CachedCount() == 2);
  // An evicted layout a caller holds is still whole.
  Expect(b->lines.at(0).width == 10);
}

void TestTheScaleIsTheShapersAndIsKept() {
  Fixture f(512, 2);
  Expect(f.layouter.Scale() == 2);
  const auto layout = f.Lay(Spec("abc"), kInfinity);
  Expect(layout->lines.at(0).width == 60);
  Expect(layout->lines.at(0).height == 32);
}

// Covers: text-editor R3, R2: one paragraph or span laid out for a text area.
std::shared_ptr<const TextLayout> LayArea(
    Fixture &f, std::string_view text, double width = 1000,
    BaseDirection base = BaseDirection::kAuto) {
  return f.layouter.LayParagraph(text, kSampleBodyId, width, base,
                                 TextMode::kArea);
}

void TestATabIsAGapToTheNextStopEveryFourSpaceAdvances() {
  Fixture f;
  const auto layout = LayArea(f, "a\tb");
  Expect(layout->lines.size() == 1);
  Expect(layout->lines.at(0).width == 50);
  ExpectStops(*layout, {{0, 0}, {1, 10}, {2, 40}, {3, 50}});
  // The gap draws nothing: one glyph for each of the two letters.
  Expect(GlyphsOf(layout->lines.at(0)) == 2);
}

void TestATabOnAStopGoesToTheNextStop() {
  Fixture f;
  const auto layout = LayArea(f, "abcd\te");
  ExpectStops(*layout,
              {{0, 0}, {1, 10}, {2, 20}, {3, 30}, {4, 40}, {5, 80}, {6, 90}});
}

void TestATabsGapIsResolvedAsItsLineFills() {
  Fixture f;
  const auto layout = LayArea(f, "abc\tde fg", 60);
  Expect(layout->lines.size() == 2);
  Expect(layout->lines.at(0).begin == 0);
  Expect(layout->lines.at(0).end == 7);
  Expect(layout->lines.at(0).width == 60);
  Expect(layout->lines.at(1).begin == 7);
  Expect(layout->lines.at(1).width == 20);
}

void TestATabCountsFromItsOwnVisualLinesStart() {
  Fixture f;
  const auto layout = LayArea(f, "ab cd\tef", 45);
  Expect(layout->lines.size() == 3);
  Expect(layout->lines.at(1).begin == 3);
  Expect(layout->lines.at(2).begin == 6);
  // "cd" then a tab to the stop at 40, hanging, as a trailing space does.
  Expect(layout->lines.at(1).width == 20);
  Expect(layout->lines.at(2).width == 20);
}

void TestATabInTextModeIsAnOrdinaryGlyph() {
  Fixture f;
  const auto layout = f.layouter.LayParagraph(
      "a\tb", kSampleBodyId, 1000, BaseDirection::kAuto, TextMode::kText);
  Expect(layout->lines.at(0).width == 30);
}

void TestAControlOtherThanATabIsOneGraphemeDrawnAsTheReplacement() {
  Fixture f;
  for (const std::string &text : {std::string("a\x01"
                                              "b"),
                                  std::string("a\x7f"
                                              "b"),
                                  std::string("a\r"
                                              "b")}) {
    f.shaper.ForgetCalls();
    const auto layout = LayArea(f, text);
    Expect(layout->lines.size() == 1);
    Expect(layout->lines.at(0).width == 30);
    ExpectStops(*layout, {{0, 0}, {1, 10}, {2, 20}, {3, 30}});
    Expect(GlyphsOf(layout->lines.at(0)) == 3);
    bool replaced = false;
    for (const auto &call : f.shaper.RunCalls()) {
      Expect(!call.text.contains(text[1]));
      replaced = replaced || call.text == "\xEF\xBF\xBD";
    }
    Expect(replaced);
  }
}

void TestACarriageReturnIsNotALineBreakInAreaModeButIsInTextMode() {
  Fixture f;
  Expect(LayArea(f, "a\rb")->lines.size() == 1);
  Expect(f.Lay(Spec("a\rb", TextWrap::kWords), 1000)->lines.size() == 2);
}

void TestTheBaseDirectionIsTheCallers() {
  Fixture f;
  Expect(LayArea(f, "abc", 100)->lines.at(0).x == 0);
  Expect(LayArea(f, "abc", 100, BaseDirection::kRightToLeft)->lines.at(0).x ==
         70);
  Expect(LayArea(f, kAlef + kBet, 100, BaseDirection::kLeftToRight)
             ->lines.at(0)
             .x == 0);
}

void TestTheLineHeightAndTheSpaceAdvanceAreTheFontsOwn() {
  Fixture f;
  Expect(f.layouter.LineHeight(kSampleBodyId) == 16);
  Expect(f.layouter.LineHeight(kSampleTitleId) == 20);
  Expect(f.layouter.SpaceAdvance(kSampleBodyId) == 10);
}

void TestAParagraphIsLaidUncached() {
  Fixture f;
  const auto first = LayArea(f, "abc");
  const auto second = LayArea(f, "abc");
  Expect(first != second);
  Expect(f.layouter.CachedCount() == 0);
  std::size_t shaped = 0;
  for (const auto &call : f.shaper.RunCalls()) {
    shaped += call.text == "abc" ? 1 : 0;
  }
  Expect(shaped == 2);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestATabIsAGapToTheNextStopEveryFourSpaceAdvances();
  TestATabOnAStopGoesToTheNextStop();
  TestATabsGapIsResolvedAsItsLineFills();
  TestATabCountsFromItsOwnVisualLinesStart();
  TestATabInTextModeIsAnOrdinaryGlyph();
  TestAControlOtherThanATabIsOneGraphemeDrawnAsTheReplacement();
  TestACarriageReturnIsNotALineBreakInAreaModeButIsInTextMode();
  TestTheBaseDirectionIsTheCallers();
  TestAParagraphIsLaidUncached();
  TestTheLineHeightAndTheSpaceAdvanceAreTheFontsOwn();
  TestALineOfOnlyBlanksIsLaidOutEmpty();
  TestAnEmptyTextIsOneLineHighAndNoWidth();
  TestOneLineHasItsRunItsWidthAndItsStops();
  TestAMandatoryBreakStartsAParagraphWhateverTheWrap();
  TestLinesAreFilledAtOpportunitiesAndTrailingSpacesHang();
  TestTheLastLinesTrailingSpacesCountInItsWidth();
  TestARunWiderThanTheLineIsCutBetweenGraphemes();
  TestWrapNoneBreaksOnlyAtMandatoryBreaks();
  TestMaxLinesCutsTheLinesOrKeepsThemAllAtZero();
  TestEllipsisEndsTheLastLineAfterTheLastGraphemeThatLeavesRoom();
  TestEllipsisAlsoEndsALineCutByTheBoxsWidthWhenWrapIsNone();
  TestEllipsisNeverSplitsAGrapheme();
  TestEllipsisAloneWhenNothingElseLeavesRoom();
  TestEllipsisAfterMaxLinesEvenWhenTheLastLineFits();
  TestTheEllipsisTakesTheFirstFaceThatMapsIt();
  TestEachRunIsShapedInTheFirstFaceThatMapsItsGraphemes();
  TestAGraphemeNeedsAFaceThatMapsEveryCodePointOfIt();
  TestAGraphemeNoFaceMapsIsDrawnInTheNodesFont();
  TestCodePointsThatNeedNoGlyphDoNotCountAgainstAFace();
  TestAFallbackIsShapedForTheNodesFontAndNoOtherToken();
  TestALineIsAsWideAsItsRunShapedOnceKeepingKerningAcrossSpaces();
  TestShapingIsOneCallForEachRunHoweverManyLinesItFills();
  TestARightToLeftParagraphsCaretIsAfterEachGraphemeAtItsLeftEdge();
  TestStartAndEndFollowTheParagraphsDirection();
  TestEachLineIsAlignedByItsOwnParagraphsDirection();
  TestAMixedLinesRunsAreInVisualOrderAndItsCaretStopsFollowThem();
  TestARightToLeftParagraphWithLatinInItIsOrderedByLevels();
  TestAHitTestFindsTheNearestStop();
  TestCaretXOfAByteIsItsStopsAndTheLastBeforeOthers();
  TestTheWordSegmentsAreTheTextsOwn();
  TestMaxContentIsTheWidestParagraphAndAllTheLines();
  TestALayoutIsSharedForTheSameSpecAndWidth();
  TestTheCacheIsBoundedAndEvictsTheLeastRecentlyUsed();
  TestTheScaleIsTheShapersAndIsKept();
  return check_status();
}
