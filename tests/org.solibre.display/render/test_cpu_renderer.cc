// Covers: display-core R26, R27, R28, R41, R25; desktop R41
//
// The CPU renderer: fills with anti-aliased edges, integer source-over
// blending, the region and clip it draws inside, the commands it skips, and
// the reference images of the fill, blend and damage cases.
#include "render/cpu_renderer.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "../../support/check.h"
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

using solibre::display::ButtonState;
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
using solibre::display::Layout;
using solibre::display::PixelRect;
using solibre::display::PixelTarget;
using solibre::display::PointF;
using solibre::display::RectF;
using solibre::display::Region;
using solibre::display::Resolve;
using solibre::display::ResolvedTheme;
using solibre::display::SceneLayout;
using solibre::display::Session;
using solibre::display::StrokePolygon;
using solibre::display::StrokeRoundedRect;
using solibre::display::Theme;
using solibre::display::Variant;
using solibre::display::Window;
using solibre::display::WindowKey;
using solibre::display::WindowStack;
using solibre::display::testing::FakeShaper;
using solibre::display::testing::FolderToWrite;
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
constexpr Colour kWhite{255, 255, 255, 255};
constexpr Colour kRed{255, 0, 0, 255};
const solibre::display::FontRef kInterFile{"me.rsms.inter",
                                           "InterVariable.ttf"};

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
  renderer.Render(list, Region(PixelRect{0, 0, width, height}), target);
  return image;
}

void TestAnOpaqueRectangleReplacesItsPixels() {
  const Image image =
      Draw(One({{1, 1, 2, 2}, {10, 20, 30, 255}, std::nullopt}), 4, 4, kCanary);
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
      Draw(One({{0.5, 0.25, 2, 1}, kWhite, std::nullopt}), 4, 2);
  CHECK(image.At(1, 0) == Rgb(191, 191, 191));
  CHECK(image.At(0, 0) == Rgb(96, 96, 96));
  CHECK(image.At(2, 0) == Rgb(96, 96, 96));
  CHECK(image.At(1, 1) == Rgb(64, 64, 64));
  CHECK(image.At(0, 1) == Rgb(32, 32, 32));
  CHECK(image.At(3, 0) == 0);
}

void TestARectangleInsideOnePixelCoversPartOfIt() {
  const Image image =
      Draw(One({{0.25, 0.25, 0.5, 0.5}, kWhite, std::nullopt}), 2, 2);
  CHECK(image.At(0, 0) == Rgb(64, 64, 64));
  CHECK(image.At(1, 0) == 0);
}

void TestSourceOverBlendingIsInteger() {
  // 128 of 255 red over blue: 255 * 128 / 255 and 255 * 127 / 255, rounded.
  const Image image = Draw(One({{0, 0, 1, 1}, {255, 0, 0, 128}, std::nullopt}),
                           1, 1, Rgb(0, 0, 255));
  CHECK(image.At(0, 0) == Rgb(128, 0, 127));
}

void TestBlendingAColourOverItselfChangesNothing() {
  for (int alpha = 0; alpha < 256; ++alpha) {
    const auto a = static_cast<std::uint8_t>(alpha);
    const Image image = Draw(One({{0, 0, 1, 1}, {77, 200, 3, a}, std::nullopt}),
                             1, 1, Rgb(77, 200, 3));
    CHECK(image.At(0, 0) == Rgb(77, 200, 3));
  }
}

void TestFullAndNoAlphaAreExact() {
  const Image opaque = Draw(One({{0, 0, 1, 1}, {1, 2, 3, 255}, std::nullopt}),
                            1, 1, Rgb(9, 9, 9));
  CHECK(opaque.At(0, 0) == Rgb(1, 2, 3));
  const Image clear =
      Draw(One({{0, 0, 1, 1}, {1, 2, 3, 0}, std::nullopt}), 1, 1, Rgb(9, 9, 9));
  CHECK(clear.At(0, 0) == Rgb(9, 9, 9));
}

void TestCoverageAndAlphaMultiply() {
  // Half covered by a colour of alpha 128: 128 * 128 / 255 is 64.
  const Image image =
      Draw(One({{0, 0, 0.5, 1}, {255, 255, 255, 128}, std::nullopt}), 1, 1);
  CHECK(image.At(0, 0) == Rgb(64, 64, 64));
}

void TestOnlyTheRegionIsDrawn() {
  const DrawList list = One({{0, 0, 8, 8}, kWhite, std::nullopt});
  Image image(8, 8, kCanary);
  Region region(PixelRect{1, 1, 2, 2});
  region.Add(PixelRect{5, 4, 3, 1});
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
      Draw(One({{0, 0, 8, 8}, kWhite, PixelRect{2, 3, 2, 1}}), 8, 8, kCanary);
  CHECK(image.At(2, 3) == Rgb(255, 255, 255));
  CHECK(image.At(3, 3) == Rgb(255, 255, 255));
  CHECK(image.At(1, 3) == kCanary);
  CHECK(image.At(4, 3) == kCanary);
  CHECK(image.At(2, 2) == kCanary);
  CHECK(image.At(2, 4) == kCanary);
}

void TestAnythingOffTheTargetIsLeftOut() {
  const Image image =
      Draw(One({{-5, -5, 100, 7}, kWhite, std::nullopt}), 4, 4, kCanary);
  CHECK(image.At(0, 0) == Rgb(255, 255, 255));
  CHECK(image.At(3, 1) == Rgb(255, 255, 255));
  CHECK(image.At(0, 2) == kCanary);
  // A region reaching past the target is cut to it.
  Image wide(4, 4, kCanary);
  CpuRenderer renderer;
  PixelTarget target = wide.Target();
  renderer.Render(One({{0, 0, 100, 100}, kRed, std::nullopt}),
                  Region(PixelRect{-10, -10, 100, 100}), target);
  CHECK(wide.At(3, 3) == Rgb(255, 0, 0));
}

void TestTheStrideKeepsItsPadding() {
  // Rows of 3 pixels, 2 of them padding.
  std::vector<std::uint32_t> pixels(15, kCanary);
  PixelTarget target{pixels, 3, 3, 5};
  CpuRenderer renderer;
  renderer.Render(One({{0, 0, 10, 10}, kWhite, std::nullopt}),
                  Region(PixelRect{0, 0, 3, 3}), target);
  for (std::size_t i = 0; i < pixels.size(); ++i) {
    const bool padding = (i % 5) >= 3;
    CHECK(pixels.at(i) == (padding ? kCanary : Rgb(255, 255, 255)));
  }
}

void TestACommandThatMissesTheClipIsNotDispatched() {
  DrawList list;
  list.emplace_back(FillRect{{0, 0, 4, 4}, kWhite, std::nullopt});
  list.emplace_back(FillRect{{20, 20, 4, 4}, kWhite, std::nullopt});
  list.emplace_back(FillRect{{0, 0, 40, 40}, kWhite, PixelRect{30, 30, 2, 2}});
  Image image(32, 32, 0);
  CpuRenderer renderer;
  PixelTarget target = image.Target();
  renderer.Render(list, Region(PixelRect{0, 0, 8, 8}), target);
  CHECK(renderer.Counts().commands == 1);
  CHECK(renderer.Counts().masks_built == 0);
  renderer.Render(list, Region(PixelRect{0, 0, 32, 32}), target);
  CHECK(renderer.Counts().commands == 3);
}

void TestEachRectangleDispatchesTheCommandsThatReachIt() {
  DrawList list;
  list.emplace_back(FillRect{{0, 0, 32, 32}, kWhite, std::nullopt});
  list.emplace_back(FillRect{{0, 0, 4, 4}, kRed, std::nullopt});
  Image image(32, 32, 0);
  Region region(PixelRect{0, 0, 8, 8});
  region.Add(PixelRect{16, 16, 8, 8});
  CpuRenderer renderer;
  PixelTarget target = image.Target();
  renderer.Render(list, region, target);
  CHECK(renderer.Counts().commands == 3);
}

void TestCountsAreOfTheLastRender() {
  Image image(8, 8, 0);
  CpuRenderer renderer;
  PixelTarget target = image.Target();
  const DrawList list = One({{0, 0, 8, 8}, kWhite, std::nullopt});
  renderer.Render(list, Region(PixelRect{0, 0, 8, 8}), target);
  renderer.Render(DrawList{}, Region(PixelRect{0, 0, 8, 8}), target);
  CHECK(renderer.Counts().commands == 0);
}

void TestNothingIsDrawnForAnEmptyRegion() {
  Image image(4, 4, kCanary);
  CpuRenderer renderer;
  PixelTarget target = image.Target();
  renderer.Render(One({{0, 0, 4, 4}, kWhite, std::nullopt}), Region{}, target);
  CHECK(image.At(0, 0) == kCanary);
  CHECK(renderer.Counts().commands == 0);
}

DrawList FillCase() {
  DrawList list;
  list.emplace_back(
      FillRect{{0, 0, 256, 160}, {240, 240, 244, 255}, std::nullopt});
  list.emplace_back(
      FillRect{{16, 16, 80, 48}, {30, 90, 200, 255}, std::nullopt});
  list.emplace_back(
      FillRect{{112.5, 16.25, 60.5, 47.5}, {200, 60, 40, 255}, std::nullopt});
  list.emplace_back(FillRect{
      {16, 80, 100, 60}, {20, 140, 80, 255}, PixelRect{16, 80, 70, 40}});
  list.emplace_back(
      FillRect{{140.3, 80.7, 0.6, 50}, {0, 0, 0, 255}, std::nullopt});
  return list;
}

DrawList BlendCase() {
  DrawList list;
  list.emplace_back(
      FillRect{{0, 0, 256, 160}, {250, 250, 250, 255}, std::nullopt});
  list.emplace_back(
      FillRect{{20, 20, 100, 100}, {220, 30, 30, 255}, std::nullopt});
  list.emplace_back(
      FillRect{{80, 40, 100, 100}, {30, 30, 220, 255}, std::nullopt});
  list.emplace_back(
      FillRect{{50.5, 30.5, 120, 80}, {0, 160, 0, 128}, std::nullopt});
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
      FillRect{{150.25, 60.5, 70, 50}, {255, 200, 0, 200}, std::nullopt});
  const Image full = Draw(second, 256, 160);
  Region damage(PixelRect{40, 30, 60, 40});
  damage.Add(PixelRect{140, 50, 90, 70});
  Image partial(256, 160, kCanary);
  CpuRenderer renderer;
  PixelTarget target = partial.Target();
  renderer.Render(second, damage, target);
  bool outside_kept = true;
  for (int y = 0; y < 160; ++y) {
    for (int x = 0; x < 256; ++x) {
      const PixelRect pixel{x, y, 1, 1};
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

DrawList RoundedOne(double radius, const RectF &rect = {0, 0, 16, 16}) {
  DrawList list;
  list.emplace_back(FillRoundedRect{rect, radius, kWhite, std::nullopt});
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
  const RectF rect{0.5, 0.25, 6.5, 5.5};
  const Image rounded = Draw(RoundedOne(0, rect), 8, 8);
  DrawList plain;
  plain.emplace_back(FillRect{rect, kWhite, std::nullopt});
  CHECK(rounded.pixels == Draw(plain, 8, 8).pixels);
}

void TestARadiusPastHalfTheSideMakesAPill() {
  const Image pill = Draw(RoundedOne(100, {0, 0, 16, 8}), 16, 8);
  const Image cut = Draw(RoundedOne(4, {0, 0, 16, 8}), 16, 8);
  CHECK(pill.pixels == cut.pixels);
  CHECK(pill.At(0, 0) == 0);
  CHECK(pill.At(8, 0) == Rgb(255, 255, 255));
  CHECK(pill.At(4, 4) == Rgb(255, 255, 255));
}

void TestARoundedRectangleStaysInsideItsClipAndRegion() {
  const Image image = Draw(
      [] {
        DrawList list;
        list.emplace_back(
            FillRoundedRect{{0, 0, 16, 16}, 4, kWhite, PixelRect{6, 0, 4, 16}});
        return list;
      }(),
      16, 16, kCanary);
  CHECK(image.At(5, 8) == kCanary);
  CHECK(image.At(10, 8) == kCanary);
  CHECK(image.At(6, 8) == Rgb(255, 255, 255));
  CHECK(image.At(9, 15) == Rgb(255, 255, 255));
  // The clip also cuts a corner: its arc pixels fall outside the clip.
  const Image corner = Draw(
      [] {
        DrawList list;
        list.emplace_back(
            FillRoundedRect{{0, 0, 16, 16}, 4, kWhite, PixelRect{0, 0, 3, 3}});
        return list;
      }(),
      16, 16, kCanary);
  CHECK(corner.At(0, 0) == kCanary);
  CHECK(corner.At(2, 2) == Rgb(255, 255, 255));
  CHECK(corner.At(3, 3) == kCanary);
}

void TestARoundedRectangleOffTheTargetIsCut() {
  const Image image = Draw(RoundedOne(6, {-4, -4, 12, 12}), 8, 8, kCanary);
  CHECK(image.At(0, 0) == Rgb(255, 255, 255));
  CHECK(image.At(7, 7) == kCanary);
  const Image far = Draw(RoundedOne(6, {4, 4, 100, 100}), 8, 8, kCanary);
  CHECK(far.At(7, 7) == Rgb(255, 255, 255));
  CHECK(far.At(3, 3) == kCanary);
}

void TestATranslucentRoundedRectangleBlendsItsInterior() {
  const Image image = Draw(
      [] {
        DrawList list;
        list.emplace_back(FillRoundedRect{
            {0, 0, 16, 16}, 4, {255, 255, 255, 128}, std::nullopt});
        return list;
      }(),
      16, 16);
  CHECK(image.At(8, 8) == Rgb(128, 128, 128));
  CHECK(image.At(0, 0) == 0);
}

DrawList BorderOne(double radius, double width,
                   const RectF &rect = {0, 0, 16, 16}) {
  DrawList list;
  list.emplace_back(
      StrokeRoundedRect{rect, radius, width, kWhite, std::nullopt});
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
  const Image image = Draw(BorderOne(0, 2, {2, 2, 3, 3}), 8, 8);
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
            {0, 0, 16, 16}, 4, 2, kWhite, PixelRect{0, 4, 16, 8}});
        return list;
      }(),
      16, 16, kCanary);
  CHECK(image.At(8, 0) == kCanary);
  CHECK(image.At(0, 8) == Rgb(255, 255, 255));
  CHECK(image.At(8, 8) == kCanary);
}

RectF Scaled(const RectF &rect, double scale) {
  return {rect.x * scale, rect.y * scale, rect.width * scale,
          rect.height * scale};
}

DrawList RoundedCase(double scale = 1) {
  DrawList list;
  list.emplace_back(FillRect{
      Scaled({0, 0, 256, 160}, scale), {236, 238, 242, 255}, std::nullopt});
  const auto add = [&](const RectF &rect, double radius, const Colour &colour,
                       std::optional<PixelRect> clip = std::nullopt) {
    list.emplace_back(
        FillRoundedRect{Scaled(rect, scale), radius * scale, colour, clip});
  };
  add({12, 12, 60, 40}, 0, {40, 90, 200, 255});
  add({84, 12, 60, 40}, 4, {200, 70, 50, 255});
  add({156, 12, 60, 40}, 12, {30, 140, 80, 255});
  add({12.5, 64.25, 90, 30}, 100, {120, 60, 160, 255});
  add({120, 64, 50, 50}, 25, {20, 20, 20, 128});
  add({186.5, 70.5, 40, 70}, 9.5, {220, 160, 20, 255},
      PixelRect{static_cast<int>(186 * scale), static_cast<int>(80 * scale),
                static_cast<int>(41 * scale), static_cast<int>(40 * scale)});
  return list;
}

DrawList BorderCase() {
  DrawList list;
  list.emplace_back(
      FillRect{{0, 0, 256, 160}, {250, 250, 250, 255}, std::nullopt});
  list.emplace_back(StrokeRoundedRect{
      {12, 12, 100, 60}, 12, 1, {40, 90, 200, 255}, std::nullopt});
  list.emplace_back(StrokeRoundedRect{
      {128, 12, 100, 60}, 12, 2, {200, 70, 50, 255}, std::nullopt});
  list.emplace_back(StrokeRoundedRect{
      {12.5, 88.5, 100, 60}, 20, 2, {30, 140, 80, 255}, std::nullopt});
  list.emplace_back(StrokeRoundedRect{
      {128, 88, 100, 60}, 0, 2, {20, 20, 20, 255}, std::nullopt});
  list.emplace_back(StrokeRoundedRect{
      {148, 100, 60, 36}, 6, 3, {120, 60, 160, 128}, std::nullopt});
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
  list.emplace_back(FillPolygon{std::move(points), colour, clip});
  return list;
}

DrawList OutlineOne(std::vector<PointF> points, double width) {
  DrawList list;
  list.emplace_back(
      StrokePolygon{std::move(points), width, kWhite, std::nullopt});
  return list;
}

void TestAPolygonIsCoveredByTheAreaOfEachPixel() {
  // The triangle (0, 0), (8, 0), (0, 8): the diagonal cuts pixels in half.
  const Image image = Draw(PolygonOne({{0, 0}, {8, 0}, {0, 8}}), 8, 8);
  CHECK(image.At(0, 0) == Rgb(255, 255, 255));
  CHECK(image.At(7, 0) == Rgb(128, 128, 128));
  CHECK(image.At(3, 4) == Rgb(128, 128, 128));
  CHECK(image.At(4, 4) == 0);
  CHECK(image.At(7, 7) == 0);
}

void TestAPolygonOfARectangleMatchesTheRectangle() {
  const Image polygon = Draw(
      PolygonOne({{1.25, 1.5}, {5.25, 1.5}, {5.25, 4.5}, {1.25, 4.5}}), 8, 8);
  DrawList plain;
  plain.emplace_back(FillRect{{1.25, 1.5, 4, 3}, kWhite, std::nullopt});
  CHECK(OfflineMatch(polygon, Draw(plain, 8, 8)));
  CHECK(polygon.At(2, 2) == Rgb(255, 255, 255));
  CHECK(polygon.At(1, 2) == Rgb(191, 191, 191));
}

void TestAPolygonsWindingDoesNotMatter() {
  const Image forward = Draw(PolygonOne({{0.5, 0.5}, {7, 1}, {3, 7.5}}), 8, 8);
  const Image backward = Draw(PolygonOne({{3, 7.5}, {7, 1}, {0.5, 0.5}}), 8, 8);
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
  const Image image = Draw(PolygonOne({{-4, -4}, {20, -4}, {20, 20}, {-4, 20}},
                                      kWhite, PixelRect{2, 2, 3, 3}),
                           8, 8, kCanary);
  CHECK(image.At(2, 2) == Rgb(255, 255, 255));
  CHECK(image.At(4, 4) == Rgb(255, 255, 255));
  CHECK(image.At(1, 1) == kCanary);
  CHECK(image.At(5, 5) == kCanary);
  const Image whole =
      Draw(PolygonOne({{-4, -4}, {20, -4}, {20, 20}, {-4, 20}}), 8, 8);
  CHECK(whole.At(0, 0) == Rgb(255, 255, 255));
  CHECK(whole.At(7, 7) == Rgb(255, 255, 255));
}

void TestAnOutlineIsCentredOnItsEdges() {
  // A square 8 wide, outlined 2 wide: rows 3 and 4 hold its top edge.
  const Image image =
      Draw(OutlineOne({{4, 4}, {12, 4}, {12, 12}, {4, 12}}, 2), 16, 16);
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
  const Image image =
      Draw(OutlineOne({{4, 4}, {12, 4}, {12, 12}, {4, 12}}, 2), 16, 16);
  CHECK(image.At(3, 3) == Rgb(202, 202, 202));
  CHECK(image.At(2, 2) == 0);
  CHECK(image.At(11, 11) == Rgb(255, 255, 255));
  CHECK(image.At(12, 12) == Rgb(202, 202, 202));
}

void TestAnOutlineIsAnAntiAliasedLineOfAnyWidth() {
  const Image thin = Draw(OutlineOne({{1, 4}, {7, 4}}, 1), 8, 8);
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
  const std::vector<PointF> points{{x, y}, {x, y + 7}, {x + 7, y + 7}};
  list.emplace_back(FillPolygon{points, kWhite, std::nullopt});
  list.emplace_back(StrokePolygon{points, width, kRed, std::nullopt});
  return list;
}

void TestAMaskIsBuiltOnceAndReusedAtAnotherWholePixelOffset() {
  Image first(32, 32, 0);
  CpuRenderer renderer;
  PixelTarget target = first.Target();
  renderer.Render(TriangleAt(3.25, 4.5), Region(PixelRect{0, 0, 32, 32}),
                  target);
  CHECK(renderer.Counts().masks_built == 2);
  Image moved(32, 32, 0);
  PixelTarget moved_target = moved.Target();
  renderer.Render(TriangleAt(13.25, 17.5), Region(PixelRect{0, 0, 32, 32}),
                  moved_target);
  CHECK(renderer.Counts().masks_built == 0);
  CHECK(moved.pixels == Draw(TriangleAt(13.25, 17.5), 32, 32).pixels);
}

void TestAMaskIsBuiltAgainForAnotherFractionOrWidth() {
  Image image(32, 32, 0);
  CpuRenderer renderer;
  PixelTarget target = image.Target();
  const Region all(PixelRect{0, 0, 32, 32});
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
  const Region all(PixelRect{0, 0, 32, 32});
  renderer.Render(TriangleAt(3, 4), all, target);
  const DrawList other = PolygonOne({{20, 20}, {28, 20}, {20, 28}});
  renderer.Render(other, all, target);
  renderer.Render(TriangleAt(3, 4), all, target);
  // The fill was replaced by the other polygon; the outline was not.
  CHECK(renderer.Counts().masks_built == 1);
}

void TestEachRectangleOfARegionReusesTheMask() {
  Image image(32, 32, 0);
  CpuRenderer renderer;
  PixelTarget target = image.Target();
  Region region(PixelRect{0, 0, 6, 32});
  region.Add(PixelRect{6, 0, 6, 32});
  renderer.Render(TriangleAt(2, 2), region, target);
  CHECK(renderer.Counts().masks_built == 2);
  CHECK(renderer.Counts().commands == 4);
}

DrawList CursorList(double x, double y, double scale) {
  DrawList list;
  DrawCursor(list, {x, y}, scale, Resolve(SampleTheme(), Variant::kLight));
  return list;
}

void TestACursorAtAnotherPixelMatchesOneDrawnFresh() {
  Image image(64, 64, 0);
  CpuRenderer renderer;
  PixelTarget target = image.Target();
  const Region all(PixelRect{0, 0, 64, 64});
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
  DrawList list;
  list.emplace_back(FillRect{
      Scaled({0, 0, 256, 160}, scale), {236, 238, 242, 255}, std::nullopt});
  for (const PointF at :
       {PointF{120, 70}, PointF{250, 40}, PointF{60, 150}, PointF{248, 148}}) {
    DrawList cursor = CursorList(at.x * scale, at.y * scale, scale);
    std::get<FillPolygon>(cursor.at(0)).colour = {255, 255, 255, 255};
    std::get<StrokePolygon>(cursor.at(1)).colour = {20, 20, 30, 255};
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
    run->glyphs.push_back({mask, 10.0 * i, 0});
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
  list.emplace_back(DrawGlyphs{std::move(run), origin, colour, clip});
  return list;
}

void TestAGlyphMaskIsPlacedFromItsPenAndBearings() {
  // A 2 by 2 mask whose top left is 3 right of the pen and 4 above the
  // baseline, with the pen at (10, 20): its pixels are (13, 16) to (14, 17).
  const auto run = RunOf(MaskOfBytes(2, 2, {255, 255, 255, 255}, 3, 4));
  const Image image = Draw(GlyphsOne(run, {10, 20}), 24, 24, kCanary);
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
  auto run = std::make_shared<GlyphRun>();
  run->glyphs.push_back({MaskOfBytes(1, 1, {255}), 2, 3});
  const Image image = Draw(GlyphsOne(run, {10, 20}), 24, 24, kCanary);
  CHECK(image.At(12, 23) == Rgb(255, 255, 255));
  CHECK(image.At(12, 17) == kCanary);
}

void TestAGlyphIsBlendedByItsCoverage() {
  const auto run = RunOf(MaskOfBytes(4, 1, {0, 64, 128, 255}));
  const Image image = Draw(GlyphsOne(run, {0, 0}, {255, 255, 255, 255}), 4, 1);
  CHECK(image.At(0, 0) == 0);
  CHECK(image.At(1, 0) == Rgb(64, 64, 64));
  CHECK(image.At(2, 0) == Rgb(128, 128, 128));
  CHECK(image.At(3, 0) == Rgb(255, 255, 255));
  const Image faint = Draw(GlyphsOne(run, {0, 0}, {255, 255, 255, 128}), 4, 1);
  CHECK(faint.At(2, 0) == Rgb(64, 64, 64));
  CHECK(faint.At(3, 0) == Rgb(128, 128, 128));
}

void TestARunOfFullCoverageIsFilledWhateverIsUnderIt() {
  const auto run = RunOf(MaskOfBytes(6, 1, {255, 255, 255, 255, 255, 255}));
  const Image image =
      Draw(GlyphsOne(run, {0, 0}, {9, 8, 7, 255}), 6, 1, kCanary);
  for (int x = 0; x < 6; ++x) {
    CHECK(image.At(x, 0) == Rgb(9, 8, 7));
  }
}

void TestEachGlyphOfARunIsDrawnAtItsOwnPen() {
  FakeShaper shaper;
  const auto run = std::make_shared<const GlyphRun>(
      shaper.Shape(solibre::display::testing::kSampleBodyId, "ab"));
  const Image image = Draw(GlyphsOne(run, {5, 15}), 32, 20, kCanary);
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
  const Image down = Draw(GlyphsOne(run, {2.4, 3.6}), 8, 8, kCanary);
  CHECK(down.At(2, 4) == Rgb(255, 255, 255));
  const Image up = Draw(GlyphsOne(run, {2.6, 3.4}), 8, 8, kCanary);
  CHECK(up.At(3, 3) == Rgb(255, 255, 255));
}

void TestAGlyphIsCutByItsClipTheRegionAndTheTarget() {
  const auto run = RunOf(MaskOfBytes(8, 1, std::vector<std::uint8_t>(8, 255)));
  const Image clipped = Draw(
      GlyphsOne(run, {0, 0}, kWhite, PixelRect{2, 0, 3, 1}), 8, 1, kCanary);
  CHECK(clipped.At(1, 0) == kCanary);
  CHECK(clipped.At(2, 0) == Rgb(255, 255, 255));
  CHECK(clipped.At(4, 0) == Rgb(255, 255, 255));
  CHECK(clipped.At(5, 0) == kCanary);
  const Image off = Draw(GlyphsOne(run, {-4, 0}), 6, 1, kCanary);
  CHECK(off.At(3, 0) == Rgb(255, 255, 255));
  CHECK(off.At(4, 0) == kCanary);
  Image regional(8, 1, kCanary);
  CpuRenderer renderer;
  PixelTarget target = regional.Target();
  renderer.Render(GlyphsOne(run, {0, 0}), Region(PixelRect{6, 0, 10, 1}),
                  target);
  CHECK(regional.At(5, 0) == kCanary);
  CHECK(regional.At(6, 0) == Rgb(255, 255, 255));
}

void TestAnEmptyMaskANullMaskAndAnEmptyRunDrawNothing() {
  auto run = std::make_shared<GlyphRun>();
  run->glyphs.push_back({nullptr, 0, 0});
  run->glyphs.push_back(
      {std::make_shared<solibre::display::GlyphMask>(), 4, 0});
  const Image image = Draw(GlyphsOne(run, {0, 4}), 8, 8, kCanary);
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
      : loaded_(
            ThemeOfFonts({FontToken{"title", kInterFile, 24, weight},
                          FontToken{"body", kInterFile, 14, weight},
                          FontToken{"window-title", kInterFile, 13, weight}}),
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
  list.emplace_back(DrawGlyphs{
      std::make_shared<const GlyphRun>(inter.Get().Shape(font, "Solibre")),
      origin, colour, clip});
}

// `Solibre` at 14 and 24 units in weights 400 and 700, the last cut at a
// box's right edge.
DrawList TextCase(double scale) {
  Inter regular(scale, 400);
  Inter bold(scale, 700);
  const Colour ink{30, 30, 40, 255};
  DrawList list;
  list.emplace_back(FillRect{
      {0, 0, 256 * scale, 160 * scale}, {248, 248, 250, 255}, std::nullopt});
  AddText(list, regular, kBody, {10 * scale, 30 * scale}, ink);
  AddText(list, bold, kBody, {110 * scale, 30 * scale}, ink);
  AddText(list, regular, kTitle, {10 * scale, 70 * scale}, ink);
  AddText(list, bold, kTitle, {130 * scale, 70 * scale}, ink);
  list.emplace_back(FillRect{{10 * scale, 90 * scale, 70 * scale, 40 * scale},
                             {255, 235, 200, 255},
                             std::nullopt});
  AddText(
      list, bold, kTitle, {10 * scale, 120 * scale}, ink,
      PixelRect{static_cast<int>(10 * scale), static_cast<int>(90 * scale),
                static_cast<int>(70 * scale), static_cast<int>(40 * scale)});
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

// The scene at 1280 by 800 and scale 1 with the shipped theme and Inter.
class SceneFixture {
 public:
  explicit SceneFixture(Variant variant)
      : variant_(variant),
        source_(ShippedTheme()),
        theme_(Resolve(source_, variant)),
        files_(MemoryFonts::Vendored(source_)),
        fonts_(LoadFonts(source_, files_)),
        layout_(Layout({1280, 800, 1}, theme_, fonts_)) {}

  [[nodiscard]] const SceneLayout &Boxes() const { return layout_; }

  [[nodiscard]] DrawList Frame(const std::string &typed, ButtonState button,
                               const PointF &pointer) {
    DrawList list;
    DrawScene(list, layout_, {variant_, typed, button}, theme_, fonts_);
    DrawCursor(list, pointer, 1, theme_);
    return list;
  }

 private:
  static Fonts LoadFonts(const Theme &theme, MemoryFonts &files) {
    auto fonts = Fonts::Load(theme, 1, files);
    CHECK(fonts.has_value());
    return std::move(*fonts);
  }

  Variant variant_;
  Theme source_;
  ResolvedTheme theme_;
  MemoryFonts files_;
  Fonts fonts_;
  SceneLayout layout_;
};

void TestTheSceneCasesMatchTheirReferences() {
  SceneFixture light(Variant::kLight);
  CHECK(MatchesReference(
      "scene-light",
      Draw(light.Frame("Hi", ButtonState::kIdle, {640, 400}), 1280, 800)));
  SceneFixture dark(Variant::kDark);
  CHECK(MatchesReference(
      "scene-dark",
      Draw(dark.Frame("Hi", ButtonState::kIdle, {640, 400}), 1280, 800)));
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
  list.emplace_back(
      FillRect{{0, 0, static_cast<double>(width), static_cast<double>(height)},
               theme.At(ColourRole::kDesktopBackground),
               std::nullopt});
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
            {{16, 40, 220, 100}, "Focused", true, false, false},
            {{268, 40, 220, 100}, "Inactive", false, false, false},
            {{16, 192, 220, 100}, "Unresponsive", false, false, true},
            {{268, 192, 220, 100}, "Close hovered", true, true, false},
        }};
        for (const Case &entry : windows) {
          Window window;
          window.title = entry.title;
          window.content = entry.content;
          window.unresponsive = entry.unresponsive;
          list.emplace_back(
              FillRect{{static_cast<double>(entry.content.x),
                        static_cast<double>(entry.content.y),
                        static_cast<double>(entry.content.width),
                        static_cast<double>(entry.content.height)},
                       theme.At(ColourRole::kWindowBackground),
                       std::nullopt});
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
        window.content = {32, 64, 360, 240};
        list.emplace_back(FillRect{{32, 64, 360, 240},
                                   theme.At(ColourRole::kWindowBackground),
                                   std::nullopt});
        DrawDecorations(list, window, true, false, true, theme, fonts, 1);
        const std::array<std::pair<CursorShape, PointF>, 4> cursors = {{
            {CursorShape::kHorizontal, {480, 100}},
            {CursorShape::kVertical, {560, 100}},
            {CursorShape::kDiagonalDown, {480, 200}},
            {CursorShape::kDiagonalUp, {560, 200}},
        }};
        for (const auto &[shape, at] : cursors) {
          DrawCursor(list, at, 1, theme, shape);
        }
      });
}

bool IsWhole(const RectF &box) {
  return box.x == std::floor(box.x) && box.y == std::floor(box.y) &&
         box.width == std::floor(box.width) &&
         box.height == std::floor(box.height);
}

// The smoke test's boxes: one line for each, `<name> <x> <y> <width>
// <height>`, in screen pixels at scale 1.
std::string BoxLines(const SceneLayout &layout) {
  std::ostringstream lines;
  const auto line = [&](const char *name, const RectF &box) {
    CHECK(IsWhole(box));
    lines << name << " " << box.x << " " << box.y << " " << box.width << " "
          << box.height << "\n";
  };
  line("button", layout.button);
  line("field", layout.field);
  return lines.str();
}

void TestTheSmokeTestsBoxesAreTheLayoutsAtScaleOne() {
  const SceneFixture light(Variant::kLight);
  const std::string wanted = BoxLines(light.Boxes());
  if (const std::optional<std::string> folder = FolderToWrite()) {
    std::ofstream(*folder + "/scene-boxes.txt") << wanted;
    return;
  }
  std::ifstream file("tests/smoke/references/scene-boxes.txt");
  const std::string held((std::istreambuf_iterator<char>(file)),
                         std::istreambuf_iterator<char>());
  CHECK(held == wanted);
  // The card, 480 by 260, is centred on the screen; the button is 120 by 36
  // at its bottom right, inset by the theme's padding of 24.
  CHECK(wanted.starts_with("button 736 470 120 36\n"));
}

// R28 with text: a typed character redraws only the field's box, and the
// result is a full redraw's.
void TestATypedCharacterFromDamageMatchesAFullRedraw() {
  SceneFixture scene(Variant::kLight);
  Image held(1280, 800, 0);
  CpuRenderer renderer;
  PixelTarget target = held.Target();
  const Region all(PixelRect{0, 0, 1280, 800});
  renderer.Render(scene.Frame("Hi", ButtonState::kIdle, {640, 400}), all,
                  target);
  const DrawList next = scene.Frame("Hi!", ButtonState::kIdle, {640, 400});
  renderer.Render(next, Region(solibre::display::RoundOut(scene.Boxes().field)),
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
  list.emplace_back(DrawImage{{pixels, width, height, stride}, dest, clip});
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
  Session session({640, 400, 1}, source, *fonts);
  WindowStack stack(640, 400);
  const WindowKey back{1, 1};
  const WindowKey front{1, 2};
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
      if (second.clip.Covers({x, y, 1, 1})) {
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
      Draw(OneImage(pixels, 3, 2, 3, {2, 1, 3, 2}), 8, 5, kCanary);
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
      Draw(OneImage(pixels, 1, 1, 1, {0, 0, 1, 1}), 1, 1, Rgb(200, 200, 200));
  CHECK(image.At(0, 0) == 0x00123456U);
}

// Covers: toolkit-demo R19, R15 (an image's alpha, which opacity uses)
void TestAnImageWithAlphaIsBlendedOverWhatIsThere() {
  const std::vector<std::uint32_t> pixels = {Rgb(200, 100, 0), Rgb(0, 0, 255)};
  DrawList list = OneImage(pixels, 2, 1, 2, {0, 0, 2, 1});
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
  DrawList list = OneImage(pixels, 1, 1, 1, {0, 0, 3, 2});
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
  list.emplace_back(
      DrawImage{{pixels, width, height, width, true}, dest, std::nullopt});
  return list;
}

void TestAPremultipliedPixelIsBlendedSourceOverWhatIsThere() {
  const std::vector<std::uint32_t> pixels = {Premultiplied(0, 0, 0, 0),
                                             Premultiplied(255, 32, 64, 96),
                                             Premultiplied(128, 64, 32, 16)};
  const Image image = Draw(OnePremultipliedImage(pixels, 3, 1, {0, 0, 3, 1}), 3,
                           1, Rgb(0, 100, 200));
  // Alpha 0 leaves what was there, and 255 replaces it.
  CHECK(image.At(0, 0) == Rgb(0, 100, 200));
  CHECK(image.At(1, 0) == Rgb(32, 64, 96));
  // Each channel is source + (below * (255 - alpha) + 127) / 255.
  CHECK(image.At(2, 0) == Rgb(64, 82, 116));
}

void TestAPremultipliedImageIsScaledByNearestNeighbourAndBlended() {
  const std::vector<std::uint32_t> pixels = {Premultiplied(255, 9, 8, 7),
                                             Premultiplied(0, 0, 0, 0)};
  const Image image = Draw(OnePremultipliedImage(pixels, 2, 1, {0, 0, 4, 1}), 4,
                           1, Rgb(10, 20, 30));
  CHECK(image.At(0, 0) == Rgb(9, 8, 7));
  CHECK(image.At(1, 0) == Rgb(9, 8, 7));
  CHECK(image.At(2, 0) == Rgb(10, 20, 30));
  CHECK(image.At(3, 0) == Rgb(10, 20, 30));
}

void TestAPremultipliedImageTakesTheImagesOpacityToo() {
  const std::vector<std::uint32_t> pixels = {Premultiplied(255, 200, 100, 0)};
  DrawList list = OnePremultipliedImage(pixels, 1, 1, {0, 0, 1, 1});
  std::get<DrawImage>(list.front()).alpha = 128;
  // As an opaque pixel of Rgb(200, 100, 0) at alpha 128 is.
  CHECK(Draw(list, 1, 1, Rgb(0, 100, 200)).At(0, 0) == Rgb(100, 100, 100));
  std::get<DrawImage>(list.front()).alpha = 0;
  CHECK(Draw(list, 1, 1, Rgb(0, 100, 200)).At(0, 0) == Rgb(0, 100, 200));
}

void TestAnImageThatIsNotPremultipliedIgnoresItsAlphaByte() {
  const std::vector<std::uint32_t> pixels = {Premultiplied(0, 1, 2, 3)};
  const Image image =
      Draw(OneImage(pixels, 1, 1, 1, {0, 0, 1, 1}), 1, 1, Rgb(200, 200, 200));
  CHECK(image.At(0, 0) == Premultiplied(0, 1, 2, 3));
}

void TestARowsPaddingIsNotCopied() {
  const std::vector<std::uint32_t> pixels = Gradient(2, 2, 5);
  const Image image =
      Draw(OneImage(pixels, 2, 2, 5, {0, 0, 2, 2}), 4, 2, kCanary);
  CHECK(image.At(1, 1) == Rgb(1, 1, 7));
  CHECK(image.At(2, 0) == kCanary);
  CHECK(image.At(2, 1) == kCanary);
}

void TestASmallImageIsScaledUpToItsBoxByNearestNeighbour() {
  const std::vector<std::uint32_t> pixels = Gradient(2, 2, 2);
  const Image image = Draw(OneImage(pixels, 2, 2, 2, {0, 0, 6, 4}), 6, 4);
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
  const Image image = Draw(OneImage(pixels, 8, 6, 8, {0, 0, 4, 3}), 4, 3);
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
  const Image image = Draw(OneImage(pixels, 3, 1, 3, {0, 0, 5, 1}), 5, 1);
  // x * 3 / 5 for x = 0 to 4: 0, 0, 1, 1, 2.
  const std::array<std::uint32_t, 5> wanted = {0, 0, 1, 1, 2};
  for (int x = 0; x < 5; ++x) {
    CHECK(image.At(x, 0) == Rgb(wanted.at(static_cast<std::size_t>(x)), 0, 7));
  }
}

void TestAnImageCutByItsClipAndTheRegionKeepsItsPlaceInTheBox() {
  const std::vector<std::uint32_t> pixels = Gradient(4, 4, 4);
  const DrawList list =
      OneImage(pixels, 4, 4, 4, {2, 2, 8, 8}, PixelRect{3, 3, 4, 4});
  const Image whole = Draw(list, 12, 12, kCanary);
  CHECK(whole.At(3, 3) == Rgb(0, 0, 7));
  CHECK(whole.At(6, 6) == Rgb(2, 2, 7));
  CHECK(whole.At(2, 2) == kCanary);
  CHECK(whole.At(7, 7) == kCanary);
  // Drawn in two parts, by two regions, it is the same image.
  Image parts(12, 12, kCanary);
  CpuRenderer renderer;
  PixelTarget target = parts.Target();
  renderer.Render(list, Region(PixelRect{0, 0, 5, 12}), target);
  renderer.Render(list, Region(PixelRect{5, 0, 7, 12}), target);
  CHECK(parts.pixels == whole.pixels);
}

void TestAnImagePartlyOffTheTargetIsCut() {
  const std::vector<std::uint32_t> pixels = Gradient(4, 4, 4);
  const Image image =
      Draw(OneImage(pixels, 4, 4, 4, {-2, -1, 4, 4}), 3, 3, kCanary);
  CHECK(image.At(0, 0) == Rgb(2, 1, 7));
  CHECK(image.At(1, 2) == Rgb(3, 3, 7));
  CHECK(image.At(2, 0) == kCanary);
  CHECK(image.At(0, 2) == Rgb(2, 3, 7));
}

void TestAnImageThatIsNotWhatItSaysItIsDrawsNothing() {
  const std::vector<std::uint32_t> pixels = Gradient(3, 3, 3);
  const PixelRect box{0, 0, 3, 3};
  // Too few pixels for its height and stride, a stride shorter than its
  // width, no pixels, and a zero or negative size.
  const std::vector<std::uint32_t> few(pixels.begin(), pixels.begin() + 7);
  for (const DrawList &list :
       {OneImage(few, 3, 3, 3, box), OneImage(pixels, 3, 3, 2, box),
        OneImage({}, 3, 3, 3, box), OneImage(pixels, 0, 3, 3, box),
        OneImage(pixels, 3, 0, 3, box), OneImage(pixels, -3, 3, 3, box),
        OneImage(pixels, 3, 3, 3, {0, 0, 0, 3})}) {
    const Image image = Draw(list, 3, 3, kCanary);
    CHECK(std::ranges::all_of(image.pixels,
                              [](std::uint32_t p) { return p == kCanary; }));
  }
}

void TestAViewThatEndsExactlyAtItsLastRowIsDrawn() {
  // The last row needs only `width` pixels, not a whole stride.
  std::vector<std::uint32_t> pixels = Gradient(2, 2, 4);
  pixels.resize(4 + 2);
  const Image image = Draw(OneImage(pixels, 2, 2, 4, {0, 0, 2, 2}), 2, 2);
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
  TestAnImagePartlyOffTheTargetIsCut();
  TestAnImageThatIsNotWhatItSaysItIsDrawsNothing();
  TestAViewThatEndsExactlyAtItsLastRowIsDrawn();
  TestTheTextCaseMatchesItsReference();
  TestTheScaleTwoCaseMatchesItsReference();
  TestTheScaleOneAndAHalfCaseMatchesItsReference();
  TestTheSceneCasesMatchTheirReferences();
  TestTheDecorationsCaseMatchesItsReference();
  TestTheDecorationsTwoCaseMatchesItsReference();
  TestTheCompositeCaseMatchesItsReference();
  TestTheSmokeTestsBoxesAreTheLayoutsAtScaleOne();
  TestATypedCharacterFromDamageMatchesAFullRedraw();
  return check_status();
}
