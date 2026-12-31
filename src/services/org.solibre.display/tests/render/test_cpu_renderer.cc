// Covers: display-core R26, R27, R28, R41, R25; desktop R41; canvas-slider R25
//
// The CPU renderer: fills with anti-aliased edges, integer source-over
// blending, the region and clip it draws inside, the commands it skips, and
// the reference images of the fill, blend and damage cases.
#include "render/cpu_renderer.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../display-core/pixel_leases.h"
#include "../drawing/fixtures.h"
#include "../text/font_files.h"
#include "display-core/core/cursors.h"
#include "display-core/core/decorations.h"
#include "display-core/core/scene.h"
#include "display-core/core/session.h"
#include "display-core/core/windows.h"
#include "drawing/colour.h"
#include "drawing/draw_list.h"
#include "drawing/geometry.h"
#include "drawing/glyphs.h"
#include "drawing/roles.h"
#include "drawing/theme.h"
#include "reference.h"
#include "text/fonts.h"

// The numbers below are pixel coordinates and channel values of the cases.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::Colour;
using solibre::display::ColourRole;
using solibre::display::CpuRenderer;
using solibre::display::CursorShape;
using solibre::display::DrawCursor;
using solibre::display::DrawDecorations;
using solibre::display::DrawGlyphs;
using solibre::display::DrawImage;
using solibre::display::DrawList;
using solibre::display::DrawScene;
using solibre::display::FillPolygon;
using solibre::display::FillRect;
using solibre::display::FillRoundedRect;
using solibre::display::Fonts;
using solibre::display::FontToken;
using solibre::display::Frame;
using solibre::display::FrameOf;
using solibre::display::GlyphRun;
using solibre::display::PixelRect;
using solibre::display::PixelTarget;
using solibre::display::PointF;
using solibre::display::RectF;
using solibre::display::Region;
using solibre::display::Resolve;
using solibre::display::ResolvedTheme;
using solibre::display::Session;
using solibre::display::StrokePolygon;
using solibre::display::StrokeRoundedRect;
using solibre::display::Theme;
using solibre::display::ToDevice;
using solibre::display::Variant;
using solibre::display::Window;
using solibre::display::WindowKey;
using solibre::display::WindowStack;
using solibre::display::testing::FakeShaper;
using solibre::display::testing::Image;
using solibre::display::testing::MatchesReference;
using solibre::display::testing::MemoryFonts;
using solibre::display::testing::OfflineMatch;
using solibre::display::testing::PixelBlock;
using solibre::display::testing::Rgb;
using solibre::display::testing::SampleTheme;
using solibre::display::testing::ShippedTheme;
using solibre::display::testing::ThemeOfFonts;

constexpr std::uint32_t kCanary = 0x00AA55AAU;
constexpr Colour kWhite{.red = 255, .green = 255, .blue = 255, .alpha = 255};
constexpr Colour kRed{.red = 255, .green = 0, .blue = 0, .alpha = 255};
const solibre::display::FontRef kInterFile{.bundle = "me.rsms.inter",
                                           .file = "InterVariable.ttf"};

DrawList One(const FillRect &fill) {
  DrawList list;
  list.emplace_back(fill);
  return list;
}

Image Draw(const DrawList &list, int width, int height,
           std::uint32_t background = 0) {
  Image image(width, height, background);
  CpuRenderer renderer;
  PixelTarget target = image.Target();
  renderer.Render(
      list, Region(PixelRect{.x = 0, .y = 0, .width = width, .height = height}),
      target);
  return image;
}

void TestAnOpaqueRectangleReplacesItsPixels() {
  const Image image =
      Draw(One({.rect = {.x = 1, .y = 1, .width = 2, .height = 2},
                .colour = {.red = 10, .green = 20, .blue = 30, .alpha = 255},
                .clip = std::nullopt}),
           4, 4, kCanary);
  CHECK(image.At(1, 1) == Rgb(10, 20, 30));
  CHECK(image.At(2, 2) == Rgb(10, 20, 30));
  CHECK(image.At(0, 0) == kCanary);
  CHECK(image.At(3, 3) == kCanary);
  CHECK(image.At(3, 1) == kCanary);
  CHECK(image.At(1, 3) == kCanary);
}

void TestEdgesBetweenPixelsAreAntiAliased() {
  // Columns 0 and 2 are half covered and row 0 three quarters: coverage is
  // the product, in 0 to 255.
  const Image image =
      Draw(One({.rect = {.x = 0.5, .y = 0.25, .width = 2, .height = 1},
                .colour = kWhite,
                .clip = std::nullopt}),
           4, 2);
  CHECK(image.At(1, 0) == Rgb(191, 191, 191));
  CHECK(image.At(0, 0) == Rgb(96, 96, 96));
  CHECK(image.At(2, 0) == Rgb(96, 96, 96));
  CHECK(image.At(1, 1) == Rgb(64, 64, 64));
  CHECK(image.At(0, 1) == Rgb(32, 32, 32));
  CHECK(image.At(3, 0) == 0);
}

void TestARectangleInsideOnePixelCoversPartOfIt() {
  const Image image =
      Draw(One({.rect = {.x = 0.25, .y = 0.25, .width = 0.5, .height = 0.5},
                .colour = kWhite,
                .clip = std::nullopt}),
           2, 2);
  CHECK(image.At(0, 0) == Rgb(64, 64, 64));
  CHECK(image.At(1, 0) == 0);
}

void TestSourceOverBlendingIsInteger() {
  // 128 of 255 red over blue: 255 * 128 / 255 and 255 * 127 / 255, rounded.
  const Image image =
      Draw(One({.rect = {.x = 0, .y = 0, .width = 1, .height = 1},
                .colour = {.red = 255, .green = 0, .blue = 0, .alpha = 128},
                .clip = std::nullopt}),
           1, 1, Rgb(0, 0, 255));
  CHECK(image.At(0, 0) == Rgb(128, 0, 127));
}

void TestBlendingAColourOverItselfChangesNothing() {
  for (int alpha = 0; alpha < 256; ++alpha) {
    const auto a = static_cast<std::uint8_t>(alpha);
    const Image image =
        Draw(One({.rect = {.x = 0, .y = 0, .width = 1, .height = 1},
                  .colour = {.red = 77, .green = 200, .blue = 3, .alpha = a},
                  .clip = std::nullopt}),
             1, 1, Rgb(77, 200, 3));
    CHECK(image.At(0, 0) == Rgb(77, 200, 3));
  }
}

void TestFullAndNoAlphaAreExact() {
  const Image opaque =
      Draw(One({.rect = {.x = 0, .y = 0, .width = 1, .height = 1},
                .colour = {.red = 1, .green = 2, .blue = 3, .alpha = 255},
                .clip = std::nullopt}),
           1, 1, Rgb(9, 9, 9));
  CHECK(opaque.At(0, 0) == Rgb(1, 2, 3));
  const Image clear =
      Draw(One({.rect = {.x = 0, .y = 0, .width = 1, .height = 1},
                .colour = {.red = 1, .green = 2, .blue = 3, .alpha = 0},
                .clip = std::nullopt}),
           1, 1, Rgb(9, 9, 9));
  CHECK(clear.At(0, 0) == Rgb(9, 9, 9));
}

void TestCoverageAndAlphaMultiply() {
  // Half covered by a colour of alpha 128: 128 * 128 / 255 is 64.
  const Image image =
      Draw(One({.rect = {.x = 0, .y = 0, .width = 0.5, .height = 1},
                .colour = {.red = 255, .green = 255, .blue = 255, .alpha = 128},
                .clip = std::nullopt}),
           1, 1);
  CHECK(image.At(0, 0) == Rgb(64, 64, 64));
}

void TestOnlyTheRegionIsDrawn() {
  const DrawList list = One({.rect = {.x = 0, .y = 0, .width = 8, .height = 8},
                             .colour = kWhite,
                             .clip = std::nullopt});
  Image image(8, 8, kCanary);
  Region region(PixelRect{.x = 1, .y = 1, .width = 2, .height = 2});
  region.Add(PixelRect{.x = 5, .y = 4, .width = 3, .height = 1});
  CpuRenderer renderer;
  PixelTarget target = image.Target();
  renderer.Render(list, region, target);
  for (int y = 0; y < 8; ++y) {
    for (int x = 0; x < 8; ++x) {
      const bool inside =
          (x >= 1 && x < 3 && y >= 1 && y < 3) || (x >= 5 && y == 4);
      CHECK(image.At(x, y) == (inside ? Rgb(255, 255, 255) : kCanary));
    }
  }
}

void TestACommandsClipCutsItsDrawing() {
  const Image image =
      Draw(One({.rect = {.x = 0, .y = 0, .width = 8, .height = 8},
                .colour = kWhite,
                .clip = PixelRect{.x = 2, .y = 3, .width = 2, .height = 1}}),
           8, 8, kCanary);
  CHECK(image.At(2, 3) == Rgb(255, 255, 255));
  CHECK(image.At(3, 3) == Rgb(255, 255, 255));
  CHECK(image.At(1, 3) == kCanary);
  CHECK(image.At(4, 3) == kCanary);
  CHECK(image.At(2, 2) == kCanary);
  CHECK(image.At(2, 4) == kCanary);
}

void TestAnythingOffTheTargetIsLeftOut() {
  const Image image =
      Draw(One({.rect = {.x = -5, .y = -5, .width = 100, .height = 7},
                .colour = kWhite,
                .clip = std::nullopt}),
           4, 4, kCanary);
  CHECK(image.At(0, 0) == Rgb(255, 255, 255));
  CHECK(image.At(3, 1) == Rgb(255, 255, 255));
  CHECK(image.At(0, 2) == kCanary);
  // A region reaching past the target is cut to it.
  Image wide(4, 4, kCanary);
  CpuRenderer renderer;
  PixelTarget target = wide.Target();
  renderer.Render(
      One({.rect = {.x = 0, .y = 0, .width = 100, .height = 100},
           .colour = kRed,
           .clip = std::nullopt}),
      Region(PixelRect{.x = -10, .y = -10, .width = 100, .height = 100}),
      target);
  CHECK(wide.At(3, 3) == Rgb(255, 0, 0));
}

void TestTheStrideKeepsItsPadding() {
  // Rows of 3 pixels, 2 of them padding.
  std::vector<std::uint32_t> pixels(15, kCanary);
  PixelTarget target{.pixels = pixels, .width = 3, .height = 3, .stride = 5};
  CpuRenderer renderer;
  renderer.Render(One({.rect = {.x = 0, .y = 0, .width = 10, .height = 10},
                       .colour = kWhite,
                       .clip = std::nullopt}),
                  Region(PixelRect{.x = 0, .y = 0, .width = 3, .height = 3}),
                  target);
  for (std::size_t i = 0; i < pixels.size(); ++i) {
    const bool padding = (i % 5) >= 3;
    CHECK(pixels.at(i) == (padding ? kCanary : Rgb(255, 255, 255)));
  }
}

void TestACommandThatMissesTheClipIsNotDispatched() {
  DrawList list;
  list.emplace_back(FillRect{.rect = {.x = 0, .y = 0, .width = 4, .height = 4},
                             .colour = kWhite,
                             .clip = std::nullopt});
  list.emplace_back(
      FillRect{.rect = {.x = 20, .y = 20, .width = 4, .height = 4},
               .colour = kWhite,
               .clip = std::nullopt});
  list.emplace_back(
      FillRect{.rect = {.x = 0, .y = 0, .width = 40, .height = 40},
               .colour = kWhite,
               .clip = PixelRect{.x = 30, .y = 30, .width = 2, .height = 2}});
  Image image(32, 32, 0);
  CpuRenderer renderer;
  PixelTarget target = image.Target();
  renderer.Render(
      list, Region(PixelRect{.x = 0, .y = 0, .width = 8, .height = 8}), target);
  CHECK(renderer.Counts().commands == 1);
  CHECK(renderer.Counts().masks_built == 0);
  renderer.Render(list,
                  Region(PixelRect{.x = 0, .y = 0, .width = 32, .height = 32}),
                  target);
  CHECK(renderer.Counts().commands == 3);
}

void TestEachRectangleDispatchesTheCommandsThatReachIt() {
  DrawList list;
  list.emplace_back(
      FillRect{.rect = {.x = 0, .y = 0, .width = 32, .height = 32},
               .colour = kWhite,
               .clip = std::nullopt});
  list.emplace_back(FillRect{.rect = {.x = 0, .y = 0, .width = 4, .height = 4},
                             .colour = kRed,
                             .clip = std::nullopt});
  Image image(32, 32, 0);
  Region region(PixelRect{.x = 0, .y = 0, .width = 8, .height = 8});
  region.Add(PixelRect{.x = 16, .y = 16, .width = 8, .height = 8});
  CpuRenderer renderer;
  PixelTarget target = image.Target();
  renderer.Render(list, region, target);
  CHECK(renderer.Counts().commands == 3);
}

void TestCountsAreOfTheLastRender() {
  Image image(8, 8, 0);
  CpuRenderer renderer;
  PixelTarget target = image.Target();
  const DrawList list = One({.rect = {.x = 0, .y = 0, .width = 8, .height = 8},
                             .colour = kWhite,
                             .clip = std::nullopt});
  renderer.Render(
      list, Region(PixelRect{.x = 0, .y = 0, .width = 8, .height = 8}), target);
  renderer.Render(DrawList{},
                  Region(PixelRect{.x = 0, .y = 0, .width = 8, .height = 8}),
                  target);
  CHECK(renderer.Counts().commands == 0);
}

void TestNothingIsDrawnForAnEmptyRegion() {
  Image image(4, 4, kCanary);
  CpuRenderer renderer;
  PixelTarget target = image.Target();
  renderer.Render(One({.rect = {.x = 0, .y = 0, .width = 4, .height = 4},
                       .colour = kWhite,
                       .clip = std::nullopt}),
                  Region{}, target);
  CHECK(image.At(0, 0) == kCanary);
  CHECK(renderer.Counts().commands == 0);
}

// A list of one fill alone, of `colour`, over the cases' 256 by 160 units at
// `scale`, which each case draws on.
DrawList Backdrop(const Colour &colour, double scale = 1) {
  DrawList list;
  list.emplace_back(FillRect{
      .rect = ToDevice({.x = 0, .y = 0, .width = 256, .height = 160}, scale),
      .colour = colour,
      .clip = std::nullopt});
  return list;
}

// The near white the blend and the border cases are drawn on.
constexpr Colour kNearWhite{
    .red = 250, .green = 250, .blue = 250, .alpha = 255};

DrawList FillCase() {
  DrawList list =
      Backdrop({.red = 240, .green = 240, .blue = 244, .alpha = 255});
  list.emplace_back(
      FillRect{.rect = {.x = 16, .y = 16, .width = 80, .height = 48},
               .colour = {.red = 30, .green = 90, .blue = 200, .alpha = 255},
               .clip = std::nullopt});
  list.emplace_back(
      FillRect{.rect = {.x = 112.5, .y = 16.25, .width = 60.5, .height = 47.5},
               .colour = {.red = 200, .green = 60, .blue = 40, .alpha = 255},
               .clip = std::nullopt});
  list.emplace_back(
      FillRect{.rect = {.x = 16, .y = 80, .width = 100, .height = 60},
               .colour = {.red = 20, .green = 140, .blue = 80, .alpha = 255},
               .clip = PixelRect{.x = 16, .y = 80, .width = 70, .height = 40}});
  list.emplace_back(
      FillRect{.rect = {.x = 140.3, .y = 80.7, .width = 0.6, .height = 50},
               .colour = {.red = 0, .green = 0, .blue = 0, .alpha = 255},
               .clip = std::nullopt});
  return list;
}

DrawList BlendCase() {
  DrawList list = Backdrop(kNearWhite);
  list.emplace_back(
      FillRect{.rect = {.x = 20, .y = 20, .width = 100, .height = 100},
               .colour = {.red = 220, .green = 30, .blue = 30, .alpha = 255},
               .clip = std::nullopt});
  list.emplace_back(
      FillRect{.rect = {.x = 80, .y = 40, .width = 100, .height = 100},
               .colour = {.red = 30, .green = 30, .blue = 220, .alpha = 255},
               .clip = std::nullopt});
  list.emplace_back(
      FillRect{.rect = {.x = 50.5, .y = 30.5, .width = 120, .height = 80},
               .colour = {.red = 0, .green = 160, .blue = 0, .alpha = 128},
               .clip = std::nullopt});
  return list;
}

void TestTheFillCaseMatchesItsReference() {
  CHECK(MatchesReference("fill", Draw(FillCase(), 256, 160)));
}

void TestTheBlendCaseMatchesItsReference() {
  CHECK(MatchesReference("blend", Draw(BlendCase(), 256, 160)));
}

// A frame, then a second drawn from damage into a buffer that holds the first
// frame as far as the core knows: it is all canary. Outside the damage the
// canary stays, inside it the second frame is a full redraw's.
void TestTheDamageCaseKeepsWhatIsOutsideTheDamage() {
  DrawList second = BlendCase();
  second.emplace_back(
      FillRect{.rect = {.x = 150.25, .y = 60.5, .width = 70, .height = 50},
               .colour = {.red = 255, .green = 200, .blue = 0, .alpha = 200},
               .clip = std::nullopt});
  const Image full = Draw(second, 256, 160);
  Region damage(PixelRect{.x = 40, .y = 30, .width = 60, .height = 40});
  damage.Add(PixelRect{.x = 140, .y = 50, .width = 90, .height = 70});
  Image partial(256, 160, kCanary);
  CpuRenderer renderer;
  PixelTarget target = partial.Target();
  renderer.Render(second, damage, target);
  bool outside_kept = true;
  for (int y = 0; y < 160; ++y) {
    for (int x = 0; x < 256; ++x) {
      const PixelRect pixel{.x = x, .y = y, .width = 1, .height = 1};
      if (!damage.Covers(pixel)) {
        outside_kept = outside_kept && partial.At(x, y) == kCanary;
      } else {
        CHECK(OfflineMatch(Image(1, 1, partial.At(x, y)),
                           Image(1, 1, full.At(x, y))));
      }
    }
  }
  CHECK(outside_kept);
  CHECK(MatchesReference("damage", full));
}

DrawList RoundedOne(double radius,
                    const RectF &rect = {
                        .x = 0, .y = 0, .width = 16, .height = 16}) {
  DrawList list;
  list.emplace_back(FillRoundedRect{
      .rect = rect, .radius = radius, .colour = kWhite, .clip = std::nullopt});
  return list;
}

// One square of 16 units with corners of radius 4, of `colour`, cut to `cut`.
DrawList RoundedSquare(const Colour &colour, std::optional<PixelRect> cut) {
  DrawList list;
  list.emplace_back(
      FillRoundedRect{.rect = {.x = 0, .y = 0, .width = 16, .height = 16},
                      .radius = 4,
                      .colour = colour,
                      .clip = cut});
  return list;
}

void TestARoundedCornerIsCoveredByTheDistanceToItsArc() {
  // The arc's centre is (4, 4); a pixel's coverage is 0.5 less its centre's
  // distance from the arc, from 0 to 1.
  const Image image = Draw(RoundedOne(4), 16, 16);
  CHECK(image.At(0, 0) == 0);
  CHECK(image.At(1, 1) == Rgb(246, 246, 246));
  CHECK(image.At(0, 1) == Rgb(51, 51, 51));
  CHECK(image.At(1, 0) == Rgb(51, 51, 51));
  CHECK(image.At(0, 2) == Rgb(176, 176, 176));
  CHECK(image.At(2, 1) == Rgb(255, 255, 255));
  CHECK(image.At(2, 2) == Rgb(255, 255, 255));
}

void TestTheStraightSidesOfARoundedRectangleAreFilled() {
  const Image image = Draw(RoundedOne(4), 16, 16);
  CHECK(image.At(8, 0) == Rgb(255, 255, 255));
  CHECK(image.At(0, 8) == Rgb(255, 255, 255));
}

void TestTheFourCornersMirrorEachOther() {
  const Image image = Draw(RoundedOne(5), 16, 16);
  for (int y = 0; y < 16; ++y) {
    for (int x = 0; x < 16; ++x) {
      CHECK(image.At(x, y) == image.At(15 - x, y));
      CHECK(image.At(x, y) == image.At(x, 15 - y));
    }
  }
}

void TestARadiusOfZeroIsARectangle() {
  const RectF rect{.x = 0.5, .y = 0.25, .width = 6.5, .height = 5.5};
  const Image rounded = Draw(RoundedOne(0, rect), 8, 8);
  DrawList plain;
  plain.emplace_back(
      FillRect{.rect = rect, .colour = kWhite, .clip = std::nullopt});
  CHECK(rounded.pixels == Draw(plain, 8, 8).pixels);
}

void TestARadiusPastHalfTheSideMakesAPill() {
  const Image pill =
      Draw(RoundedOne(100, {.x = 0, .y = 0, .width = 16, .height = 8}), 16, 8);
  const Image cut =
      Draw(RoundedOne(4, {.x = 0, .y = 0, .width = 16, .height = 8}), 16, 8);
  CHECK(pill.pixels == cut.pixels);
  CHECK(pill.At(0, 0) == 0);
  CHECK(pill.At(8, 0) == Rgb(255, 255, 255));
  CHECK(pill.At(4, 4) == Rgb(255, 255, 255));
}

void TestARoundedRectangleStaysInsideItsClipAndRegion() {
  const PixelRect band{.x = 6, .y = 0, .width = 4, .height = 16};
  const Image image = Draw(RoundedSquare(kWhite, band), 16, 16, kCanary);
  CHECK(image.At(5, 8) == kCanary);
  CHECK(image.At(10, 8) == kCanary);
  CHECK(image.At(6, 8) == Rgb(255, 255, 255));
  CHECK(image.At(9, 15) == Rgb(255, 255, 255));
  // The clip also cuts a corner: its arc pixels fall outside the clip.
  const PixelRect top_left{.x = 0, .y = 0, .width = 3, .height = 3};
  const Image corner = Draw(RoundedSquare(kWhite, top_left), 16, 16, kCanary);
  CHECK(corner.At(0, 0) == kCanary);
  CHECK(corner.At(2, 2) == Rgb(255, 255, 255));
  CHECK(corner.At(3, 3) == kCanary);
}

void TestARoundedRectangleOffTheTargetIsCut() {
  const Image image =
      Draw(RoundedOne(6, {.x = -4, .y = -4, .width = 12, .height = 12}), 8, 8,
           kCanary);
  CHECK(image.At(0, 0) == Rgb(255, 255, 255));
  CHECK(image.At(7, 7) == kCanary);
  const Image far =
      Draw(RoundedOne(6, {.x = 4, .y = 4, .width = 100, .height = 100}), 8, 8,
           kCanary);
  CHECK(far.At(7, 7) == Rgb(255, 255, 255));
  CHECK(far.At(3, 3) == kCanary);
}

void TestATranslucentRoundedRectangleBlendsItsInterior() {
  const Colour half_white{.red = 255, .green = 255, .blue = 255, .alpha = 128};
  const Image image = Draw(RoundedSquare(half_white, std::nullopt), 16, 16);
  CHECK(image.At(8, 8) == Rgb(128, 128, 128));
  CHECK(image.At(0, 0) == 0);
}

DrawList BorderOne(double radius, double width,
                   const RectF &rect = {
                       .x = 0, .y = 0, .width = 16, .height = 16}) {
  DrawList list;
  list.emplace_back(StrokeRoundedRect{.rect = rect,
                                      .radius = radius,
                                      .width = width,
                                      .colour = kWhite,
                                      .clip = std::nullopt});
  return list;
}

void TestABorderIsDrawnInsideItsRectangle() {
  const Image image = Draw(BorderOne(4, 2), 16, 16);
  CHECK(image.At(8, 0) == Rgb(255, 255, 255));
  CHECK(image.At(8, 1) == Rgb(255, 255, 255));
  CHECK(image.At(8, 2) == 0);
  CHECK(image.At(8, 8) == 0);
  CHECK(image.At(0, 0) == 0);
}

// A border of 2 around a rectangle only 3 wide and 3 high has no inside, so it
// is the whole rectangle.
void TestABorderWiderThanTheRectangleHasNoInsideAndFillsIt() {
  const Image image =
      Draw(BorderOne(0, 2, {.x = 2, .y = 2, .width = 3, .height = 3}), 8, 8);
  for (int y = 2; y < 5; ++y) {
    for (int x = 2; x < 5; ++x) {
      CHECK(image.At(x, y) == Rgb(255, 255, 255));
    }
  }
  CHECK(image.At(5, 3) == 0);
  CHECK(image.At(1, 3) == 0);
}

void TestABordersSidesAreAsWideAsItsWidth() {
  const Image image = Draw(BorderOne(4, 2), 16, 16);
  CHECK(image.At(8, 14) == Rgb(255, 255, 255));
  CHECK(image.At(8, 15) == Rgb(255, 255, 255));
  CHECK(image.At(0, 8) == Rgb(255, 255, 255));
  CHECK(image.At(1, 8) == Rgb(255, 255, 255));
  CHECK(image.At(2, 8) == 0);
  CHECK(image.At(14, 8) == Rgb(255, 255, 255));
  CHECK(image.At(15, 8) == Rgb(255, 255, 255));
}

void TestABordersCornerIsTheOuterArcLessTheInnerOne() {
  // The outer and inner arcs share a centre, (4, 4), with radii 4 and 2.
  const Image image = Draw(BorderOne(4, 2), 16, 16);
  CHECK(image.At(1, 1) == Rgb(246, 246, 246));
  CHECK(image.At(1, 2) == Rgb(255, 255, 255));
  CHECK(image.At(2, 2) == Rgb(158, 158, 158));
  CHECK(image.At(3, 3) == 0);
  CHECK(image.At(14, 14) == Rgb(246, 246, 246));
}

void TestAFractionalBorderIsPartlyCoveredAtItsInnerEdge() {
  // The inner edge is at 1.5: half of row 1 is under the inside, which has
  // 128 of coverage, and the border has the 127 that is left.
  const Image image = Draw(BorderOne(0, 1.5), 16, 16);
  CHECK(image.At(8, 0) == Rgb(255, 255, 255));
  CHECK(image.At(8, 1) == Rgb(127, 127, 127));
  CHECK(image.At(8, 2) == 0);
}

void TestABorderAsWideAsHalfTheRectangleFillsIt() {
  const Image border = Draw(BorderOne(3, 8), 16, 16);
  const Image fill = Draw(RoundedOne(3), 16, 16);
  CHECK(border.pixels == fill.pixels);
  const Image wider = Draw(BorderOne(3, 20), 16, 16);
  CHECK(wider.pixels == fill.pixels);
}

void TestABorderStaysInsideItsClip() {
  const Image image = Draw(
      [] {
        DrawList list;
        list.emplace_back(StrokeRoundedRect{
            .rect = {.x = 0, .y = 0, .width = 16, .height = 16},
            .radius = 4,
            .width = 2,
            .colour = kWhite,
            .clip = PixelRect{.x = 0, .y = 4, .width = 16, .height = 8}});
        return list;
      }(),
      16, 16, kCanary);
  CHECK(image.At(8, 0) == kCanary);
  CHECK(image.At(0, 8) == Rgb(255, 255, 255));
  CHECK(image.At(8, 8) == kCanary);
}

// The light gray the rounded and the cursor cases are drawn on.
constexpr Colour kPaleGray{.red = 236, .green = 238, .blue = 242, .alpha = 255};

DrawList RoundedCase(double scale = 1) {
  DrawList list = Backdrop(kPaleGray, scale);
  const auto add = [&](const RectF &rect, double radius, const Colour &colour,
                       std::optional<PixelRect> clip = std::nullopt) {
    list.emplace_back(FillRoundedRect{.rect = ToDevice(rect, scale),
                                      .radius = radius * scale,
                                      .colour = colour,
                                      .clip = clip});
  };
  add({.x = 12, .y = 12, .width = 60, .height = 40}, 0,
      {.red = 40, .green = 90, .blue = 200, .alpha = 255});
  add({.x = 84, .y = 12, .width = 60, .height = 40}, 4,
      {.red = 200, .green = 70, .blue = 50, .alpha = 255});
  add({.x = 156, .y = 12, .width = 60, .height = 40}, 12,
      {.red = 30, .green = 140, .blue = 80, .alpha = 255});
  add({.x = 12.5, .y = 64.25, .width = 90, .height = 30}, 100,
      {.red = 120, .green = 60, .blue = 160, .alpha = 255});
  add({.x = 120, .y = 64, .width = 50, .height = 50}, 25,
      {.red = 20, .green = 20, .blue = 20, .alpha = 128});
  add({.x = 186.5, .y = 70.5, .width = 40, .height = 70}, 9.5,
      {.red = 220, .green = 160, .blue = 20, .alpha = 255},
      PixelRect{.x = static_cast<int>(186 * scale),
                .y = static_cast<int>(80 * scale),
                .width = static_cast<int>(41 * scale),
                .height = static_cast<int>(40 * scale)});
  return list;
}

DrawList BorderCase() {
  DrawList list = Backdrop(kNearWhite);
  list.emplace_back(StrokeRoundedRect{
      .rect = {.x = 12, .y = 12, .width = 100, .height = 60},
      .radius = 12,
      .width = 1,
      .colour = {.red = 40, .green = 90, .blue = 200, .alpha = 255},
      .clip = std::nullopt});
  list.emplace_back(StrokeRoundedRect{
      .rect = {.x = 128, .y = 12, .width = 100, .height = 60},
      .radius = 12,
      .width = 2,
      .colour = {.red = 200, .green = 70, .blue = 50, .alpha = 255},
      .clip = std::nullopt});
  list.emplace_back(StrokeRoundedRect{
      .rect = {.x = 12.5, .y = 88.5, .width = 100, .height = 60},
      .radius = 20,
      .width = 2,
      .colour = {.red = 30, .green = 140, .blue = 80, .alpha = 255},
      .clip = std::nullopt});
  list.emplace_back(StrokeRoundedRect{
      .rect = {.x = 128, .y = 88, .width = 100, .height = 60},
      .radius = 0,
      .width = 2,
      .colour = {.red = 20, .green = 20, .blue = 20, .alpha = 255},
      .clip = std::nullopt});
  list.emplace_back(StrokeRoundedRect{
      .rect = {.x = 148, .y = 100, .width = 60, .height = 36},
      .radius = 6,
      .width = 3,
      .colour = {.red = 120, .green = 60, .blue = 160, .alpha = 128},
      .clip = std::nullopt});
  return list;
}

void TestTheRoundedCaseMatchesItsReference() {
  CHECK(MatchesReference("rounded", Draw(RoundedCase(), 256, 160)));
}

void TestTheBorderCaseMatchesItsReference() {
  CHECK(MatchesReference("border", Draw(BorderCase(), 256, 160)));
}

DrawList PolygonOne(std::vector<PointF> points, const Colour &colour = kWhite,
                    std::optional<PixelRect> clip = std::nullopt) {
  DrawList list;
  list.emplace_back(
      FillPolygon{.points = std::move(points), .colour = colour, .clip = clip});
  return list;
}

DrawList OutlineOne(std::vector<PointF> points, double width) {
  DrawList list;
  list.emplace_back(StrokePolygon{.points = std::move(points),
                                  .width = width,
                                  .colour = kWhite,
                                  .clip = std::nullopt});
  return list;
}

void TestAPolygonIsCoveredByTheAreaOfEachPixel() {
  // The triangle (0, 0), (8, 0), (0, 8): the diagonal cuts pixels in half.
  const Image image = Draw(
      PolygonOne({{.x = 0, .y = 0}, {.x = 8, .y = 0}, {.x = 0, .y = 8}}), 8, 8);
  CHECK(image.At(0, 0) == Rgb(255, 255, 255));
  CHECK(image.At(7, 0) == Rgb(128, 128, 128));
  CHECK(image.At(3, 4) == Rgb(128, 128, 128));
  CHECK(image.At(4, 4) == 0);
  CHECK(image.At(7, 7) == 0);
}

void TestAPolygonOfARectangleMatchesTheRectangle() {
  const Image polygon = Draw(PolygonOne({{.x = 1.25, .y = 1.5},
                                         {.x = 5.25, .y = 1.5},
                                         {.x = 5.25, .y = 4.5},
                                         {.x = 1.25, .y = 4.5}}),
                             8, 8);
  DrawList plain;
  plain.emplace_back(
      FillRect{.rect = {.x = 1.25, .y = 1.5, .width = 4, .height = 3},
               .colour = kWhite,
               .clip = std::nullopt});
  CHECK(OfflineMatch(polygon, Draw(plain, 8, 8)));
  CHECK(polygon.At(2, 2) == Rgb(255, 255, 255));
  CHECK(polygon.At(1, 2) == Rgb(191, 191, 191));
}

void TestAPolygonsWindingDoesNotMatter() {
  const Image forward = Draw(
      PolygonOne({{.x = 0.5, .y = 0.5}, {.x = 7, .y = 1}, {.x = 3, .y = 7.5}}),
      8, 8);
  const Image backward = Draw(
      PolygonOne({{.x = 3, .y = 7.5}, {.x = 7, .y = 1}, {.x = 0.5, .y = 0.5}}),
      8, 8);
  CHECK(forward.pixels == backward.pixels);
  CHECK(forward.At(3, 3) == Rgb(255, 255, 255));
}

void TestAPolygonWithoutAreaDrawsNothing() {
  CHECK(Draw(PolygonOne({}), 4, 4).At(0, 0) == 0);
  CHECK(Draw(PolygonOne({{1, 1}}), 4, 4).At(1, 1) == 0);
  CHECK(Draw(PolygonOne({{0, 0}, {3, 3}}), 4, 4).At(1, 1) == 0);
  CHECK(Draw(PolygonOne({{0, 0}, {2, 2}, {3, 3}}), 4, 4).At(1, 1) == 0);
}

void TestAPolygonStaysInsideItsClipAndTheTarget() {
  const Image image = Draw(
      PolygonOne({{.x = -4, .y = -4},
                  {.x = 20, .y = -4},
                  {.x = 20, .y = 20},
                  {.x = -4, .y = 20}},
                 kWhite, PixelRect{.x = 2, .y = 2, .width = 3, .height = 3}),
      8, 8, kCanary);
  CHECK(image.At(2, 2) == Rgb(255, 255, 255));
  CHECK(image.At(4, 4) == Rgb(255, 255, 255));
  CHECK(image.At(1, 1) == kCanary);
  CHECK(image.At(5, 5) == kCanary);
  const Image whole = Draw(PolygonOne({{.x = -4, .y = -4},
                                       {.x = 20, .y = -4},
                                       {.x = 20, .y = 20},
                                       {.x = -4, .y = 20}}),
                           8, 8);
  CHECK(whole.At(0, 0) == Rgb(255, 255, 255));
  CHECK(whole.At(7, 7) == Rgb(255, 255, 255));
}

// The square 8 wide at (4, 4), outlined 2 wide, drawn on 16 by 16 pixels.
Image OutlinedSquare() {
  return Draw(OutlineOne({{.x = 4, .y = 4},
                          {.x = 12, .y = 4},
                          {.x = 12, .y = 12},
                          {.x = 4, .y = 12}},
                         2),
              16, 16);
}

void TestAnOutlineIsCentredOnItsEdges() {
  // A square 8 wide, outlined 2 wide: rows 3 and 4 hold its top edge.
  const Image image = OutlinedSquare();
  CHECK(image.At(8, 3) == Rgb(255, 255, 255));
  CHECK(image.At(8, 4) == Rgb(255, 255, 255));
  CHECK(image.At(8, 2) == 0);
  CHECK(image.At(8, 5) == 0);
  CHECK(image.At(8, 8) == 0);
  CHECK(image.At(3, 8) == Rgb(255, 255, 255));
  CHECK(image.At(12, 8) == Rgb(255, 255, 255));
  CHECK(image.At(13, 8) == 0);
}

void TestAnOutlinesJoinsAreRound() {
  // The pixel inside the corner is 0.71 from it, so 1.5 less that is covered;
  // a square join would cover all of it.
  const Image image = OutlinedSquare();
  CHECK(image.At(3, 3) == Rgb(202, 202, 202));
  CHECK(image.At(2, 2) == 0);
  CHECK(image.At(11, 11) == Rgb(255, 255, 255));
  CHECK(image.At(12, 12) == Rgb(202, 202, 202));
}

void TestAnOutlineIsAnAntiAliasedLineOfAnyWidth() {
  const Image thin =
      Draw(OutlineOne({{.x = 1, .y = 4}, {.x = 7, .y = 4}}, 1), 8, 8);
  CHECK(thin.At(4, 3) == Rgb(128, 128, 128));
  CHECK(thin.At(4, 4) == Rgb(128, 128, 128));
  CHECK(thin.At(4, 2) == 0);
  CHECK(Draw(OutlineOne({{1, 4}, {7, 4}}, 0), 8, 8).At(4, 4) == 0);
  CHECK(Draw(OutlineOne({}, 2), 8, 8).At(4, 4) == 0);
}

// A polygon whose first point is at (x, y): a triangle of 7 by 7 and a
// scale of 1, as the cursor is.
DrawList TriangleAt(double x, double y, double width = 1) {
  DrawList list;
  const std::vector<PointF> points{
      {.x = x, .y = y}, {.x = x, .y = y + 7}, {.x = x + 7, .y = y + 7}};
  list.emplace_back(
      FillPolygon{.points = points, .colour = kWhite, .clip = std::nullopt});
  list.emplace_back(StrokePolygon{
      .points = points, .width = width, .colour = kRed, .clip = std::nullopt});
  return list;
}

// The whole of the 32 by 32 pixels the mask cases draw on.
Region AllOf32() {
  return Region(PixelRect{.x = 0, .y = 0, .width = 32, .height = 32});
}

void TestAMaskIsBuiltOnceAndReusedAtAnotherWholePixelOffset() {
  Image first(32, 32, 0);
  CpuRenderer renderer;
  PixelTarget target = first.Target();
  renderer.Render(TriangleAt(3.25, 4.5), AllOf32(), target);
  CHECK(renderer.Counts().masks_built == 2);
  Image moved(32, 32, 0);
  PixelTarget moved_target = moved.Target();
  renderer.Render(TriangleAt(13.25, 17.5), AllOf32(), moved_target);
  CHECK(renderer.Counts().masks_built == 0);
  CHECK(moved.pixels == Draw(TriangleAt(13.25, 17.5), 32, 32).pixels);
}

void TestAMaskIsBuiltAgainForAnotherFractionOrWidth() {
  Image image(32, 32, 0);
  CpuRenderer renderer;
  PixelTarget target = image.Target();
  const Region all = AllOf32();
  renderer.Render(TriangleAt(3.25, 4.5), all, target);
  renderer.Render(TriangleAt(10.5, 4.5), all, target);
  CHECK(renderer.Counts().masks_built == 2);
  renderer.Render(TriangleAt(10.5, 4.5, 2), all, target);
  CHECK(renderer.Counts().masks_built == 1);
  renderer.Render(TriangleAt(10.5, 4.5, 2), all, target);
  CHECK(renderer.Counts().masks_built == 0);
}

void TestTheLastFillAndTheLastOutlineAreKeptApart() {
  Image image(32, 32, 0);
  CpuRenderer renderer;
  PixelTarget target = image.Target();
  const Region all = AllOf32();
  renderer.Render(TriangleAt(3, 4), all, target);
  const DrawList other =
      PolygonOne({{.x = 20, .y = 20}, {.x = 28, .y = 20}, {.x = 20, .y = 28}});
  renderer.Render(other, all, target);
  renderer.Render(TriangleAt(3, 4), all, target);
  // The fill was replaced by the other polygon; the outline was not.
  CHECK(renderer.Counts().masks_built == 1);
}

void TestEachRectangleOfARegionReusesTheMask() {
  Image image(32, 32, 0);
  CpuRenderer renderer;
  PixelTarget target = image.Target();
  Region region(PixelRect{.x = 0, .y = 0, .width = 6, .height = 32});
  region.Add(PixelRect{.x = 6, .y = 0, .width = 6, .height = 32});
  renderer.Render(TriangleAt(2, 2), region, target);
  CHECK(renderer.Counts().masks_built == 2);
  CHECK(renderer.Counts().commands == 4);
}

DrawList CursorList(double x, double y, double scale) {
  const PointF hotspot{.x = x, .y = y};
  DrawList list;
  DrawCursor(list, hotspot, scale, Resolve(SampleTheme(), Variant::kLight));
  return list;
}

void TestACursorAtAnotherPixelMatchesOneDrawnFresh() {
  Image image(64, 64, 0);
  CpuRenderer renderer;
  PixelTarget target = image.Target();
  const Region all(PixelRect{.x = 0, .y = 0, .width = 64, .height = 64});
  renderer.Render(CursorList(10.3, 12.9, 1), all, target);
  CHECK(renderer.Counts().masks_built == 2);
  Image moved(64, 64, 0);
  PixelTarget moved_target = moved.Target();
  renderer.Render(CursorList(40.8, 30.1, 1), all, moved_target);
  CHECK(renderer.Counts().masks_built == 0);
  CHECK(moved.pixels == Draw(CursorList(40.8, 30.1, 1), 64, 64).pixels);
}

void TestACursorPartlyOffTheTargetIsTheWholeOneCut() {
  const Image cut = Draw(CursorList(90, 95, 1), 100, 100);
  const Image whole = Draw(CursorList(90, 95, 1), 120, 120);
  bool same = true;
  for (int y = 0; y < 100; ++y) {
    for (int x = 0; x < 100; ++x) {
      same = same && cut.At(x, y) == whole.At(x, y);
    }
  }
  CHECK(same);
  CHECK(cut.At(91, 97) != 0);
}

DrawList CursorCase(double scale = 1) {
  DrawList list = Backdrop(kPaleGray, scale);
  const std::array points{PointF{.x = 120, .y = 70}, PointF{.x = 250, .y = 40},
                          PointF{.x = 60, .y = 150},
                          PointF{.x = 248, .y = 148}};
  const Colour stroke{.red = 20, .green = 20, .blue = 30, .alpha = 255};
  for (const PointF at : points) {
    DrawList cursor = CursorList(at.x * scale, at.y * scale, scale);
    std::get<FillPolygon>(cursor.at(0)).colour = kWhite;
    std::get<StrokePolygon>(cursor.at(1)).colour = stroke;
    list.insert(list.end(), cursor.begin(), cursor.end());
  }
  return list;
}

void TestTheCursorCaseMatchesItsReference() {
  CHECK(MatchesReference("cursor", Draw(CursorCase(), 256, 160)));
}

// A run of one glyph with the given mask, whose pen is at the run's origin.
std::shared_ptr<const GlyphRun> RunOf(
    const std::shared_ptr<const solibre::display::GlyphMask> &mask,
    int glyphs = 1) {
  auto run = std::make_shared<GlyphRun>();
  for (int i = 0; i < glyphs; ++i) {
    run->glyphs.push_back({.mask = mask, .x = 10.0 * i, .y = 0});
  }
  return run;
}

std::shared_ptr<const solibre::display::GlyphMask> MaskOfBytes(
    int width, int height, std::vector<std::uint8_t> bytes, int bearing_x = 0,
    int bearing_y = 0) {
  auto mask = std::make_shared<solibre::display::GlyphMask>();
  mask->width = width;
  mask->height = height;
  mask->bearing_x = bearing_x;
  mask->bearing_y = bearing_y;
  mask->coverage = std::move(bytes);
  return mask;
}

DrawList GlyphsOne(std::shared_ptr<const GlyphRun> run, const PointF &origin,
                   const Colour &colour = kWhite,
                   std::optional<PixelRect> clip = std::nullopt) {
  DrawList list;
  list.emplace_back(DrawGlyphs{
      .run = std::move(run), .origin = origin, .colour = colour, .clip = clip});
  return list;
}

void TestAGlyphMaskIsPlacedFromItsPenAndBearings() {
  // A 2 by 2 mask whose top left is 3 right of the pen and 4 above the
  // baseline, with the pen at (10, 20): its pixels are (13, 16) to (14, 17).
  const auto run = RunOf(MaskOfBytes(2, 2, {255, 255, 255, 255}, 3, 4));
  const Image image = Draw(GlyphsOne(run, {.x = 10, .y = 20}), 24, 24, kCanary);
  CHECK(image.At(13, 16) == Rgb(255, 255, 255));
  CHECK(image.At(14, 17) == Rgb(255, 255, 255));
  CHECK(image.At(12, 16) == kCanary);
  CHECK(image.At(15, 16) == kCanary);
  CHECK(image.At(13, 15) == kCanary);
  CHECK(image.At(13, 18) == kCanary);
}

// The glyph's own vertical offset and the run's origin add: the pen is at
// the origin's y plus the glyph's.
void TestAGlyphIsPlacedBelowItsRunsOriginByItsOwnOffset() {
  const auto run = std::make_shared<GlyphRun>();
  run->glyphs.push_back({.mask = MaskOfBytes(1, 1, {255}), .x = 2, .y = 3});
  const Image image = Draw(GlyphsOne(run, {.x = 10, .y = 20}), 24, 24, kCanary);
  CHECK(image.At(12, 23) == Rgb(255, 255, 255));
  CHECK(image.At(12, 17) == kCanary);
}

void TestAGlyphIsBlendedByItsCoverage() {
  const auto run = RunOf(MaskOfBytes(4, 1, {0, 64, 128, 255}));
  const Image image =
      Draw(GlyphsOne(run, {.x = 0, .y = 0},
                     {.red = 255, .green = 255, .blue = 255, .alpha = 255}),
           4, 1);
  CHECK(image.At(0, 0) == 0);
  CHECK(image.At(1, 0) == Rgb(64, 64, 64));
  CHECK(image.At(2, 0) == Rgb(128, 128, 128));
  CHECK(image.At(3, 0) == Rgb(255, 255, 255));
  const Image faint =
      Draw(GlyphsOne(run, {.x = 0, .y = 0},
                     {.red = 255, .green = 255, .blue = 255, .alpha = 128}),
           4, 1);
  CHECK(faint.At(2, 0) == Rgb(64, 64, 64));
  CHECK(faint.At(3, 0) == Rgb(128, 128, 128));
}

void TestARunOfFullCoverageIsFilledWhateverIsUnderIt() {
  const auto run = RunOf(MaskOfBytes(6, 1, {255, 255, 255, 255, 255, 255}));
  const Image image =
      Draw(GlyphsOne(run, {.x = 0, .y = 0},
                     {.red = 9, .green = 8, .blue = 7, .alpha = 255}),
           6, 1, kCanary);
  for (int x = 0; x < 6; ++x) {
    CHECK(image.At(x, 0) == Rgb(9, 8, 7));
  }
}

void TestEachGlyphOfARunIsDrawnAtItsOwnPen() {
  FakeShaper shaper;
  const auto run = std::make_shared<const GlyphRun>(
      shaper.Shape(solibre::display::testing::kSampleBodyId, "ab"));
  const Image image = Draw(GlyphsOne(run, {.x = 5, .y = 15}), 32, 20, kCanary);
  // The fake glyphs are 8 by 10, 1 right of the pen, 10 above the baseline,
  // and the pens are 10 apart.
  CHECK(image.At(6, 5) == Rgb(255, 255, 255));
  CHECK(image.At(13, 14) == Rgb(255, 255, 255));
  CHECK(image.At(14, 5) == kCanary);
  CHECK(image.At(16, 5) == Rgb(255, 255, 255));
  CHECK(image.At(23, 14) == Rgb(255, 255, 255));
  CHECK(image.At(24, 5) == kCanary);
}

void TestAPenBetweenPixelsIsRoundedToTheNearestPixel() {
  const auto run = RunOf(MaskOfBytes(1, 1, {255}));
  const Image down = Draw(GlyphsOne(run, {.x = 2.4, .y = 3.6}), 8, 8, kCanary);
  CHECK(down.At(2, 4) == Rgb(255, 255, 255));
  const Image up = Draw(GlyphsOne(run, {.x = 2.6, .y = 3.4}), 8, 8, kCanary);
  CHECK(up.At(3, 3) == Rgb(255, 255, 255));
}

void TestAGlyphIsCutByItsClipTheRegionAndTheTarget() {
  const auto run = RunOf(MaskOfBytes(8, 1, std::vector<std::uint8_t>(8, 255)));
  const Image clipped =
      Draw(GlyphsOne(run, {.x = 0, .y = 0}, kWhite,
                     PixelRect{.x = 2, .y = 0, .width = 3, .height = 1}),
           8, 1, kCanary);
  CHECK(clipped.At(1, 0) == kCanary);
  CHECK(clipped.At(2, 0) == Rgb(255, 255, 255));
  CHECK(clipped.At(4, 0) == Rgb(255, 255, 255));
  CHECK(clipped.At(5, 0) == kCanary);
  const Image off = Draw(GlyphsOne(run, {.x = -4, .y = 0}), 6, 1, kCanary);
  CHECK(off.At(3, 0) == Rgb(255, 255, 255));
  CHECK(off.At(4, 0) == kCanary);
  Image regional(8, 1, kCanary);
  CpuRenderer renderer;
  PixelTarget target = regional.Target();
  renderer.Render(GlyphsOne(run, {.x = 0, .y = 0}),
                  Region(PixelRect{.x = 6, .y = 0, .width = 10, .height = 1}),
                  target);
  CHECK(regional.At(5, 0) == kCanary);
  CHECK(regional.At(6, 0) == Rgb(255, 255, 255));
}

void TestAnEmptyMaskANullMaskAndAnEmptyRunDrawNothing() {
  const auto run = std::make_shared<GlyphRun>();
  run->glyphs.push_back({.mask = nullptr, .x = 0, .y = 0});
  run->glyphs.push_back(
      {.mask = std::make_shared<solibre::display::GlyphMask>(),
       .x = 4,
       .y = 0});
  const Image image = Draw(GlyphsOne(run, {.x = 0, .y = 4}), 8, 8, kCanary);
  CHECK(image.At(0, 4) == kCanary);
  CHECK(Draw(GlyphsOne(std::make_shared<GlyphRun>(), {0, 0}), 4, 4, kCanary)
            .At(0, 0) == kCanary);
  CHECK(Draw(GlyphsOne(nullptr, {0, 0}), 4, 4, kCanary).At(0, 0) == kCanary);
}

// The vendored Inter at the cases' sizes, with the one weight for all of its
// tokens, and the files it reads, which it needs as long as it lives.
class Inter {
 public:
  Inter(double scale, double weight)
      : loaded_(ThemeOfFonts({FontToken{.name = "title",
                                        .ref = kInterFile,
                                        .size = 24,
                                        .weight = weight},
                              FontToken{.name = "body",
                                        .ref = kInterFile,
                                        .size = 14,
                                        .weight = weight},
                              FontToken{.name = "window-title",
                                        .ref = kInterFile,
                                        .size = 13,
                                        .weight = weight}}),
                scale) {}

  Fonts &Get() { return loaded_.Get(); }

 private:
  solibre::display::testing::LoadedFonts loaded_;
};

// The ids of Inter's tokens: their places among the sorted names.
constexpr std::size_t kBody = 0;
constexpr std::size_t kTitle = 1;

void AddText(DrawList &list, Inter &inter, std::size_t font,
             const PointF &origin, const Colour &colour,
             std::optional<PixelRect> clip = std::nullopt) {
  list.emplace_back(DrawGlyphs{.run = std::make_shared<const GlyphRun>(
                                   inter.Get().Shape(font, "Solibre")),
                               .origin = origin,
                               .colour = colour,
                               .clip = clip});
}

// `Solibre` at 14 and 24 units in weights 400 and 700, the last cut at a
// box's right edge.
DrawList TextCase(double scale) {
  Inter regular(scale, 400);
  Inter bold(scale, 700);
  const Colour ink{.red = 30, .green = 30, .blue = 40, .alpha = 255};
  DrawList list;
  list.emplace_back(FillRect{
      .rect = {.x = 0, .y = 0, .width = 256 * scale, .height = 160 * scale},
      .colour = {.red = 248, .green = 248, .blue = 250, .alpha = 255},
      .clip = std::nullopt});
  AddText(list, regular, kBody, {.x = 10 * scale, .y = 30 * scale}, ink);
  AddText(list, bold, kBody, {.x = 110 * scale, .y = 30 * scale}, ink);
  AddText(list, regular, kTitle, {.x = 10 * scale, .y = 70 * scale}, ink);
  AddText(list, bold, kTitle, {.x = 130 * scale, .y = 70 * scale}, ink);
  list.emplace_back(
      FillRect{.rect = {.x = 10 * scale,
                        .y = 90 * scale,
                        .width = 70 * scale,
                        .height = 40 * scale},
               .colour = {.red = 255, .green = 235, .blue = 200, .alpha = 255},
               .clip = std::nullopt});
  AddText(list, bold, kTitle, {.x = 10 * scale, .y = 120 * scale}, ink,
          PixelRect{.x = static_cast<int>(10 * scale),
                    .y = static_cast<int>(90 * scale),
                    .width = static_cast<int>(70 * scale),
                    .height = static_cast<int>(40 * scale)});
  return list;
}

void TestTheTextCaseMatchesItsReference() {
  CHECK(MatchesReference("text", Draw(TextCase(1), 256, 160)));
}

void TestTheScaleTwoCaseMatchesItsReference() {
  DrawList list = RoundedCase(2);
  const DrawList text = TextCase(2);
  list.insert(list.end(), text.begin() + 1, text.end());
  CHECK(MatchesReference("scale-2", Draw(list, 512, 320)));
}

void TestTheScaleOneAndAHalfCaseMatchesItsReference() {
  DrawList list = RoundedCase(1.5);
  const DrawList text = TextCase(1.5);
  list.insert(list.end(), text.begin() + 1, text.end());
  const DrawList cursor = CursorCase(1.5);
  list.insert(list.end(), cursor.begin() + 1, cursor.end());
  CHECK(MatchesReference("scale-1.5", Draw(list, 384, 240)));
}

// The scene at 1280 by 800 and scale 1 with the shipped theme: the background
// and the cursor (system-settings R9).
class SceneFixture {
 public:
  explicit SceneFixture(Variant variant)
      : theme_(Resolve(ShippedTheme(), variant)) {}

  [[nodiscard]] DrawList Frame(const PointF &pointer) const {
    DrawList list;
    DrawScene(list, {.width = 1280, .height = 800, .scale = 1}, theme_);
    DrawCursor(list, pointer, 1, theme_);
    return list;
  }

 private:
  ResolvedTheme theme_;
};

// Covers: system-settings R9, R29: the screen with no window, the pointer at
// the centre.
void TestTheBackgroundCasesMatchTheirReferences() {
  const SceneFixture light(Variant::kLight);
  CHECK(MatchesReference("background-light",
                         Draw(light.Frame({640, 400}), 1280, 800)));
  const SceneFixture dark(Variant::kDark);
  CHECK(MatchesReference("background-dark",
                         Draw(dark.Frame({640, 400}), 1280, 800)));
}

// A drawing on the shipped theme's desktop, `width` by `height`, that `body`
// adds to given the theme and its fonts, matches the reference `name`.
template <typename Body>
void ExpectOnTheDesktopMatches(const char *name, int width, int height,
                               Body body) {
  const Theme source = ShippedTheme();
  const ResolvedTheme theme = Resolve(source, Variant::kLight);
  MemoryFonts files = MemoryFonts::Vendored(source);
  auto fonts = Fonts::Load(source, 1, files);
  CHECK(fonts.has_value());
  if (!fonts) {
    return;
  }
  DrawList list;
  list.emplace_back(FillRect{.rect = {.x = 0,
                                      .y = 0,
                                      .width = static_cast<double>(width),
                                      .height = static_cast<double>(height)},
                             .colour = theme.At(ColourRole::kDesktopBackground),
                             .clip = std::nullopt});
  body(list, theme, *fonts);
  CHECK(MatchesReference(name, Draw(list, width, height)));
}

// R42's `decorations` case: 512 by 320, a focused window, an unfocused one, an
// unresponsive one and a focused one whose close button is hovered, each with
// a stand-in for its content in `window.background`.
void TestTheDecorationsCaseMatchesItsReference() {
  ExpectOnTheDesktopMatches(
      "decorations", 512, 320,
      [](DrawList &list, const ResolvedTheme &theme, Fonts &fonts) {
        // NOLINTBEGIN(misc-non-private-member-variables-in-classes)
        // A plain record of the case.
        struct Case {
          PixelRect content;
          const char *title = "";
          bool focused = false;
          bool hovered = false;
          bool unresponsive = false;
        };
        // NOLINTEND(misc-non-private-member-variables-in-classes)
        const std::array<Case, 4> windows = {{
            {.content = {.x = 16, .y = 40, .width = 220, .height = 100},
             .title = "Focused",
             .focused = true,
             .hovered = false,
             .unresponsive = false},
            {.content = {.x = 268, .y = 40, .width = 220, .height = 100},
             .title = "Inactive",
             .focused = false,
             .hovered = false,
             .unresponsive = false},
            {.content = {.x = 16, .y = 192, .width = 220, .height = 100},
             .title = "Unresponsive",
             .focused = false,
             .hovered = false,
             .unresponsive = true},
            {.content = {.x = 268, .y = 192, .width = 220, .height = 100},
             .title = "Close hovered",
             .focused = true,
             .hovered = true,
             .unresponsive = false},
        }};
        for (const Case &entry : windows) {
          Window window;
          window.title = entry.title;
          window.content = entry.content;
          window.unresponsive = entry.unresponsive;
          list.emplace_back(FillRect{
              .rect = {.x = static_cast<double>(entry.content.x),
                       .y = static_cast<double>(entry.content.y),
                       .width = static_cast<double>(entry.content.width),
                       .height = static_cast<double>(entry.content.height)},
              .colour = theme.At(ColourRole::kWindowBackground),
              .clip = std::nullopt});
          DrawDecorations(list, window, entry.focused, entry.hovered, false,
                          theme, fonts, 1);
        }
      });
}

// toolkit-demo R70's `decorations 2` case: 640 by 400, a window whose app is
// not responding (its title bar in the unresponsive fill, its content live and
// with no overlay, its title saying so) and each resize cursor: the horizontal,
// the vertical and the two diagonal two-headed arrows, over the desktop.
void TestTheDecorationsTwoCaseMatchesItsReference() {
  ExpectOnTheDesktopMatches(
      "decorations-2", 640, 400,
      [](DrawList &list, const ResolvedTheme &theme, Fonts &fonts) {
        Window window;
        window.title = "Notes";
        window.content = {.x = 32, .y = 64, .width = 360, .height = 240};
        list.emplace_back(
            FillRect{.rect = {.x = 32, .y = 64, .width = 360, .height = 240},
                     .colour = theme.At(ColourRole::kWindowBackground),
                     .clip = std::nullopt});
        DrawDecorations(list, window, true, false, true, theme, fonts, 1);
        const std::array<std::pair<CursorShape, PointF>, 4> cursors = {{
            {CursorShape::kHorizontal, {.x = 480, .y = 100}},
            {CursorShape::kVertical, {.x = 560, .y = 100}},
            {CursorShape::kDiagonalDown, {.x = 480, .y = 200}},
            {CursorShape::kDiagonalUp, {.x = 560, .y = 200}},
        }};
        for (const auto &[shape, at] : cursors) {
          DrawCursor(list, at, 1, theme, shape);
        }
      });
}

// A moved cursor redrawn from its damage alone matches a full redraw.
void TestAMovedCursorFromDamageMatchesAFullRedraw() {
  const SceneFixture scene(Variant::kLight);
  Image held(1280, 800, 0);
  CpuRenderer renderer;
  PixelTarget target = held.Target();
  const Region all(PixelRect{.x = 0, .y = 0, .width = 1280, .height = 800});
  renderer.Render(scene.Frame({.x = 640, .y = 400}), all, target);
  const DrawList next = scene.Frame({.x = 700, .y = 450});
  // The old and the new cursor's bounds, in one rectangle.
  renderer.Render(
      next, Region(PixelRect{.x = 639, .y = 399, .width = 73, .height = 70}),
      target);
  CHECK(OfflineMatch(held, Draw(next, 1280, 800)));
}

// The pixels of a w by h image whose pixel (x, y) is Rgb(x, y, 7): each
// pixel says where it is, so a copy shows which of them went where.
std::vector<std::uint32_t> Gradient(int width, int height, int stride) {
  std::vector<std::uint32_t> pixels(
      static_cast<std::size_t>(stride) * static_cast<std::size_t>(height),
      0x00FFFFFFU);
  for (int y = 0; y < height; ++y) {
    for (int x = 0; x < width; ++x) {
      pixels.at(
          (static_cast<std::size_t>(y) * static_cast<std::size_t>(stride)) +
          static_cast<std::size_t>(x)) =
          Rgb(static_cast<std::uint32_t>(x), static_cast<std::uint32_t>(y), 7);
    }
  }
  return pixels;
}

DrawList OneImage(const std::vector<std::uint32_t> &pixels, int width,
                  int height, int stride, const PixelRect &dest,
                  std::optional<PixelRect> clip = std::nullopt) {
  DrawList list;
  list.emplace_back(DrawImage{.source = {.pixels = pixels,
                                         .width = width,
                                         .height = height,
                                         .stride = stride},
                              .dest = dest,
                              .clip = clip});
  return list;
}

// R65's `composite` case: the card and two overlapping windows from canned
// buffers, 640 by 400, the second one focused. Then the first is raised and
// focused, and the frame drawn from that damage over a canary is, inside the
// damage, a full redraw's, and outside it the canary.
void TestTheCompositeCaseMatchesItsReference() {
  const Theme source = ShippedTheme();
  MemoryFonts files = MemoryFonts::Vendored(source);
  auto fonts = Fonts::Load(source, 1, files);
  CHECK(fonts.has_value());
  if (!fonts) {
    return;
  }
  Session session({.width = 640, .height = 400, .scale = 1}, source, *fonts);
  WindowStack stack(640, 400);
  const WindowKey back{.app = 1, .id = 1};
  const WindowKey front{.app = 1, .id = 2};
  stack.Place(back, "Back", 240, 140);
  stack.Place(front, "Front", 240, 140);
  stack.Find(back)->shown =
      std::make_unique<PixelBlock>(Gradient(240, 140, 240), 240, 140);
  stack.Find(front)->shown =
      std::make_unique<PixelBlock>(Gradient(240, 140, 240), 240, 140);
  const Frame first = session.BuildFrame(1, stack);
  CHECK(MatchesReference("composite", Draw(first.list, 640, 400)));
  session.FrameShown(1);
  static_cast<void>(session.BuildFrame(0, stack));
  session.FrameShown(0);

  const PixelRect back_frame = FrameOf(stack.Find(back)->content);
  const PixelRect front_frame = FrameOf(stack.Find(front)->content);
  stack.Raise(back);
  stack.Focus(back);
  session.DamageUnits(back_frame);
  session.DamageUnits(front_frame);
  const Frame second = session.BuildFrame(1, stack);
  const Image full = Draw(second.list, 640, 400);
  Image partial(640, 400, kCanary);
  CpuRenderer renderer;
  PixelTarget target = partial.Target();
  renderer.Render(second.list, second.clip, target);
  bool outside_kept = true;
  bool inside_matches = true;
  for (int y = 0; y < 400; ++y) {
    for (int x = 0; x < 640; ++x) {
      if (second.clip.Covers({.x = x, .y = y, .width = 1, .height = 1})) {
        inside_matches =
            inside_matches && OfflineMatch(Image(1, 1, partial.At(x, y)),
                                           Image(1, 1, full.At(x, y)));
      } else {
        outside_kept = outside_kept && partial.At(x, y) == kCanary;
      }
    }
  }
  CHECK(inside_matches);
  CHECK(outside_kept);
  // Only the two windows' frames were drawn: nothing of the card's corners.
  CHECK(!second.clip.Covers({0, 0, 1, 1}));
}

void TestAnImageOfTheSizeOfItsBoxIsCopiedPixelForPixel() {
  const std::vector<std::uint32_t> pixels = Gradient(3, 2, 3);
  const Image image =
      Draw(OneImage(pixels, 3, 2, 3, {.x = 2, .y = 1, .width = 3, .height = 2}),
           8, 5, kCanary);
  for (int y = 0; y < 2; ++y) {
    for (int x = 0; x < 3; ++x) {
      CHECK(image.At(2 + x, 1 + y) == Rgb(static_cast<std::uint32_t>(x),
                                          static_cast<std::uint32_t>(y), 7));
    }
  }
  // Nothing outside the box changed.
  CHECK(image.At(1, 1) == kCanary);
  CHECK(image.At(5, 1) == kCanary);
  CHECK(image.At(2, 0) == kCanary);
  CHECK(image.At(2, 3) == kCanary);
}

void TestAnImageIsCopiedNotBlended() {
  // The source's high byte is not a transparency, and what was there is gone.
  const std::vector<std::uint32_t> pixels = {0x00123456U};
  const Image image =
      Draw(OneImage(pixels, 1, 1, 1, {.x = 0, .y = 0, .width = 1, .height = 1}),
           1, 1, Rgb(200, 200, 200));
  CHECK(image.At(0, 0) == 0x00123456U);
}

// Covers: toolkit-demo R19, R15 (an image's alpha, which opacity uses)
void TestAnImageWithAlphaIsBlendedOverWhatIsThere() {
  const std::vector<std::uint32_t> pixels = {Rgb(200, 100, 0), Rgb(0, 0, 255)};
  DrawList list =
      OneImage(pixels, 2, 1, 2, {.x = 0, .y = 0, .width = 2, .height = 1});
  std::get<DrawImage>(list.front()).alpha = 128;
  const Image image = Draw(list, 2, 1, Rgb(0, 100, 200));
  // Each channel is (source * alpha + below * (255 - alpha)) / 255, rounded.
  CHECK(image.At(0, 0) == Rgb(100, 100, 100));
  CHECK(image.At(1, 0) == Rgb(0, 50, 228));
  std::get<DrawImage>(list.front()).alpha = 0;
  const Image nothing = Draw(list, 2, 1, Rgb(0, 100, 200));
  CHECK(nothing.At(0, 0) == Rgb(0, 100, 200));
  CHECK(nothing.At(1, 0) == Rgb(0, 100, 200));
  std::get<DrawImage>(list.front()).alpha = 255;
  CHECK(Draw(list, 2, 1, Rgb(0, 100, 200)).At(0, 0) == Rgb(200, 100, 0));
}

void TestAScaledImageWithAlphaIsBlendedAtEachPixelItCovers() {
  const std::vector<std::uint32_t> pixels = {Rgb(255, 255, 255)};
  DrawList list =
      OneImage(pixels, 1, 1, 1, {.x = 0, .y = 0, .width = 3, .height = 2});
  std::get<DrawImage>(list.front()).alpha = 51;
  const Image image = Draw(list, 3, 2, Rgb(0, 0, 0));
  for (int y = 0; y < 2; ++y) {
    for (int x = 0; x < 3; ++x) {
      CHECK(image.At(x, y) == Rgb(51, 51, 51));
    }
  }
}

// A premultiplied pixel: its colour channels already scaled by `alpha`.
std::uint32_t Premultiplied(std::uint32_t alpha, std::uint32_t red,
                            std::uint32_t green, std::uint32_t blue) {
  return (alpha << 24U) | Rgb(red, green, blue);
}

DrawList OnePremultipliedImage(const std::vector<std::uint32_t> &pixels,
                               int width, int height, const PixelRect &dest) {
  DrawList list;
  list.emplace_back(DrawImage{.source = {.pixels = pixels,
                                         .width = width,
                                         .height = height,
                                         .stride = width,
                                         .premultiplied = true},
                              .dest = dest,
                              .clip = std::nullopt});
  return list;
}

void TestAPremultipliedPixelIsBlendedSourceOverWhatIsThere() {
  const std::vector<std::uint32_t> pixels = {Premultiplied(0, 0, 0, 0),
                                             Premultiplied(255, 32, 64, 96),
                                             Premultiplied(128, 64, 32, 16)};
  const Image image =
      Draw(OnePremultipliedImage(pixels, 3, 1,
                                 {.x = 0, .y = 0, .width = 3, .height = 1}),
           3, 1, Rgb(0, 100, 200));
  // Alpha 0 leaves what was there, and 255 replaces it.
  CHECK(image.At(0, 0) == Rgb(0, 100, 200));
  CHECK(image.At(1, 0) == Rgb(32, 64, 96));
  // Each channel is source + (below * (255 - alpha) + 127) / 255.
  CHECK(image.At(2, 0) == Rgb(64, 82, 116));
}

void TestAPremultipliedImageIsScaledByNearestNeighbourAndBlended() {
  const std::vector<std::uint32_t> pixels = {Premultiplied(255, 9, 8, 7),
                                             Premultiplied(0, 0, 0, 0)};
  const Image image =
      Draw(OnePremultipliedImage(pixels, 2, 1,
                                 {.x = 0, .y = 0, .width = 4, .height = 1}),
           4, 1, Rgb(10, 20, 30));
  CHECK(image.At(0, 0) == Rgb(9, 8, 7));
  CHECK(image.At(1, 0) == Rgb(9, 8, 7));
  CHECK(image.At(2, 0) == Rgb(10, 20, 30));
  CHECK(image.At(3, 0) == Rgb(10, 20, 30));
}

void TestAPremultipliedImageTakesTheImagesOpacityToo() {
  const std::vector<std::uint32_t> pixels = {Premultiplied(255, 200, 100, 0)};
  DrawList list = OnePremultipliedImage(
      pixels, 1, 1, {.x = 0, .y = 0, .width = 1, .height = 1});
  std::get<DrawImage>(list.front()).alpha = 128;
  // As an opaque pixel of Rgb(200, 100, 0) at alpha 128 is.
  CHECK(Draw(list, 1, 1, Rgb(0, 100, 200)).At(0, 0) == Rgb(100, 100, 100));
  std::get<DrawImage>(list.front()).alpha = 0;
  CHECK(Draw(list, 1, 1, Rgb(0, 100, 200)).At(0, 0) == Rgb(0, 100, 200));
}

void TestAnImageThatIsNotPremultipliedIgnoresItsAlphaByte() {
  const std::vector<std::uint32_t> pixels = {Premultiplied(0, 1, 2, 3)};
  const Image image =
      Draw(OneImage(pixels, 1, 1, 1, {.x = 0, .y = 0, .width = 1, .height = 1}),
           1, 1, Rgb(200, 200, 200));
  CHECK(image.At(0, 0) == Premultiplied(0, 1, 2, 3));
}

void TestARowsPaddingIsNotCopied() {
  const std::vector<std::uint32_t> pixels = Gradient(2, 2, 5);
  const Image image =
      Draw(OneImage(pixels, 2, 2, 5, {.x = 0, .y = 0, .width = 2, .height = 2}),
           4, 2, kCanary);
  CHECK(image.At(1, 1) == Rgb(1, 1, 7));
  CHECK(image.At(2, 0) == kCanary);
  CHECK(image.At(2, 1) == kCanary);
}

void TestASmallImageIsScaledUpToItsBoxByNearestNeighbour() {
  const std::vector<std::uint32_t> pixels = Gradient(2, 2, 2);
  const Image image =
      Draw(OneImage(pixels, 2, 2, 2, {.x = 0, .y = 0, .width = 6, .height = 4}),
           6, 4);
  // Each source pixel covers three columns and two rows.
  for (int y = 0; y < 4; ++y) {
    for (int x = 0; x < 6; ++x) {
      CHECK(image.At(x, y) == Rgb(static_cast<std::uint32_t>(x / 3),
                                  static_cast<std::uint32_t>(y / 2), 7));
    }
  }
}

void TestALargeImageIsScaledDownToItsBoxByNearestNeighbour() {
  const std::vector<std::uint32_t> pixels = Gradient(8, 6, 8);
  const Image image =
      Draw(OneImage(pixels, 8, 6, 8, {.x = 0, .y = 0, .width = 4, .height = 3}),
           4, 3);
  // Destination pixel (x, y) takes source pixel (x * 2, y * 2).
  for (int y = 0; y < 3; ++y) {
    for (int x = 0; x < 4; ++x) {
      CHECK(image.At(x, y) == Rgb(static_cast<std::uint32_t>(x * 2),
                                  static_cast<std::uint32_t>(y * 2), 7));
    }
  }
}

void TestAnUnevenScaleMapsEachPixelByTheFloorOfItsPlace() {
  const std::vector<std::uint32_t> pixels = Gradient(3, 1, 3);
  const Image image =
      Draw(OneImage(pixels, 3, 1, 3, {.x = 0, .y = 0, .width = 5, .height = 1}),
           5, 1);
  // x * 3 / 5 for x = 0 to 4: 0, 0, 1, 1, 2.
  const std::array<std::uint32_t, 5> wanted = {0, 0, 1, 1, 2};
  for (int x = 0; x < 5; ++x) {
    CHECK(image.At(x, 0) == Rgb(wanted.at(static_cast<std::size_t>(x)), 0, 7));
  }
}

void TestAnImageCutByItsClipAndTheRegionKeepsItsPlaceInTheBox() {
  const std::vector<std::uint32_t> pixels = Gradient(4, 4, 4);
  const DrawList list =
      OneImage(pixels, 4, 4, 4, {.x = 2, .y = 2, .width = 8, .height = 8},
               PixelRect{.x = 3, .y = 3, .width = 4, .height = 4});
  const Image whole = Draw(list, 12, 12, kCanary);
  CHECK(whole.At(3, 3) == Rgb(0, 0, 7));
  CHECK(whole.At(6, 6) == Rgb(2, 2, 7));
  CHECK(whole.At(2, 2) == kCanary);
  CHECK(whole.At(7, 7) == kCanary);
  // Drawn in two parts, by two regions, it is the same image.
  Image parts(12, 12, kCanary);
  CpuRenderer renderer;
  PixelTarget target = parts.Target();
  renderer.Render(list,
                  Region(PixelRect{.x = 0, .y = 0, .width = 5, .height = 12}),
                  target);
  renderer.Render(list,
                  Region(PixelRect{.x = 5, .y = 0, .width = 7, .height = 12}),
                  target);
  CHECK(parts.pixels == whole.pixels);
}

// Whether every pixel of `image` inside `drawn` shows the source pixel its
// place in `dest` takes of a `Gradient` 7 by 5, and every other is untouched.
bool ShowsItsSourcePixels(const Image &image, const PixelRect &dest,
                          const PixelRect &drawn) {
  for (int y = 0; y < image.height; ++y) {
    for (int x = 0; x < image.width; ++x) {
      const bool inside = x >= drawn.x && x < drawn.Right() && y >= drawn.y &&
                          y < drawn.Bottom();
      const std::uint32_t wanted =
          inside
              ? Rgb(static_cast<std::uint32_t>((x - dest.x) * 7 / dest.width),
                    static_cast<std::uint32_t>((y - dest.y) * 5 / dest.height),
                    7)
              : kCanary;
      if (image.At(x, y) != wanted) {
        return false;
      }
    }
  }
  return true;
}

// Covers: canvas-slider R25: the pixels of a scaled piece that its clip cuts
// anywhere within a source pixel, grown unevenly and by eight, and shrunk.
void TestAScaledImageCutAnywhereInASourcePixelKeepsItsPixels() {
  constexpr int kSide = 64;
  const std::vector<std::uint32_t> pixels = Gradient(7, 5, 7);
  const std::array<PixelRect, 3> boxes = {
      {{.x = -3, .y = -2, .width = 56, .height = 40},
       {.x = -3, .y = -2, .width = 19, .height = 13},
       {.x = -3, .y = -2, .width = 5, .height = 4}}};
  for (const PixelRect &dest : boxes) {
    for (int offset = 0; offset <= 8; ++offset) {
      const PixelRect clip{
          .x = offset, .y = offset, .width = kSide, .height = kSide};
      const Image image =
          Draw(OneImage(pixels, 7, 5, 7, dest, clip), kSide, kSide, kCanary);
      const PixelRect drawn{.x = offset,
                            .y = offset,
                            .width = std::max(0, dest.Right() - offset),
                            .height = std::max(0, dest.Bottom() - offset)};
      CHECK(ShowsItsSourcePixels(image, dest, drawn));
    }
  }
}

void TestAnImagePartlyOffTheTargetIsCut() {
  const std::vector<std::uint32_t> pixels = Gradient(4, 4, 4);
  const Image image = Draw(
      OneImage(pixels, 4, 4, 4, {.x = -2, .y = -1, .width = 4, .height = 4}), 3,
      3, kCanary);
  CHECK(image.At(0, 0) == Rgb(2, 1, 7));
  CHECK(image.At(1, 2) == Rgb(3, 3, 7));
  CHECK(image.At(2, 0) == kCanary);
  CHECK(image.At(0, 2) == Rgb(2, 3, 7));
}

void TestAnImageThatIsNotWhatItSaysItIsDrawsNothing() {
  const std::vector<std::uint32_t> pixels = Gradient(3, 3, 3);
  const PixelRect box{.x = 0, .y = 0, .width = 3, .height = 3};
  // Too few pixels for its height and stride, a stride shorter than its
  // width, no pixels, and a zero or negative size.
  const std::vector<std::uint32_t> few(pixels.begin(), pixels.begin() + 7);
  for (const DrawList &list :
       {OneImage(few, 3, 3, 3, box), OneImage(pixels, 3, 3, 2, box),
        OneImage({}, 3, 3, 3, box), OneImage(pixels, 0, 3, 3, box),
        OneImage(pixels, 3, 0, 3, box), OneImage(pixels, -3, 3, 3, box),
        OneImage(pixels, 3, 3, 3, {.x = 0, .y = 0, .width = 0, .height = 3})}) {
    const Image image = Draw(list, 3, 3, kCanary);
    CHECK(std::ranges::all_of(image.pixels,
                              [](std::uint32_t p) { return p == kCanary; }));
  }
}

void TestAViewThatEndsExactlyAtItsLastRowIsDrawn() {
  // The last row needs only `width` pixels, not a whole stride.
  std::vector<std::uint32_t> pixels = Gradient(2, 2, 4);
  pixels.resize(4 + 2);
  const Image image =
      Draw(OneImage(pixels, 2, 2, 4, {.x = 0, .y = 0, .width = 2, .height = 2}),
           2, 2);
  CHECK(image.At(1, 1) == Rgb(1, 1, 7));
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestAnOpaqueRectangleReplacesItsPixels();
  TestEdgesBetweenPixelsAreAntiAliased();
  TestARectangleInsideOnePixelCoversPartOfIt();
  TestSourceOverBlendingIsInteger();
  TestBlendingAColourOverItselfChangesNothing();
  TestFullAndNoAlphaAreExact();
  TestCoverageAndAlphaMultiply();
  TestOnlyTheRegionIsDrawn();
  TestACommandsClipCutsItsDrawing();
  TestAnythingOffTheTargetIsLeftOut();
  TestTheStrideKeepsItsPadding();
  TestACommandThatMissesTheClipIsNotDispatched();
  TestEachRectangleDispatchesTheCommandsThatReachIt();
  TestCountsAreOfTheLastRender();
  TestNothingIsDrawnForAnEmptyRegion();
  TestTheFillCaseMatchesItsReference();
  TestTheBlendCaseMatchesItsReference();
  TestTheDamageCaseKeepsWhatIsOutsideTheDamage();
  TestARoundedCornerIsCoveredByTheDistanceToItsArc();
  TestTheStraightSidesOfARoundedRectangleAreFilled();
  TestTheFourCornersMirrorEachOther();
  TestARadiusOfZeroIsARectangle();
  TestARadiusPastHalfTheSideMakesAPill();
  TestARoundedRectangleStaysInsideItsClipAndRegion();
  TestARoundedRectangleOffTheTargetIsCut();
  TestATranslucentRoundedRectangleBlendsItsInterior();
  TestABorderIsDrawnInsideItsRectangle();
  TestABorderWiderThanTheRectangleHasNoInsideAndFillsIt();
  TestABordersSidesAreAsWideAsItsWidth();
  TestABordersCornerIsTheOuterArcLessTheInnerOne();
  TestAFractionalBorderIsPartlyCoveredAtItsInnerEdge();
  TestABorderAsWideAsHalfTheRectangleFillsIt();
  TestABorderStaysInsideItsClip();
  TestTheRoundedCaseMatchesItsReference();
  TestTheBorderCaseMatchesItsReference();
  TestAPolygonIsCoveredByTheAreaOfEachPixel();
  TestAPolygonOfARectangleMatchesTheRectangle();
  TestAPolygonsWindingDoesNotMatter();
  TestAPolygonWithoutAreaDrawsNothing();
  TestAPolygonStaysInsideItsClipAndTheTarget();
  TestAnOutlineIsCentredOnItsEdges();
  TestAnOutlinesJoinsAreRound();
  TestAnOutlineIsAnAntiAliasedLineOfAnyWidth();
  TestAMaskIsBuiltOnceAndReusedAtAnotherWholePixelOffset();
  TestAMaskIsBuiltAgainForAnotherFractionOrWidth();
  TestTheLastFillAndTheLastOutlineAreKeptApart();
  TestEachRectangleOfARegionReusesTheMask();
  TestACursorAtAnotherPixelMatchesOneDrawnFresh();
  TestACursorPartlyOffTheTargetIsTheWholeOneCut();
  TestTheCursorCaseMatchesItsReference();
  TestAGlyphMaskIsPlacedFromItsPenAndBearings();
  TestAGlyphIsPlacedBelowItsRunsOriginByItsOwnOffset();
  TestAGlyphIsBlendedByItsCoverage();
  TestARunOfFullCoverageIsFilledWhateverIsUnderIt();
  TestEachGlyphOfARunIsDrawnAtItsOwnPen();
  TestAPenBetweenPixelsIsRoundedToTheNearestPixel();
  TestAGlyphIsCutByItsClipTheRegionAndTheTarget();
  TestAnEmptyMaskANullMaskAndAnEmptyRunDrawNothing();
  TestAnImageOfTheSizeOfItsBoxIsCopiedPixelForPixel();
  TestAnImageIsCopiedNotBlended();
  TestAnImageWithAlphaIsBlendedOverWhatIsThere();
  TestAPremultipliedPixelIsBlendedSourceOverWhatIsThere();
  TestAPremultipliedImageIsScaledByNearestNeighbourAndBlended();
  TestAPremultipliedImageTakesTheImagesOpacityToo();
  TestAnImageThatIsNotPremultipliedIgnoresItsAlphaByte();
  TestAScaledImageWithAlphaIsBlendedAtEachPixelItCovers();
  TestARowsPaddingIsNotCopied();
  TestASmallImageIsScaledUpToItsBoxByNearestNeighbour();
  TestALargeImageIsScaledDownToItsBoxByNearestNeighbour();
  TestAnUnevenScaleMapsEachPixelByTheFloorOfItsPlace();
  TestAnImageCutByItsClipAndTheRegionKeepsItsPlaceInTheBox();
  TestAScaledImageCutAnywhereInASourcePixelKeepsItsPixels();
  TestAnImagePartlyOffTheTargetIsCut();
  TestAnImageThatIsNotWhatItSaysItIsDrawsNothing();
  TestAViewThatEndsExactlyAtItsLastRowIsDrawn();
  TestTheTextCaseMatchesItsReference();
  TestTheScaleTwoCaseMatchesItsReference();
  TestTheScaleOneAndAHalfCaseMatchesItsReference();
  TestTheBackgroundCasesMatchTheirReferences();
  TestTheDecorationsCaseMatchesItsReference();
  TestTheDecorationsTwoCaseMatchesItsReference();
  TestTheCompositeCaseMatchesItsReference();
  TestAMovedCursorFromDamageMatchesAFullRedraw();
  return check_status();
}
