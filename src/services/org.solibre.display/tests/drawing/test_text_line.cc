// Covers: scene-workers R25, R26, R36
//
// One line of text in a box: where its baseline and its left end fall for
// each alignment, the clip it is given, and the colour.
#include "drawing/text_line.h"

#include <cstddef>
#include <memory>
#include <optional>

#include "../../../../../tests/support/check.h"
#include "drawing/colour.h"
#include "drawing/draw_list.h"
#include "drawing/geometry.h"
#include "drawing/glyphs.h"

// The numbers are the cases' pixel sizes.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::Align;
using solibre::display::Colour;
using solibre::display::DrawGlyphs;
using solibre::display::DrawList;
using solibre::display::DrawTextLine;
using solibre::display::GlyphMask;
using solibre::display::GlyphRun;
using solibre::display::PixelRect;
using solibre::display::RectF;

constexpr Colour kInk{.red = 9, .green = 8, .blue = 7, .alpha = 255};

// A run of two glyphs, 40 pixels wide, 20 high above the baseline and 5
// below it.
GlyphRun Run() {
  const auto mask = std::make_shared<GlyphMask>();
  mask->width = 8;
  mask->height = 10;
  GlyphRun run;
  run.glyphs.push_back({.mask = mask, .x = 0, .y = 0});
  run.glyphs.push_back({.mask = mask, .x = 20, .y = 0});
  run.ascender = 20;
  run.descender = -5;
  run.advance = 40;
  return run;
}

const DrawGlyphs &Only(const DrawList &list) {
  CHECK(list.size() == 1);
  return std::get<DrawGlyphs>(list.at(0));
}

void TestAStartLineBeginsAtTheBoxsLeft() {
  DrawList list;
  DrawTextLine(list, Run(),
               RectF{.x = 10, .y = 100, .width = 200, .height = 25},
               Align::kStart, kInk, std::nullopt);
  CHECK(Only(list).origin.x == 10);
}

void TestACentreLineHasItsAdvanceCentredOnTheBoxsWidth() {
  DrawList list;
  DrawTextLine(list, Run(),
               RectF{.x = 10, .y = 100, .width = 200, .height = 25},
               Align::kCentre, kInk, std::nullopt);
  // (200 - 40) / 2 from the left.
  CHECK(Only(list).origin.x == 90);
}

void TestALineWiderThanItsBoxCentresPastItsLeftEdge() {
  DrawList list;
  DrawTextLine(list, Run(), RectF{.x = 10, .y = 100, .width = 30, .height = 25},
               Align::kCentre, kInk, std::nullopt);
  CHECK(Only(list).origin.x == 5);
}

void TestTheLineIsCentredOnTheBoxsHeightWithItsBaselineAnAscenderDown() {
  DrawList list;
  // The line is 25 high (20 and 5): a box 25 high puts the baseline 20 below
  // its top, a box 35 high 5 lower.
  DrawTextLine(list, Run(), RectF{.x = 0, .y = 100, .width = 50, .height = 25},
               Align::kStart, kInk, std::nullopt);
  DrawTextLine(list, Run(), RectF{.x = 0, .y = 100, .width = 50, .height = 35},
               Align::kStart, kInk, std::nullopt);
  CHECK(std::get<DrawGlyphs>(list.at(0)).origin.y == 120);
  CHECK(std::get<DrawGlyphs>(list.at(1)).origin.y == 125);
}

void TestABoxShorterThanTheLineCentresItAboveAndBelow() {
  DrawList list;
  DrawTextLine(list, Run(), RectF{.x = 0, .y = 100, .width = 50, .height = 15},
               Align::kStart, kInk, std::nullopt);
  CHECK(Only(list).origin.y == 115);
}

void TestTheColourClipAndGlyphsAreTheCallers() {
  DrawList list;
  const GlyphRun run = Run();
  DrawTextLine(list, run, RectF{.x = 0, .y = 0, .width = 50, .height = 25},
               Align::kStart, kInk,
               PixelRect{.x = 1, .y = 2, .width = 3, .height = 4});
  const DrawGlyphs &glyphs = Only(list);
  CHECK(glyphs.colour == kInk);
  CHECK(glyphs.clip == (PixelRect{1, 2, 3, 4}));
  CHECK(glyphs.run != nullptr);
  if (glyphs.run != nullptr) {
    CHECK(glyphs.run->glyphs.size() == run.glyphs.size());
    CHECK(glyphs.run->advance == run.advance);
    CHECK(glyphs.run->glyphs.at(1).mask == run.glyphs.at(1).mask);
  }
}

void TestAnEmptyLineStillAddsItsCommandAndKeepsNoClipWhenGivenNone() {
  DrawList list;
  DrawTextLine(list, GlyphRun{},
               RectF{.x = 0, .y = 0, .width = 50, .height = 25}, Align::kStart,
               kInk, std::nullopt);
  CHECK(!Only(list).clip.has_value());
  CHECK(Only(list).Bounds().Empty());
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestAStartLineBeginsAtTheBoxsLeft();
  TestACentreLineHasItsAdvanceCentredOnTheBoxsWidth();
  TestALineWiderThanItsBoxCentresPastItsLeftEdge();
  TestTheLineIsCentredOnTheBoxsHeightWithItsBaselineAnAscenderDown();
  TestABoxShorterThanTheLineCentresItAboveAndBelow();
  TestTheColourClipAndGlyphsAreTheCallers();
  TestAnEmptyLineStillAddsItsCommandAndKeepsNoClipWhenGivenNone();
  return check_status();
}
