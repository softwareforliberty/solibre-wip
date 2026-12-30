// Covers: toolkit-demo R19
//
// Shaping a run of one face, script and direction with the shipped fonts: the
// glyphs' clusters and advances, the fallback faces at their token's size and
// weight, what a face covers, a colour face's advance without masks, and a
// script tag reaching HarfBuzz.
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "drawing/glyphs.h"
#include "drawing/theme.h"
#include "font_files.h"
#include "text/fonts.h"

// The sizes, code points and counts are the cases' own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::Direction;
using solibre::display::FontRef;
using solibre::display::Fonts;
using solibre::display::FontToken;
using solibre::display::Script;
using solibre::display::ShapedRun;
using solibre::display::Theme;
using Loaded = solibre::display::testing::LoadedFonts;
using solibre::display::testing::MemoryFonts;
using solibre::display::testing::ReadVendored;
using solibre::display::testing::ThemeOfFonts;
using solibre::testing::Expect;

const FontRef kInter{.bundle = "me.rsms.inter", .file = "InterVariable.ttf"};
const std::string kNoto = "io.github.notofonts.noto-sans";

// The shipped theme's fallbacks, in its order.
const std::vector<FontRef> kFallbacks = {
    {.bundle = kNoto, .file = "NotoSans[wdth,wght].ttf"},
    {.bundle = kNoto, .file = "NotoSansArabic[wdth,wght].ttf"},
    {.bundle = kNoto, .file = "NotoSansHebrew[wdth,wght].ttf"},
    {.bundle = kNoto, .file = "NotoSansDevanagari[wdth,wght].ttf"},
    {.bundle = kNoto, .file = "NotoSansThai[wdth,wght].ttf"},
    {.bundle = "com.google.noto-color-emoji", .file = "Noto-COLRv1.ttf"}};
constexpr std::size_t kLatin = 0;
constexpr std::size_t kArabic = 1;
constexpr std::size_t kHebrew = 2;
constexpr std::size_t kDevanagari = 3;
constexpr std::size_t kEmoji = 5;

// The tokens' ids: their places among the sorted names.
constexpr std::size_t kBody = 0;
constexpr std::size_t kTitle = 1;

constexpr Script Tag(char a, char b, char c, char d) {
  return (static_cast<Script>(a) << 24U) | (static_cast<Script>(b) << 16U) |
         (static_cast<Script>(c) << 8U) | static_cast<Script>(d);
}

Theme WithFallbacks() {
  return ThemeOfFonts(
      {FontToken{.name = "title", .ref = kInter, .size = 24, .weight = 700},
       FontToken{.name = "body", .ref = kInter, .size = 14, .weight = 400}},
      kFallbacks);
}

// The fonts of the theme with every fallback, loaded once.
Fonts &Shared() {
  static Loaded loaded(WithFallbacks());
  return loaded.Get();
}

double SumOfAdvances(const ShapedRun &run) {
  double sum = 0;
  for (const auto &glyph : run.glyphs) {
    sum += glyph.advance;
  }
  return sum;
}

void TestALatinRunHasOneGlyphForEachLetterWithItsClusterAndAdvance() {
  const ShapedRun run =
      Shared().ShapeRun({.token = kBody, .fallback = std::nullopt}, "Hello",
                        Direction::kLeftToRight, Tag('L', 'a', 't', 'n'));
  Expect(run.glyphs.size() == 5);
  for (std::size_t i = 0; i < run.glyphs.size(); ++i) {
    Expect(run.glyphs.at(i).cluster == i);
    Expect(run.glyphs.at(i).advance > 0);
    Expect(run.glyphs.at(i).mask != nullptr);
  }
  Expect(run.glyphs.at(0).mask->width > 0);
  Expect(std::abs(SumOfAdvances(run) - run.advance) < 1e-9);
  // The core's `Shape` is the same text as one line.
  Expect(std::abs(Shared().Shape(kBody, "Hello").advance - run.advance) < 1e-9);
}

void TestAClusterIsAByteOffsetOfTheRunsText() {
  // "é" is two bytes, "中" three.
  const ShapedRun run =
      Shared().ShapeRun({.token = kBody, .fallback = std::nullopt},
                        "a\xC3\xA9"
                        "b",
                        Direction::kLeftToRight, 0);
  Expect(run.glyphs.size() == 3);
  Expect(run.glyphs.at(0).cluster == 0);
  Expect(run.glyphs.at(1).cluster == 1);
  Expect(run.glyphs.at(2).cluster == 3);
}

void TestAnEmptyTextOrAFaceOfNoFontIsAnEmptyRun() {
  Expect(Shared()
             .ShapeRun({.token = kBody, .fallback = std::nullopt}, "",
                       Direction::kLeftToRight, 0)
             .glyphs.empty());
  const ShapedRun no_token =
      Shared().ShapeRun({.token = 99, .fallback = std::nullopt}, "Hi",
                        Direction::kLeftToRight, 0);
  Expect(no_token.glyphs.empty());
  Expect(no_token.advance == 0);
  Expect(Shared()
             .ShapeRun({.token = kBody, .fallback = 6}, "Hi",
                       Direction::kLeftToRight, 0)
             .glyphs.empty());
  Expect(!Shared().Covers({.token = 99, .fallback = std::nullopt}, U'a'));
  Expect(!Shared().Covers({.token = kBody, .fallback = 6}, U'a'));
}

void TestARightToLeftRunGivesItsGlyphsLeftToRightWithDecreasingClusters() {
  // Four Hebrew letters of two bytes each.
  const std::string text = "\xD7\xA9\xD7\x9C\xD7\x95\xD7\x9D";
  const ShapedRun run =
      Shared().ShapeRun({.token = kBody, .fallback = kHebrew}, text,
                        Direction::kRightToLeft, Tag('H', 'e', 'b', 'r'));
  Expect(run.glyphs.size() == 4);
  Expect(run.glyphs.at(0).cluster == 6);
  Expect(run.glyphs.at(1).cluster == 4);
  Expect(run.glyphs.at(2).cluster == 2);
  Expect(run.glyphs.at(3).cluster == 0);
  Expect(std::abs(SumOfAdvances(run) - run.advance) < 1e-9);
  Expect(run.advance > 20);
}

void TestAFaceCoversTheCodePointsItMapsAndNoOthers() {
  Expect(Shared().Covers({.token = kBody, .fallback = std::nullopt}, U'A'));
  Expect(!Shared().Covers({.token = kBody, .fallback = std::nullopt},
                          0x0627));  // Arabic alef
  Expect(Shared().Covers({.token = kBody, .fallback = kArabic}, 0x0627));
  Expect(!Shared().Covers({.token = kBody, .fallback = kLatin},
                          0x05D0));  // Hebrew alef
  Expect(Shared().Covers({.token = kBody, .fallback = kHebrew}, 0x05D0));
  Expect(Shared().Covers({.token = kBody, .fallback = kDevanagari},
                         0x0915));  // ka
  Expect(!Shared().Covers({.token = kBody, .fallback = std::nullopt},
                          0x1F600));  // an emoji
  Expect(Shared().Covers({.token = kBody, .fallback = kEmoji}, 0x1F600));
  Expect(!Shared().Covers({.token = kBody, .fallback = kEmoji}, U'A'));
}

void TestAFallbackIsShapedAtItsTokensSizeAndWeight() {
  // The same file as a token of its own at the title's size and weight.
  Loaded as_token(ThemeOfFonts(
      {FontToken{.name = "title",
                 .ref = kFallbacks.front(),
                 .size = 24,
                 .weight = 700},
       FontToken{.name = "body", .ref = kInter, .size = 14, .weight = 400}}));
  const ShapedRun expected =
      as_token.Get().ShapeRun({.token = 1, .fallback = std::nullopt}, "Hello",
                              Direction::kLeftToRight, 0);
  const ShapedRun title =
      Shared().ShapeRun({.token = kTitle, .fallback = kLatin}, "Hello",
                        Direction::kLeftToRight, 0);
  const ShapedRun body = Shared().ShapeRun({.token = kBody, .fallback = kLatin},
                                           "Hello", Direction::kLeftToRight, 0);
  Expect(std::abs(title.advance - expected.advance) < 1e-9);
  Expect(title.advance > body.advance * 1.5);
  Expect(Shared().Metrics(kTitle).ascender > Shared().Metrics(kBody).ascender);
}

void TestAColourFaceGivesItsAdvancesAndNoMasks() {
  const ShapedRun run =
      Shared().ShapeRun({.token = kBody, .fallback = kEmoji},
                        "\xF0\x9F\x98\x80", Direction::kLeftToRight, 0);
  Expect(run.glyphs.size() == 1);
  Expect(run.glyphs.at(0).cluster == 0);
  Expect(run.glyphs.at(0).advance > 8);
  Expect(run.advance == run.glyphs.at(0).advance);
  const auto &mask = run.glyphs.at(0).mask;
  const bool has_ink = mask != nullptr && mask->width > 0;
  Expect(!has_ink);
}

void TestAScriptTagReachesHarfBuzz() {
  // ka, virama, ssa: Devanagari forms one conjunct; set as another script
  // each is a glyph of its own.
  const std::string text = "\xE0\xA4\x95\xE0\xA5\x8D\xE0\xA4\xB7";
  const ShapedRun devanagari =
      Shared().ShapeRun({.token = kBody, .fallback = kDevanagari}, text,
                        Direction::kLeftToRight, Tag('D', 'e', 'v', 'a'));
  const ShapedRun latin =
      Shared().ShapeRun({.token = kBody, .fallback = kDevanagari}, text,
                        Direction::kLeftToRight, Tag('L', 'a', 't', 'n'));
  Expect(devanagari.glyphs.size() < 3);
  Expect(latin.glyphs.size() == 3);
}

void TestMetricsAreTheTokensLine() {
  const auto body = Shared().Metrics(kBody);
  const auto title = Shared().Metrics(kTitle);
  Expect(body.ascender > 8);
  Expect(body.descender < 0);
  Expect(title.ascender > body.ascender * 1.5);
  const auto run = Shared().Shape(kBody, "x");
  Expect(body.ascender == run.ascender);
  Expect(body.descender == run.descender);
  Expect(Shared().Metrics(99).ascender == 0);
}

void TestTwoFacesOfOneFileSizeAndWeightShareTheirMasks() {
  Loaded loaded(ThemeOfFonts(
      {FontToken{.name = "alpha", .ref = kInter, .size = 14, .weight = 400},
       FontToken{.name = "beta", .ref = kInter, .size = 14, .weight = 400}}));
  const auto a = loaded.Get().ShapeRun({.token = 0, .fallback = std::nullopt},
                                       "a", Direction::kLeftToRight, 0);
  const auto b = loaded.Get().ShapeRun({.token = 1, .fallback = std::nullopt},
                                       "a", Direction::kLeftToRight, 0);
  Expect(a.glyphs.at(0).mask == b.glyphs.at(0).mask);
  Expect(a.glyphs.at(0).mask == loaded.Get().Shape(0, "a").glyphs.at(0).mask);
}

void TestTheFallbackCountIsTheThemes() {
  Expect(Shared().FallbackCount() == 6);
  Loaded none(ThemeOfFonts(
      {FontToken{.name = "body", .ref = kInter, .size = 14, .weight = 400}}));
  Expect(none.Get().FallbackCount() == 0);
}

void TestAFallbackFileThatIsNotAFontNamesItsFallbackNode() {
  const Theme theme = ThemeOfFonts(
      {FontToken{.name = "body", .ref = kInter, .size = 14, .weight = 400}},
      {kFallbacks.at(0), kFallbacks.at(1)});
  MemoryFonts files({{"inter", ReadVendored(kInter)},
                     {"noto", ReadVendored(kFallbacks.at(0))},
                     {"bad.ttf", std::vector<std::uint8_t>(64, 'x')}});
  const auto fonts = Fonts::Load(theme, 1, files);
  Expect(!fonts.has_value());
  if (!fonts.has_value()) {
    Expect(fonts.error().token == "fallback 2");
    Expect(fonts.error().path == "bad.ttf");
  }
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestALatinRunHasOneGlyphForEachLetterWithItsClusterAndAdvance();
  TestAClusterIsAByteOffsetOfTheRunsText();
  TestAnEmptyTextOrAFaceOfNoFontIsAnEmptyRun();
  TestARightToLeftRunGivesItsGlyphsLeftToRightWithDecreasingClusters();
  TestAFaceCoversTheCodePointsItMapsAndNoOthers();
  TestAFallbackIsShapedAtItsTokensSizeAndWeight();
  TestAColourFaceGivesItsAdvancesAndNoMasks();
  TestAScriptTagReachesHarfBuzz();
  TestMetricsAreTheTokensLine();
  TestTwoFacesOfOneFileSizeAndWeightShareTheirMasks();
  TestTheFallbackCountIsTheThemes();
  TestAFallbackFileThatIsNotAFontNamesItsFallbackNode();
  return check_status();
}
