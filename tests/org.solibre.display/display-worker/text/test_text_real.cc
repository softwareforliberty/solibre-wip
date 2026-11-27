// Covers: toolkit-demo R16, R17, R18, R19, R69
//
// The text layouter over the real libraries and fonts: the conformance files
// again, now through `Lay` (where the lines break, which grapheme boundaries
// the caret stops at, and the order the glyphs of a line are in), and the
// shipped theme's fonts drawing Arabic, Hebrew, Devanagari and Thai in their
// Noto fallbacks, the ellipsis, and an emoji keeping its advance and drawing
// nothing.
#include "core/text_layout.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <limits>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include "../../../support/check.h"
#include "../../../support/cxx/expect.h"
#include "../../drawing/fixtures.h"
#include "../../text/font_files.h"
#include "conformance.h"
#include "core/unicode.h"
#include "drawing/glyphs.h"
#include "drawing/roles.h"
#include "drawing/theme.h"
#include "protocol/app.h"
#include "sys/unicode.h"
#include "text/fonts.h"

// The code points, offsets and counts are the cases' own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::BaseDirection;
using solibre::display::FaceRef;
using solibre::display::FontRole;
using solibre::display::Fonts;
using solibre::display::GlyphMask;
using solibre::display::Resolve;
using solibre::display::ShapedRun;
using solibre::display::TextLayout;
using solibre::display::TextLayouter;
using solibre::display::TextSpec;
using solibre::display::Unicode;
using solibre::display::Variant;
using solibre::display::protocol::app::Overflow;
using solibre::display::protocol::app::TextWrap;
using solibre::display::testing::BidiCase;
using solibre::display::testing::BreakCase;
using solibre::display::testing::ExpectAgreement;
using solibre::display::testing::FakeShaper;
using solibre::display::testing::IsLineEnd;
using solibre::display::testing::kFolder;
using solibre::display::testing::kLineSkips;
using solibre::display::testing::kSampleBodyId;
using solibre::display::testing::ParseBidiCase;
using solibre::display::testing::RunBreakFile;
using solibre::display::testing::ShippedTheme;
using solibre::display::testing::Tally;
using solibre::testing::Expect;

constexpr double kInfinity = std::numeric_limits<double>::infinity();

// The fewest cases each file may run through `Lay`, so one that went missing
// cannot pass for one that agrees.
constexpr std::size_t kLineCases = 7000;
constexpr std::size_t kGraphemeCases = 600;
constexpr std::size_t kBidiCases = 45832;
// The cases the layouter's automatic direction doesn't give the file's: they
// fix the other one. The file has none with a separator before its end.
constexpr std::size_t kBidiOtherDirection = 45875;

// BidiCharacterTest.txt's cases that the layouter takes whole: those whose
// base direction is the one its first strong character gives, which is what a
// text's paragraphs use (the others fix the other one), and holding no
// paragraph separator before their end, where `Lay` starts another paragraph
// and the file has one. The rest are skipped, and the edge's own test, which
// asks for each direction, runs them all.

// The shaper's glyph for a code point at byte `offset` of the whole text, so
// the order of the glyphs of a line tells the order its code points are in.
class OffsetShaper final : public FakeShaper {
 public:
  void SetText(std::string_view text) { text_ = text; }

  solibre::display::ShapedRun ShapeRun(
      FaceRef face, std::string_view text,
      solibre::display::Direction direction,
      solibre::display::Script script) override {
    solibre::display::ShapedRun run =
        FakeShaper::ShapeRun(face, text, direction, script);
    const auto base = static_cast<std::size_t>(text.data() - text_.data());
    for (auto &glyph : run.glyphs) {
      auto mask = std::make_shared<GlyphMask>();
      mask->bearing_x = static_cast<int>(base + glyph.cluster);
      glyph.mask = std::move(mask);
    }
    return run;
  }

 private:
  std::string_view text_;
};

// What a case of a break file lays out as: words wrapping at `width`.
TextSpec WordsSpec(const std::string &text) {
  TextSpec spec;
  spec.text = text;
  spec.font = kSampleBodyId;
  spec.wrap = TextWrap::kWords;
  return spec;
}

// ---- Line breaks ----------------------------------------------------------

// A paragraph of a case: where it starts, its content's end (the terminator
// left out), and the places inside its content a line may end, in bytes.
struct CaseParagraph {
  std::size_t begin = 0;
  std::size_t content_end = 0;
  std::vector<std::size_t> opportunities;
};

// What the file says of the text's paragraphs: each mandatory break, and each
// break before a grapheme boundary of the content, which is where a line can
// end, as the paragraph's segments. The paragraph's end is the last.
std::vector<CaseParagraph> ParagraphsOf(const BreakCase &c,
                                        const std::vector<bool> &graphemes) {
  std::vector<CaseParagraph> paragraphs;
  CaseParagraph current;
  for (std::size_t i = 0; i < c.starts.size(); ++i) {
    const std::size_t next =
        i + 1 < c.starts.size() ? c.starts[i + 1] : c.text.size();
    const bool gap = i + 1 < c.starts.size() && c.breaks[i];
    if (IsLineEnd(c.text, c.starts[i]) && (gap || i + 1 == c.starts.size())) {
      current.content_end = c.starts[i];
      // A carriage return and a line feed end one paragraph between them.
      if (c.text[c.starts[i]] == '\n' && c.starts[i] > current.begin &&
          c.text[c.starts[i] - 1] == '\r') {
        current.content_end = c.starts[i] - 1;
      }
      current.opportunities.push_back(current.content_end);
      paragraphs.push_back(current);
      current = CaseParagraph{next, next, {}};
    } else if (gap && graphemes[next]) {
      current.opportunities.push_back(next);
    }
  }
  if (current.begin < c.text.size() || paragraphs.empty()) {
    current.content_end = c.text.size();
    current.opportunities.push_back(current.content_end);
    paragraphs.push_back(current);
  }
  return paragraphs;
}

// The width of `[begin, end)` in 10 pixels for each code point, its trailing
// graphemes of one space or tab left out.
double Visible(const std::string &text, const std::vector<bool> &graphemes,
               std::size_t begin, std::size_t end) {
  while (end > begin) {
    std::size_t start = end - 1;
    while (start > begin && !graphemes[start]) {
      --start;
    }
    const bool space =
        end - start == 1 && (text[start] == ' ' || text[start] == '\t');
    if (!space) {
      break;
    }
    end = start;
  }
  double width = 0;
  for (std::size_t i = begin; i < end; ++i) {
    width += (static_cast<unsigned char>(text[i]) & 0xC0U) != 0x80U ? 10 : 0;
  }
  return width;
}

// Where the lines of the paragraph begin at width `limit`, filled greedily
// from the segments the file says.
std::vector<std::size_t> LineBegins(const BreakCase &c,
                                    const std::vector<bool> &graphemes,
                                    const CaseParagraph &paragraph,
                                    double limit) {
  std::vector<std::size_t> begins = {paragraph.begin};
  std::size_t start = paragraph.begin;
  std::size_t reach = start;
  for (const std::size_t end : paragraph.opportunities) {
    if (end <= start) {
      continue;
    }
    if (Visible(c.text, graphemes, start, end) > limit && reach > start) {
      begins.push_back(reach);
      start = reach;
    }
    reach = end;
  }
  return begins;
}

double WidestSegment(const BreakCase &c, const std::vector<bool> &graphemes,
                     const std::vector<CaseParagraph> &paragraphs) {
  double widest = 0;
  for (const CaseParagraph &paragraph : paragraphs) {
    std::size_t start = paragraph.begin;
    for (const std::size_t end : paragraph.opportunities) {
      widest = std::max(widest, Visible(c.text, graphemes, start, end));
      start = end;
    }
  }
  return widest;
}

bool LinesBreakWhereUnicodeSays(Unicode &unicode, FakeShaper &shaper,
                                const BreakCase &c) {
  const std::vector<bool> graphemes = unicode.Graphemes(c.text);
  const std::vector<CaseParagraph> paragraphs = ParagraphsOf(c, graphemes);
  const double widest = WidestSegment(c, graphemes, paragraphs);
  TextLayouter layouter(shaper, unicode, 1);
  for (const double limit : {widest, widest + 10}) {
    std::vector<std::size_t> wanted;
    for (const CaseParagraph &paragraph : paragraphs) {
      const auto begins = LineBegins(c, graphemes, paragraph, limit);
      wanted.insert(wanted.end(), begins.begin(), begins.end());
    }
    std::vector<std::size_t> got;
    for (const auto &line : layouter.Lay(WordsSpec(c.text), limit)->lines) {
      got.push_back(line.begin);
    }
    if (got != wanted) {
      return false;
    }
  }
  return true;
}

void TestLinesBreakWhereUnicodeSaysThroughLay() {
  Unicode unicode;
  FakeShaper shaper;
  const Tally tally = RunBreakFile(
      "LineBreakTest.txt", {std::begin(kLineSkips), std::end(kLineSkips)},
      [&](const BreakCase &c) {
        return LinesBreakWhereUnicodeSays(unicode, shaper, c);
      });
  ExpectAgreement(tally, kLineCases, kLineSkips.size());
}

// ---- Grapheme caret stops --------------------------------------------------

bool StopsAreTheGraphemeBoundaries(Unicode &unicode, FakeShaper &shaper,
                                   const BreakCase &c) {
  // jscpd:ignore-start (cases repeat their setup so each reads alone)
  std::vector<std::size_t> wanted = {0};
  for (std::size_t i = 0; i < c.breaks.size(); ++i) {
    if (c.breaks[i]) {
      wanted.push_back(c.starts[i + 1]);
    }
  }
  // jscpd:ignore-end
  wanted.push_back(c.text.size());
  TextLayouter layouter(shaper, unicode, 1);
  TextSpec spec;
  spec.text = c.text;
  spec.font = kSampleBodyId;
  const auto layout = layouter.Lay(spec, kInfinity);
  std::vector<std::size_t> got;
  for (const auto &stop : layout->stops) {
    got.push_back(stop.byte);
  }
  if (got != wanted) {
    return false;
  }
  // A left-to-right text of one line has its stops 10 pixels for each code
  // point apart.
  const auto paragraph = unicode.Bidi(c.text, BaseDirection::kAuto);
  const bool ends_a_line = std::ranges::any_of(
      c.starts, [&](std::size_t at) { return IsLineEnd(c.text, at); });
  const bool plain =
      std::ranges::all_of(paragraph.levels,
                          [](std::uint8_t l) { return l == 0; }) &&
      !ends_a_line;
  for (std::size_t i = 0; plain && i < layout->stops.size(); ++i) {
    double units = 0;
    for (std::size_t b = 0; b < layout->stops[i].byte; ++b) {
      units +=
          (static_cast<unsigned char>(c.text[b]) & 0xC0U) != 0x80U ? 10 : 0;
    }
    if (layout->stops[i].x != units) {
      return false;
    }
  }
  return true;
}

void TestCaretStopsAreTheGraphemeBoundariesThroughLay() {
  Unicode unicode;
  FakeShaper shaper;
  const Tally tally =
      RunBreakFile("GraphemeBreakTest.txt", {}, [&](const BreakCase &c) {
        return StopsAreTheGraphemeBoundaries(unicode, shaper, c);
      });
  ExpectAgreement(tally, kGraphemeCases, 0);
}

// ---- Bidirectional order ---------------------------------------------------

bool HasSeparatorBeforeItsEnd(const BidiCase &c) {
  for (std::size_t i = 0; i + 1 < c.starts.size(); ++i) {
    if (IsLineEnd(c.text, c.starts[i])) {
      return true;
    }
  }
  return false;
}

// The byte offsets of a layout's glyphs in the order a line shows them.
std::vector<std::size_t> GlyphOrder(const TextLayout &layout) {
  std::vector<std::size_t> order;
  for (const auto &line : layout.lines) {
    for (const auto &run : line.runs) {
      for (const auto &glyph : run.run->glyphs) {
        order.push_back(static_cast<std::size_t>(glyph.mask->bearing_x));
      }
    }
  }
  return order;
}

bool GlyphsAreInTheOrderUnicodeSays(Unicode &unicode, OffsetShaper &shaper,
                                    const BidiCase &c) {
  TextLayouter layouter(shaper, unicode, 1);
  TextSpec spec;
  spec.text = c.text;
  spec.font = kSampleBodyId;
  shaper.SetText(spec.text);
  const auto layout = layouter.Lay(spec, kInfinity);
  std::set<std::size_t> kept;
  std::vector<std::size_t> wanted;
  for (const std::size_t index : c.order) {
    wanted.push_back(c.starts.at(index));
    kept.insert(c.starts.at(index));
  }
  std::vector<std::size_t> got;
  for (const std::size_t offset : GlyphOrder(*layout)) {
    if (kept.contains(offset)) {
      got.push_back(offset);
    }
  }
  return got == wanted;
}

void TestGlyphsAreInUnicodesVisualOrderThroughLay() {
  Unicode unicode;
  OffsetShaper shaper;
  std::ifstream file(std::string(kFolder) + "BidiCharacterTest.txt");
  Expect(file.is_open());
  std::size_t run = 0;
  std::size_t separators = 0;
  // jscpd:ignore-start (cases repeat their setup so each reads alone)
  std::size_t other_direction = 0;
  std::size_t number = 0;
  std::vector<std::size_t> differ;
  std::string line;
  while (std::getline(file, line)) {
    ++number;
    const auto parsed = ParseBidiCase(line);
    if (!parsed) {
      continue;
    }
    // jscpd:ignore-end
    if (HasSeparatorBeforeItsEnd(*parsed)) {
      ++separators;
      continue;
    }
    if (unicode.Bidi(parsed->text, BaseDirection::kAuto).base_level !=
        parsed->base_level) {
      ++other_direction;
      continue;
    }
    ++run;
    if (!GlyphsAreInTheOrderUnicodeSays(unicode, shaper, *parsed)) {
      differ.push_back(number);
    }
  }
  std::string lines;
  for (const std::size_t at : differ) {
    lines += " " + std::to_string(at);
  }
  Expect(differ.empty(), "cases differ:" + lines);
  Expect(run == kBidiCases);
  Expect(other_direction == kBidiOtherDirection);
  Expect(separators == 0);
}

// ---- The shipped fonts
// -------------------------------------------------------

// The shipped theme's fonts, the real Unicode edge and a layouter over them.
class RealText {
 public:
  RealText()
      : theme_(ShippedTheme()),
        files_(solibre::display::testing::MemoryFonts::Vendored(theme_)),
        fonts_(Open(theme_, files_)),
        layouter_(fonts_, unicode_, 1),
        body_(Resolve(theme_, Variant::kLight).IdOf(FontRole::kBody)) {}

  std::shared_ptr<const TextLayout> Lay(std::string text, double width,
                                        TextWrap wrap = TextWrap::kWords,
                                        Overflow overflow = Overflow::kClip) {
    TextSpec spec;
    spec.text = std::move(text);
    spec.font = body_;
    spec.wrap = wrap;
    spec.overflow = overflow;
    return layouter_.Lay(spec, width);
  }

  Fonts &GetFonts() { return fonts_; }
  [[nodiscard]] solibre::display::FontId Body() const { return body_; }

 private:
  static Fonts Open(const solibre::display::Theme &theme,
                    solibre::display::testing::MemoryFonts &files) {
    auto fonts = Fonts::Load(theme, 1, files);
    Expect(fonts.has_value());
    return std::move(*fonts);
  }

  solibre::display::Theme theme_;
  solibre::display::testing::MemoryFonts files_;
  Fonts fonts_;
  Unicode unicode_;
  TextLayouter layouter_;
  solibre::display::FontId body_;
};

std::uint64_t Ink(const GlyphMask &mask) {
  std::uint64_t total = 0;
  for (const std::uint8_t byte : mask.coverage) {
    total += byte;
  }
  return total;
}

// The glyph masks of a layout's runs, in order.
std::vector<std::shared_ptr<const GlyphMask>> MasksOf(
    const TextLayout &layout) {
  std::vector<std::shared_ptr<const GlyphMask>> masks;
  for (const auto &line : layout.lines) {
    for (const auto &run : line.runs) {
      for (const auto &glyph : run.run->glyphs) {
        masks.push_back(glyph.mask);
      }
    }
  }
  return masks;
}

// Whether the text is drawn with ink in glyphs of its own, not the node's
// font's
// `.notdef`, which Inter gives a code point it lacks.
void ExpectDrawnInAFallback(RealText &real, const std::string &text,
                            const std::string &one_letter) {
  const auto notdef =
      real.GetFonts().Shape(real.Body(), one_letter).glyphs.at(0).mask;
  const auto layout = real.Lay(text, kInfinity);
  const auto masks = MasksOf(*layout);
  Expect(masks.size() >= 3);
  std::set<const GlyphMask *> distinct;
  for (const auto &mask : masks) {
    Expect(mask != notdef);
    distinct.insert(mask.get());
  }
  Expect(distinct.size() >= 3);
  const bool any_ink = std::ranges::any_of(
      masks, [](const auto &mask) { return Ink(*mask) > 0; });
  Expect(any_ink);
  Expect(layout->lines.at(0).width > 20);
}

void TestArabicHebrewDevanagariAndThaiAreDrawnInTheirNotoFonts() {
  RealText real;
  ExpectDrawnInAFallback(real, "\xD9\x85\xD8\xB1\xD8\xAD\xD8\xA8\xD8\xA7",
                         "\xD8\xA7");  // Arabic
  ExpectDrawnInAFallback(real, "\xD7\xA9\xD7\x9C\xD7\x95\xD7\x9D",
                         "\xD7\x90");  // Hebrew
  ExpectDrawnInAFallback(real,
                         "\xE0\xA4\xA8\xE0\xA4\xAE\xE0\xA4\xB8\xE0\xA5\x8D\xE0"
                         "\xA4\xA4\xE0\xA5\x87",
                         "\xE0\xA4\x95");  // Devanagari
  ExpectDrawnInAFallback(real,
                         "\xE0\xB8\xAA\xE0\xB8\xA7\xE0\xB8\xB1\xE0\xB8\xAA\xE0"
                         "\xB8\x94\xE0\xB8\xB5",
                         "\xE0\xB8\x81");  // Thai
}

void TestARightToLeftLinesCaretRunsFromItsRightEdgeInTheRealFonts() {
  RealText real;
  const auto layout = real.Lay("\xD7\xA9\xD7\x9C\xD7\x95\xD7\x9D", kInfinity);
  Expect(layout->stops.size() == 5);
  for (std::size_t i = 1; i < layout->stops.size(); ++i) {
    Expect(layout->stops[i].x < layout->stops[i - 1].x);
  }
  Expect(layout->stops.front().x == layout->lines.at(0).width);
  Expect(layout->stops.back().x == 0);
}

void TestTheEllipsisIsTheFontsOwnGlyph() {
  RealText real;
  const std::string text = "Hello wide world, it is long";
  const auto whole = real.Lay(text, kInfinity, TextWrap::kNone);
  const auto cut = real.Lay(text, 80, TextWrap::kNone, Overflow::kEllipsis);
  Expect(cut->lines.at(0).width <= 80);
  Expect(cut->lines.at(0).width < whole->lines.at(0).width);
  const auto ellipsis = real.GetFonts().ShapeRun(
      FaceRef{real.Body(), std::nullopt}, "\xE2\x80\xA6",
      solibre::display::Direction::kLeftToRight, 0);
  const auto &runs = cut->lines.at(0).runs;
  Expect(runs.size() >= 2);
  Expect(runs.back().run->glyphs.size() == 1);
  Expect(runs.back().run->glyphs.at(0).mask == ellipsis.glyphs.at(0).mask);
  Expect(runs.back().run->advance == ellipsis.advance);
}

void TestAnEmojiKeepsNotoColorEmojisAdvanceAndDrawsNothing() {
  RealText real;
  const std::string text =
      "a\xF0\x9F\x98\x80"
      "b";
  const auto layout = real.Lay(text, kInfinity);
  const auto &runs = layout->lines.at(0).runs;
  Expect(runs.size() == 3);
  // The emoji font's fallback: the last of the shipped theme's six.
  const auto emoji =
      real.GetFonts().ShapeRun(FaceRef{real.Body(), 5}, "\xF0\x9F\x98\x80",
                               solibre::display::Direction::kLeftToRight, 0);
  Expect(emoji.advance > 8);
  Expect(runs.at(1).run->glyphs.size() == 1);
  Expect(runs.at(1).run->advance == emoji.advance);
  Expect(runs.at(1).run->glyphs.at(0).mask->width == 0);
  Expect(Ink(*runs.at(1).run->glyphs.at(0).mask) == 0);
  Expect(layout->lines.at(0).width ==
         runs.at(0).run->advance + emoji.advance + runs.at(2).run->advance);
}

void TestKerningIsKeptAcrossSpaces() {
  RealText real;
  const std::string text = "To Ta Wa";
  const auto layout = real.Lay(text, kInfinity);
  const ShapedRun whole =
      real.GetFonts().ShapeRun(FaceRef{real.Body(), std::nullopt}, text,
                               solibre::display::Direction::kLeftToRight, 0);
  Expect(layout->lines.at(0).runs.size() == 1);
  Expect(std::abs(layout->lines.at(0).width - whole.advance) < 1e-9);
  Expect(std::abs(layout->lines.at(0).runs.at(0).run->advance - whole.advance) <
         1e-9);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestLinesBreakWhereUnicodeSaysThroughLay();
  TestCaretStopsAreTheGraphemeBoundariesThroughLay();
  TestGlyphsAreInUnicodesVisualOrderThroughLay();
  TestArabicHebrewDevanagariAndThaiAreDrawnInTheirNotoFonts();
  TestARightToLeftLinesCaretRunsFromItsRightEdgeInTheRealFonts();
  TestTheEllipsisIsTheFontsOwnGlyph();
  TestAnEmojiKeepsNotoColorEmojisAdvanceAndDrawsNothing();
  TestKerningIsKeptAcrossSpaces();
  return check_status();
}
