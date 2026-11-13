// Covers: display-core R26, R27, R28, R41, R25, Q3
//
// The CPU renderer: fills with anti-aliased edges, integer source-over
// blending, the region and clip it draws inside, the commands it skips, and
// the reference images of the fill, blend and damage cases.
#include "render/cpu_renderer.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "../../../support/check.h"
#include "core/colour.h"
#include "core/draw_list.h"
#include "core/geometry.h"
#include "reference.h"

// The numbers below are pixel coordinates and channel values of the cases.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::Colour;
using solibre::display::CpuRenderer;
using solibre::display::DrawList;
using solibre::display::FillRect;
using solibre::display::PixelRect;
using solibre::display::PixelTarget;
using solibre::display::Region;
using solibre::display::testing::Image;
using solibre::display::testing::MatchesReference;
using solibre::display::testing::OfflineMatch;
using solibre::display::testing::Rgb;

constexpr std::uint32_t kCanary = 0x00AA55AAU;
constexpr Colour kWhite{255, 255, 255, 255};
constexpr Colour kRed{255, 0, 0, 255};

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
  return check_status();
}
