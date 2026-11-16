// Covers: display-core R17, R19, R25
//
// The fonts: loading the two faces of a theme, the failure that names the
// token, and shaping with the vendored Inter at several weights and sizes,
// the glyph for a character the font lacks, and the masks' cache.
#include "text/fonts.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "../../support/check.h"
#include "drawing/draw_list.h"
#include "drawing/geometry.h"
#include "drawing/glyphs.h"
#include "drawing/roles.h"
#include "drawing/theme.h"

// The numbers below are sizes in pixels, weights and glyph counts of the
// cases.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::DrawGlyphs;
using solibre::display::FontRef;
using solibre::display::FontRole;
using solibre::display::Fonts;
using solibre::display::FontToken;
using solibre::display::GlyphMask;
using solibre::display::GlyphRun;
using solibre::display::PixelRect;

// The vendored Inter, a variable font with a `wght` axis.
constexpr const char *kInter =
    "vendor/fonts/me.rsms.inter/src/InterVariable.ttf";

bool Between(double value, double low, double high) {
  return value >= low && value <= high;
}

std::string Locate(const FontRef &ref) {
  return "vendor/fonts/" + ref.bundle + "/src/" + ref.file;
}

std::array<FontToken, 3> Tokens(double title_size = 24,
                                double title_weight = 700,
                                double body_size = 14,
                                double body_weight = 400) {
  const FontRef inter{"me.rsms.inter", "InterVariable.ttf"};
  return {FontToken{"title", inter, title_size, title_weight},
          FontToken{"body", inter, body_size, body_weight},
          FontToken{"window-title", inter, 13, 600}};
}

Fonts Load(const std::array<FontToken, 3> &tokens, double scale = 1) {
  auto fonts = Fonts::Load(tokens, scale, Locate);
  CHECK(fonts.has_value());
  return std::move(*fonts);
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

void TestTheFontsOfATokenAreLoadedFromTheirLocatedFiles() {
  std::vector<FontRef> asked;
  const auto locate = [&](const FontRef &ref) {
    asked.push_back(ref);
    return Locate(ref);
  };
  auto fonts = Fonts::Load(Tokens(), 1, locate);
  CHECK(fonts.has_value());
  CHECK(asked.size() == 3);
  CHECK(asked.at(0).bundle == "me.rsms.inter");
  CHECK(asked.at(0).file == "InterVariable.ttf");
}

void TestAMissingFontFileNamesTheTokenThePathAndTheReason() {
  const auto locate = [](const FontRef &) {
    return std::string("no/such.ttf");
  };
  auto fonts = Fonts::Load(Tokens(), 1, locate);
  CHECK(!fonts.has_value());
  if (!fonts.has_value()) {
    CHECK(fonts.error().token == "title");
    CHECK(fonts.error().path == "no/such.ttf");
    CHECK(fonts.error().reason == "cannot open resource");
  }
}

void TestTheSecondFontsFailureNamesItsToken() {
  const auto locate = [](const FontRef &ref) {
    return ref.file == "InterVariable.ttf" ? std::string(kInter)
                                           : std::string("missing");
  };
  std::array<FontToken, 3> tokens = Tokens();
  tokens.at(1).ref.file = "other.ttf";
  auto fonts = Fonts::Load(tokens, 1, locate);
  CHECK(!fonts.has_value());
  if (!fonts.has_value()) {
    CHECK(fonts.error().token == "body");
    CHECK(fonts.error().path == "missing");
  }
}

void TestAFileThatIsNotAFontNamesTheReason(const std::string &directory) {
  std::string path = directory + "/not-a-font.ttf";
  std::ofstream(path) << "this is not a font";
  const auto locate = [&](const FontRef &) { return path; };
  auto fonts = Fonts::Load(Tokens(), 1, locate);
  CHECK(!fonts.has_value());
  if (!fonts.has_value()) {
    CHECK(fonts.error().reason == "broken file");
  }
}

void TestARunHasOneGlyphForEachLetter() {
  Fonts fonts = Load(Tokens());
  const GlyphRun run = fonts.Shape(FontRole::kBody, "Solibre");
  CHECK(run.glyphs.size() == 7);
  for (std::size_t i = 1; i < run.glyphs.size(); ++i) {
    CHECK(run.glyphs.at(i).x > run.glyphs.at(i - 1).x);
  }
  CHECK(run.glyphs.at(0).mask->width > 0);
  CHECK(run.glyphs.at(0).mask->bearing_y > 8);
}

void TestARunHasTheFontsMetrics() {
  Fonts fonts = Load(Tokens());
  const GlyphRun run = fonts.Shape(FontRole::kBody, "Solibre");
  CHECK(Between(run.ascender, 10, 20));
  CHECK(Between(run.descender, -8, -2));
  CHECK(Between(run.advance, 40, 80));
}

void TestAnEmptyTextHasNoGlyphsAndNoAdvance() {
  Fonts fonts = Load(Tokens());
  const GlyphRun run = fonts.Shape(FontRole::kBody, "");
  CHECK(run.glyphs.empty());
  CHECK(run.advance == 0);
  CHECK(run.ascender > 0);
}

void TestASpaceAdvancesTheLineAndHasNoInk() {
  Fonts fonts = Load(Tokens());
  const GlyphRun run = fonts.Shape(FontRole::kBody, "a b");
  CHECK(run.glyphs.size() == 3);
  CHECK(run.glyphs.at(1).mask->width == 0);
  CHECK(run.glyphs.at(2).x - run.glyphs.at(0).x > 10);
}

void TestTheWeightOfATokenSetsTheWeightAxis() {
  Fonts regular = Load(Tokens(24, 700, 14, 400));
  Fonts bold = Load(Tokens(24, 700, 14, 700));
  const GlyphRun thin = regular.Shape(FontRole::kBody, "Solibre");
  const GlyphRun heavy = bold.Shape(FontRole::kBody, "Solibre");
  CHECK(heavy.advance > thin.advance);
  CHECK(Ink(heavy) > Ink(thin) + (Ink(thin) / 10));
}

void TestAWeightBeyondTheAxisIsCut() {
  Fonts heavy = Load(Tokens(24, 700, 14, 900));
  Fonts past = Load(Tokens(24, 700, 14, 5000));
  CHECK(Ink(heavy.Shape(FontRole::kBody, "Solibre")) ==
        Ink(past.Shape(FontRole::kBody, "Solibre")));
}

void TestTheTwoRolesHaveTheirOwnSizes() {
  Fonts fonts = Load(Tokens(28, 400, 14, 400));
  const GlyphRun title = fonts.Shape(FontRole::kTitle, "Solibre");
  const GlyphRun body = fonts.Shape(FontRole::kBody, "Solibre");
  CHECK(title.advance > body.advance * 1.9);
  CHECK(title.advance < body.advance * 2.1);
  CHECK(title.ascender > body.ascender * 1.8);
}

void TestTheScaleMultipliesTheSize() {
  Fonts one = Load(Tokens(), 1);
  Fonts two = Load(Tokens(), 2);
  Fonts one_and_a_half = Load(Tokens(), 1.5);
  const GlyphRun small = one.Shape(FontRole::kBody, "Solibre");
  const GlyphRun doubled = two.Shape(FontRole::kBody, "Solibre");
  const GlyphRun middle = one_and_a_half.Shape(FontRole::kBody, "Solibre");
  CHECK(doubled.advance > small.advance * 1.95);
  CHECK(doubled.advance < small.advance * 2.05);
  CHECK(middle.advance > small.advance * 1.45);
  CHECK(middle.advance < small.advance * 1.55);
  const int height =
      doubled.glyphs.at(0).mask->height - (small.glyphs.at(0).mask->height * 2);
  CHECK(Between(height, -2, 2));
}

void TestACharacterTheFontLacksIsItsGlyphZero() {
  Fonts fonts = Load(Tokens());
  // Two unassigned code points, which Inter has no glyph for, are both its
  // glyph 0, the same mask, which has ink.
  const GlyphRun first = fonts.Shape(FontRole::kBody, "\xCD\xB8");
  const GlyphRun second = fonts.Shape(FontRole::kBody, "\xCD\xB9");
  CHECK(first.glyphs.size() == 1);
  CHECK(second.glyphs.size() == 1);
  CHECK(first.glyphs.at(0).mask == second.glyphs.at(0).mask);
  CHECK(first.glyphs.at(0).mask->width > 0);
  CHECK(first.advance > 0);
}

void TestAMaskIsMadeOncePerGlyphAndRole() {
  Fonts fonts = Load(Tokens(14, 400, 14, 400));
  const GlyphRun twice = fonts.Shape(FontRole::kBody, "aa");
  CHECK(twice.glyphs.at(0).mask == twice.glyphs.at(1).mask);
  const GlyphRun again = fonts.Shape(FontRole::kBody, "ba");
  CHECK(again.glyphs.at(1).mask == twice.glyphs.at(0).mask);
  const GlyphRun title = fonts.Shape(FontRole::kTitle, "a");
  CHECK(title.glyphs.at(0).mask != twice.glyphs.at(0).mask);
}

void TestTheMasksArePlacedFromThePenAndCutByAClip() {
  Fonts fonts = Load(Tokens());
  auto run =
      std::make_shared<const GlyphRun>(fonts.Shape(FontRole::kBody, "Solibre"));
  const DrawGlyphs whole{run, {10, 30}, {0, 0, 0, 255}, std::nullopt};
  const PixelRect bounds = whole.Bounds();
  CHECK(bounds.x >= 10);
  CHECK(bounds.y < 30);
  CHECK(bounds.Bottom() >= 30);
  const DrawGlyphs clipped{
      run, {10, 30}, {0, 0, 0, 255}, PixelRect{10, 0, 20, 100}};
  CHECK(clipped.Bounds().Right() == 30);
  CHECK(clipped.Bounds().y == bounds.y);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main(int argc, char **argv) {
  const std::span<char *> arguments(argv, static_cast<std::size_t>(argc));
  if (arguments.size() < 2) {
    std::puts("test_fonts needs the scratch folder as its first argument");
    return 1;
  }
  const std::string directory = arguments[1];
  TestTheFontsOfATokenAreLoadedFromTheirLocatedFiles();
  TestAMissingFontFileNamesTheTokenThePathAndTheReason();
  TestTheSecondFontsFailureNamesItsToken();
  TestAFileThatIsNotAFontNamesTheReason(directory);
  TestARunHasOneGlyphForEachLetter();
  TestARunHasTheFontsMetrics();
  TestAnEmptyTextHasNoGlyphsAndNoAdvance();
  TestASpaceAdvancesTheLineAndHasNoInk();
  TestTheWeightOfATokenSetsTheWeightAxis();
  TestAWeightBeyondTheAxisIsCut();
  TestTheTwoRolesHaveTheirOwnSizes();
  TestTheScaleMultipliesTheSize();
  TestACharacterTheFontLacksIsItsGlyphZero();
  TestAMaskIsMadeOncePerGlyphAndRole();
  TestTheMasksArePlacedFromThePenAndCutByAClip();
  return check_status();
}
