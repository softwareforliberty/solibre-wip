// Covers: display-core R17, R19, R25; scene-workers R28, R59
//
// The fonts: opening the files of a theme up front, the failure that names the
// token, and shaping with the vendored Inter at several weights and sizes,
// the glyph for a character the font lacks, and the masks' cache.
#include "text/fonts.h"

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "drawing/draw_list.h"
#include "drawing/geometry.h"
#include "drawing/glyphs.h"
#include "drawing/theme.h"
#include "font_files.h"

// The numbers below are sizes in pixels, weights and glyph counts of the
// cases.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::Direction;
using solibre::display::DrawGlyphs;
using solibre::display::FontRef;
using solibre::display::Fonts;
using solibre::display::FontToken;
using solibre::display::GlyphMask;
using solibre::display::GlyphRun;
// jscpd:ignore-start (each file names the symbols it uses)
using solibre::display::PixelRect;
using solibre::display::ShapedRun;
using solibre::display::Theme;
using Loaded = solibre::display::testing::LoadedFonts;
using solibre::display::testing::MemoryFonts;
using solibre::display::testing::ReadVendored;
using solibre::display::testing::ThemeOfFonts;
// jscpd:ignore-end

// The tokens' ids: their places among the sorted names.
constexpr std::size_t kBody = 0;
constexpr std::size_t kTitle = 1;

bool Between(double value, double low, double high) {
  return value >= low && value <= high;
}

// The vendored Inter, a variable font with a `wght` axis.
const FontRef kInter{.bundle = "me.rsms.inter", .file = "InterVariable.ttf"};

// Another file of Inter's bundle, which the cases give or leave out.
const FontRef kOther{.bundle = "me.rsms.inter", .file = "Other.ttf"};

// The title token: 24 at weight 700 in Inter.
FontToken TitleToken() {
  return FontToken{.name = "title", .ref = kInter, .size = 24, .weight = 700};
}

// The token `named`: 14 at weight 400 in the other file.
FontToken OtherToken(std::string named) {
  return FontToken{
      .name = std::move(named), .ref = kOther, .size = 14, .weight = 400};
}

Theme TokensOf(double title_size = 24, double title_weight = 700,
               double body_size = 14, double body_weight = 400) {
  return ThemeOfFonts(
      {FontToken{.name = "title",
                 .ref = kInter,
                 .size = title_size,
                 .weight = title_weight},
       FontToken{.name = "body",
                 .ref = kInter,
                 .size = body_size,
                 .weight = body_weight},
       FontToken{
           .name = "window-title", .ref = kInter, .size = 13, .weight = 600}});
}

// The default tokens' fonts, loaded once for the cases that only shape text
// with them, since loading Inter is most of what the cases cost.
Fonts &SharedFonts() {
  static Loaded loaded(TokensOf());
  return loaded.Get();
}

// The sum of every glyph's coverage: how much ink a run has.
std::uint64_t Ink(const GlyphRun &run) {
  std::uint64_t total = 0;
  for (const auto &glyph : run.glyphs) {
    for (const std::uint8_t byte : glyph.mask->coverage) {
      total += byte;
    }
  }
  return total;
}

// Bytes that are no font: long enough to be read as one, and none.
std::vector<std::uint8_t> NotAFont() {
  std::vector<std::uint8_t> bytes(64, 'x');
  return bytes;
}

// What loading the theme with these files says.
std::string Says(const Theme &theme, MemoryFonts &files) {
  const auto fonts = Fonts::Load(theme, 1, files);
  if (fonts.has_value()) {
    return "ok";
  }
  return fonts.error().token + " | " + fonts.error().path + " | " +
         fonts.error().reason;
}

// Checks what loading says, showing both texts when they differ.
void ExpectSays(const Theme &theme, MemoryFonts &files,
                std::string_view wanted) {
  const std::string got = Says(theme, files);
  if (got != wanted) {
    std::puts(
        ("got '" + got + "', wanted '" + std::string(wanted) + "'").c_str());
  }
  CHECK(got == wanted);
}

// Covers: text-editor R30: the vendored JetBrains Mono is found as the
// theme's `mono` names it, and loads as a font with 14 at weight 400.
void TestTheVendoredMonoFontIsFoundAndLoads() {
  const FontRef mono{.bundle = "com.jetbrains.mono",
                     .file = "JetBrainsMono[wght].ttf"};
  const Theme theme = ThemeOfFonts(
      {FontToken{.name = "mono", .ref = mono, .size = 14, .weight = 400}});
  const std::vector<std::uint8_t> bytes = ReadVendored(mono);
  CHECK(!bytes.empty());
  MemoryFonts files({{"mono", bytes}});
  CHECK(Fonts::Load(theme, 1, files).has_value());
}

void TestEachFileIsReadOnceUpFrontInTheOrderOfFontFiles() {
  // The title and the window title name one file, the body another: two
  // files, in the order the tokens first name them.
  const Theme theme = ThemeOfFonts(
      {TitleToken(), OtherToken("body"),
       FontToken{
           .name = "window-title", .ref = kInter, .size = 13, .weight = 600}});
  const std::vector<std::uint8_t> inter = ReadVendored(kInter);
  MemoryFonts files({{"first", inter}, {"second", inter}});
  CHECK(Fonts::Load(theme, 1, files).has_value());
  CHECK((files.Asked() == std::vector<std::size_t>{0, 1}));
}

void TestAFileThatIsNotAFontNamesTheTokenThePathAndTheReason() {
  MemoryFonts files({{"/fonts/bad.ttf", NotAFont()}});
  ExpectSays(TokensOf(), files, "title | /fonts/bad.ttf | broken file");
}

void TestAFileThatIsEmptyOrMissingFailsWithItsTokenAndPath() {
  MemoryFonts empty({{"/fonts/empty.ttf", {}}});
  const std::string says = Says(TokensOf(), empty);
  CHECK(says == "title | /fonts/empty.ttf | invalid argument");
  // A source with fewer files than the theme names has none for the second.
  MemoryFonts short_of({{"/fonts/inter.ttf", ReadVendored(kInter)}});
  ExpectSays(ThemeOfFonts({TitleToken(), OtherToken("body")}), short_of,
             "body | no such file | invalid argument");
}

void TestTheFirstFileThatFailsNamesItsToken() {
  MemoryFonts files({{"good", ReadVendored(kInter)}, {"bad.ttf", NotAFont()}});
  ExpectSays(ThemeOfFonts({TitleToken(), OtherToken("body")}), files,
             "body | bad.ttf | broken file");
}

void TestAFileManyTokensNameIsBlamedOnTheOneThatNamesItFirst() {
  // `zeta` comes before `alpha` in the file, though not in sorted order.
  MemoryFonts files({{"good", ReadVendored(kInter)}, {"bad.ttf", NotAFont()}});
  ExpectSays(
      ThemeOfFonts({TitleToken(), OtherToken("zeta"), OtherToken("alpha")}),
      files, "zeta | bad.ttf | broken file");
}

void TestAnIdBeyondTheTokensGivesAnEmptyRun() {
  Loaded loaded(TokensOf());
  const GlyphRun run = loaded.Get().Shape(99, "Solibre");
  CHECK(run.glyphs.empty());
  CHECK(run.advance == 0);
  CHECK(run.ascender == 0);
}

void TestAnIdAtTheEndOfTheTokensGivesAnEmptyRun() {
  // TokensOf names three tokens, so the ids are 0 to 2.
  Loaded loaded(TokensOf());
  CHECK(loaded.Get().Shape(2, "Solibre").glyphs.size() == 7);
  CHECK(loaded.Get().Shape(3, "Solibre").glyphs.empty());
}

// Inter's units per em, in its `head` table, set to another value: the same
// glyphs at another size.
std::vector<std::uint8_t> WithUnitsPerEm(std::vector<std::uint8_t> font,
                                         std::uint16_t units) {
  constexpr std::size_t kTablesAt = 12;
  constexpr std::size_t kRecordSize = 16;
  constexpr std::size_t kOffsetInRecord = 8;
  constexpr std::size_t kUnitsInHead = 18;
  const auto number = [&font](std::size_t at, std::size_t bytes) {
    std::size_t value = 0;
    for (std::size_t i = 0; i < bytes; ++i) {
      value = (value << 8) | font.at(at + i);
    }
    return value;
  };
  const std::size_t count = number(4, 2);
  for (std::size_t i = 0; i < count; ++i) {
    const std::size_t record = kTablesAt + (i * kRecordSize);
    if (number(record, 4) == 0x68656164) {  // "head"
      const std::size_t head = number(record + kOffsetInRecord, 4);
      font.at(head + kUnitsInHead) = static_cast<std::uint8_t>(units >> 8);
      font.at(head + kUnitsInHead + 1) = static_cast<std::uint8_t>(units);
    }
  }
  return font;
}

void TestATokenIsShapedWithTheFileItNames() {
  // The same glyphs at half the units per em are twice as large, so a token
  // reads its own file and not the first.
  const Theme theme = ThemeOfFonts(
      {FontToken{.name = "alpha", .ref = kInter, .size = 14, .weight = 400},
       OtherToken("beta")});
  const std::vector<std::uint8_t> inter = ReadVendored(kInter);
  const std::vector<std::uint8_t> smaller = WithUnitsPerEm(inter, 1024);
  CHECK(smaller != inter);
  MemoryFonts files({{"first", inter}, {"second", smaller}});
  auto fonts = Fonts::Load(theme, 1, files);
  CHECK(fonts.has_value());
  if (fonts) {
    const GlyphRun first = fonts->Shape(0, "Solibre");
    const GlyphRun second = fonts->Shape(1, "Solibre");
    CHECK(second.advance > first.advance * 1.9);
    CHECK(second.advance < first.advance * 2.1);
  }
}

void TestTwoTokensOnOneFileShapeAtTheirOwnSizes() {
  Loaded loaded(TokensOf(28, 400, 14, 400));
  const GlyphRun title = loaded.Get().Shape(kTitle, "Solibre");
  const GlyphRun body = loaded.Get().Shape(kBody, "Solibre");
  CHECK(title.advance > body.advance * 1.9);
  CHECK(loaded.Files().Asked().size() == 1);
}

void TestARunHasOneGlyphForEachLetter() {
  Fonts &fonts = SharedFonts();
  const GlyphRun run = fonts.Shape(kBody, "Solibre");
  CHECK(run.glyphs.size() == 7);
  for (std::size_t i = 1; i < run.glyphs.size(); ++i) {
    CHECK(run.glyphs.at(i).x > run.glyphs.at(i - 1).x);
  }
  CHECK(run.glyphs.at(0).mask->width > 0);
  CHECK(run.glyphs.at(0).mask->bearing_y > 8);
}

void TestARunHasTheFontsMetrics() {
  Fonts &fonts = SharedFonts();
  const GlyphRun run = fonts.Shape(kBody, "Solibre");
  CHECK(Between(run.ascender, 10, 20));
  CHECK(Between(run.descender, -8, -2));
  CHECK(Between(run.advance, 40, 80));
}

void TestAnEmptyTextHasNoGlyphsAndNoAdvance() {
  Fonts &fonts = SharedFonts();
  const GlyphRun run = fonts.Shape(kBody, "");
  CHECK(run.glyphs.empty());
  CHECK(run.advance == 0);
  CHECK(run.ascender > 0);
}

void TestASpaceAdvancesTheLineAndHasNoInk() {
  Fonts &fonts = SharedFonts();
  const GlyphRun run = fonts.Shape(kBody, "a b");
  CHECK(run.glyphs.size() == 3);
  CHECK(run.glyphs.at(1).mask->width == 0);
  CHECK(run.glyphs.at(2).x - run.glyphs.at(0).x > 10);
}

void TestTheWeightOfATokenSetsTheWeightAxis() {
  Loaded regular_loaded(TokensOf(24, 700, 14, 400));
  Fonts &regular = regular_loaded.Get();
  Loaded bold_loaded(TokensOf(24, 700, 14, 700));
  Fonts &bold = bold_loaded.Get();
  const GlyphRun thin = regular.Shape(kBody, "Solibre");
  const GlyphRun heavy = bold.Shape(kBody, "Solibre");
  CHECK(heavy.advance > thin.advance);
  CHECK(Ink(heavy) > Ink(thin) + (Ink(thin) / 10));
}

void TestAWeightBeyondTheAxisIsCut() {
  Loaded heavy_loaded(TokensOf(24, 700, 14, 900));
  Fonts &heavy = heavy_loaded.Get();
  Loaded past_loaded(TokensOf(24, 700, 14, 5000));
  Fonts &past = past_loaded.Get();
  CHECK(Ink(heavy.Shape(kBody, "Solibre")) ==
        Ink(past.Shape(kBody, "Solibre")));
}

void TestTheTwoRolesHaveTheirOwnSizes() {
  Loaded fonts_loaded(TokensOf(28, 400, 14, 400));
  Fonts &fonts = fonts_loaded.Get();
  const GlyphRun title = fonts.Shape(kTitle, "Solibre");
  const GlyphRun body = fonts.Shape(kBody, "Solibre");
  CHECK(title.advance > body.advance * 1.9);
  CHECK(title.advance < body.advance * 2.1);
  CHECK(title.ascender > body.ascender * 1.8);
}

void TestTheScaleMultipliesTheSize() {
  Loaded one_loaded(TokensOf(), 1);
  Fonts &one = one_loaded.Get();
  Loaded two_loaded(TokensOf(), 2);
  Fonts &two = two_loaded.Get();
  Loaded one_and_a_half_loaded(TokensOf(), 1.5);
  Fonts &one_and_a_half = one_and_a_half_loaded.Get();
  const GlyphRun small = one.Shape(kBody, "Solibre");
  const GlyphRun doubled = two.Shape(kBody, "Solibre");
  const GlyphRun middle = one_and_a_half.Shape(kBody, "Solibre");
  CHECK(doubled.advance > small.advance * 1.95);
  CHECK(doubled.advance < small.advance * 2.05);
  CHECK(middle.advance > small.advance * 1.45);
  CHECK(middle.advance < small.advance * 1.55);
  const int height =
      doubled.glyphs.at(0).mask->height - (small.glyphs.at(0).mask->height * 2);
  CHECK(Between(height, -2, 2));
}

void TestACharacterTheFontLacksIsItsGlyphZero() {
  Fonts &fonts = SharedFonts();
  // Two unassigned code points, which Inter has no glyph for, are both its
  // glyph 0, the same mask, which has ink.
  const GlyphRun first = fonts.Shape(kBody, "\xCD\xB8");
  const GlyphRun second = fonts.Shape(kBody, "\xCD\xB9");
  CHECK(first.glyphs.size() == 1);
  CHECK(second.glyphs.size() == 1);
  CHECK(first.glyphs.at(0).mask == second.glyphs.at(0).mask);
  CHECK(first.glyphs.at(0).mask->width > 0);
  CHECK(first.advance > 0);
}

void TestEveryRowOfAMaskIsKept() {
  Loaded fonts_loaded(TokensOf());
  const GlyphRun run = fonts_loaded.Get().Shape(kBody, "Solibre");
  for (const auto &glyph : run.glyphs) {
    const GlyphMask &mask = *glyph.mask;
    CHECK(mask.coverage.size() == static_cast<std::size_t>(mask.width) *
                                      static_cast<std::size_t>(mask.height));
  }
  // The last row of the "l" has ink: the rows are all copied.
  const GlyphMask &l = *run.glyphs.at(3).mask;
  CHECK(l.height > 8);
  const std::size_t last_row = static_cast<std::size_t>(l.height - 1) *
                               static_cast<std::size_t>(l.width);
  std::uint32_t last = 0;
  for (int x = 0; x < l.width; ++x) {
    last += l.coverage.at(last_row + static_cast<std::size_t>(x));
  }
  CHECK(last > 0);
}

// An "x" and two combining acute accents, which Inter has no one glyph for:
// each accent is a glyph of no advance, set over the letter by its offsets,
// the second above the first.
GlyphRun TwoAccentsOnAnX(Fonts &fonts) {
  return fonts.Shape(kBody, "x\xCC\x81\xCC\x81");
}

void TestAMarkIsSetAlongTheLetterByItsHorizontalOffset() {
  Loaded fonts_loaded(TokensOf(28, 400, 28, 400));
  Fonts &fonts = fonts_loaded.Get();
  const GlyphRun marked = TwoAccentsOnAnX(fonts);
  const double letter = fonts.Shape(kBody, "x").advance;
  CHECK(marked.glyphs.size() == 3);
  CHECK(marked.glyphs.at(2).x > marked.glyphs.at(0).x);
  CHECK(marked.glyphs.at(2).x < letter);
  CHECK(marked.advance == letter);
}

void TestTheSecondMarkIsRaisedByItsVerticalOffset() {
  Loaded fonts_loaded(TokensOf(28, 400, 28, 400));
  const GlyphRun marked = TwoAccentsOnAnX(fonts_loaded.Get());
  CHECK(marked.glyphs.size() == 3);
  CHECK(marked.glyphs.at(1).y == 0);
  CHECK(marked.glyphs.at(2).y < -3);
  CHECK(marked.glyphs.at(2).y > -12);
}

void TestAMaskIsMadeOncePerGlyphAndFace() {
  // Tokens of one file, size and weight share a face, so their masks; the
  // title at another size has its own.
  Loaded fonts_loaded(TokensOf(28, 400, 14, 400));
  Fonts &fonts = fonts_loaded.Get();
  const GlyphRun twice = fonts.Shape(kBody, "aa");
  CHECK(twice.glyphs.at(0).mask == twice.glyphs.at(1).mask);
  const GlyphRun again = fonts.Shape(kBody, "ba");
  CHECK(again.glyphs.at(1).mask == twice.glyphs.at(0).mask);
  const GlyphRun title = fonts.Shape(kTitle, "a");
  CHECK(title.glyphs.at(0).mask != twice.glyphs.at(0).mask);
}

void TestTheMasksArePlacedFromThePenAndCutByAClip() {
  Fonts &fonts = SharedFonts();
  const auto run =
      std::make_shared<const GlyphRun>(fonts.Shape(kBody, "Solibre"));
  const DrawGlyphs whole{
      .run = run,
      .origin = {.x = 10, .y = 30},
      .colour = {.red = 0, .green = 0, .blue = 0, .alpha = 255},
      .clip = std::nullopt};
  const PixelRect bounds = whole.Bounds();
  CHECK(bounds.x >= 10);
  CHECK(bounds.y < 30);
  CHECK(bounds.Bottom() >= 30);
  const DrawGlyphs clipped{
      .run = run,
      .origin = {.x = 10, .y = 30},
      .colour = {.red = 0, .green = 0, .blue = 0, .alpha = 255},
      .clip = PixelRect{.x = 10, .y = 0, .width = 20, .height = 100}};
  CHECK(clipped.Bounds().Right() == 30);
  CHECK(clipped.Bounds().y == bounds.y);
}

// Covers: toolkit-demo R19
void TestAFallbackFileThatFailsIsNamedByItsPlaceAmongTheFallbacks() {
  const FontRef first{.bundle = "me.rsms.inter", .file = "First.ttf"};
  const FontRef second{.bundle = "me.rsms.inter", .file = "Second.ttf"};
  const Theme theme = ThemeOfFonts(
      {FontToken{.name = "title", .ref = kInter, .size = 24, .weight = 700}},
      {first, second});
  MemoryFonts first_bad({{"good", ReadVendored(kInter)},
                         {"first.ttf", NotAFont()},
                         {"second", ReadVendored(kInter)}});
  ExpectSays(theme, first_bad, "fallback 1 | first.ttf | broken file");
  MemoryFonts second_bad({{"good", ReadVendored(kInter)},
                          {"first", ReadVendored(kInter)},
                          {"second.ttf", NotAFont()}});
  ExpectSays(theme, second_bad, "fallback 2 | second.ttf | broken file");
}

// Covers: toolkit-demo R19
void TestAFaceCoversWhatItsFileHasAndNoFaceBeyondTheFallbacks() {
  const FontRef fallback{.bundle = "me.rsms.inter", .file = "Fallback.ttf"};
  const Theme theme = ThemeOfFonts(
      {FontToken{.name = "body", .ref = kInter, .size = 14, .weight = 400}},
      {fallback});
  MemoryFonts files(
      {{"inter", ReadVendored(kInter)}, {"fallback", ReadVendored(kInter)}});
  auto loaded = Fonts::Load(theme, 1, files);
  CHECK(loaded.has_value());
  Fonts &fonts = *loaded;
  CHECK(fonts.Covers({kBody, std::nullopt}, U'a'));
  CHECK(!fonts.Covers({kBody, std::nullopt}, U'\u05E9'));
  CHECK(fonts.Covers({kBody, 0}, U'a'));
  CHECK(!fonts.Covers({kBody, 1}, U'a'));
  CHECK(!fonts.Covers({1, std::nullopt}, U'a'));
}

// Covers: toolkit-demo R19
void TestARunOfAFaceIsTheSameTextAsALine() {
  Fonts &fonts = SharedFonts();
  const ShapedRun run =
      fonts.ShapeRun({.token = kBody, .fallback = std::nullopt}, "Hello",
                     Direction::kLeftToRight, 0);
  const GlyphRun line = fonts.Shape(kBody, "Hello");
  CHECK(run.glyphs.size() == 5);
  CHECK(run.advance == line.advance);
  double pen = 0;
  for (std::size_t i = 0; i < run.glyphs.size(); ++i) {
    CHECK(run.glyphs.at(i).x_offset + pen == line.glyphs.at(i).x);
    CHECK(run.glyphs.at(i).cluster == i);
    pen += run.glyphs.at(i).advance;
  }
  CHECK(fonts.ShapeRun({kBody, std::nullopt}, "", Direction::kLeftToRight, 0)
            .glyphs.empty());
  CHECK(fonts.ShapeRun({99, std::nullopt}, "Hello", Direction::kLeftToRight, 0)
            .glyphs.empty());
}

// Covers: toolkit-demo R19
void TestAMarkOfARunIsSetByItsOffsetsAndTheSecondIsRaised() {
  Loaded fonts_loaded(TokensOf(28, 400, 28, 400));
  Fonts &fonts = fonts_loaded.Get();
  const ShapedRun run =
      fonts.ShapeRun({.token = kBody, .fallback = std::nullopt},
                     "x\xCC\x81\xCC\x81", Direction::kLeftToRight, 0);
  const GlyphRun line = TwoAccentsOnAnX(fonts);
  CHECK(run.glyphs.size() == 3);
  CHECK(run.glyphs.at(2).x_offset != 0);
  CHECK(run.glyphs.at(2).x_offset + run.glyphs.at(0).advance ==
        line.glyphs.at(2).x);
  CHECK(run.glyphs.at(2).y_offset < -3);
  CHECK(run.glyphs.at(2).y_offset == line.glyphs.at(2).y);
  CHECK(run.glyphs.at(1).y_offset == 0);
}

// Covers: toolkit-demo R19
void TestARightToLeftRunOfAFaceIsShapedRightToLeft() {
  Fonts &fonts = SharedFonts();
  // Two Latin letters read right to left come out last first.
  const ShapedRun run =
      fonts.ShapeRun({.token = kBody, .fallback = std::nullopt}, "ab",
                     Direction::kRightToLeft, 0);
  CHECK(run.glyphs.size() == 2);
  CHECK(run.glyphs.at(0).cluster == 1);
  CHECK(run.glyphs.at(1).cluster == 0);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestTheVendoredMonoFontIsFoundAndLoads();
  TestEachFileIsReadOnceUpFrontInTheOrderOfFontFiles();
  TestAFileThatIsNotAFontNamesTheTokenThePathAndTheReason();
  TestAFileThatIsEmptyOrMissingFailsWithItsTokenAndPath();
  TestTheFirstFileThatFailsNamesItsToken();
  TestAFileManyTokensNameIsBlamedOnTheOneThatNamesItFirst();
  TestAnIdBeyondTheTokensGivesAnEmptyRun();
  TestAnIdAtTheEndOfTheTokensGivesAnEmptyRun();
  TestATokenIsShapedWithTheFileItNames();
  TestTwoTokensOnOneFileShapeAtTheirOwnSizes();
  TestARunHasOneGlyphForEachLetter();
  TestARunHasTheFontsMetrics();
  TestAnEmptyTextHasNoGlyphsAndNoAdvance();
  TestASpaceAdvancesTheLineAndHasNoInk();
  TestTheWeightOfATokenSetsTheWeightAxis();
  TestAWeightBeyondTheAxisIsCut();
  TestTheTwoRolesHaveTheirOwnSizes();
  TestTheScaleMultipliesTheSize();
  TestACharacterTheFontLacksIsItsGlyphZero();
  TestEveryRowOfAMaskIsKept();
  TestAMarkIsSetAlongTheLetterByItsHorizontalOffset();
  TestTheSecondMarkIsRaisedByItsVerticalOffset();
  TestAMaskIsMadeOncePerGlyphAndFace();
  TestTheMasksArePlacedFromThePenAndCutByAClip();
  TestAFallbackFileThatFailsIsNamedByItsPlaceAmongTheFallbacks();
  TestAFaceCoversWhatItsFileHasAndNoFaceBeyondTheFallbacks();
  TestARunOfAFaceIsTheSameTextAsALine();
  TestAMarkOfARunIsSetByItsOffsetsAndTheSecondIsRaised();
  TestARightToLeftRunOfAFaceIsShapedRightToLeft();
  return check_status();
}
