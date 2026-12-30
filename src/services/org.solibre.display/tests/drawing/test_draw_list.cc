// Covers: display-core R26, R27
//
// The draw list's commands: the whole-pixel rectangle each can touch, inside
// its clip, which a renderer uses to skip a command.
#include "drawing/draw_list.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "drawing/colour.h"
#include "drawing/geometry.h"
#include "drawing/glyphs.h"

// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::BoundsOf;
using solibre::display::Colour;
using solibre::display::Command;
using solibre::display::DrawGlyphs;
using solibre::display::DrawImage;
using solibre::display::DrawList;
using solibre::display::FillPolygon;
using solibre::display::FillRect;
using solibre::display::FillRoundedRect;
using solibre::display::GlyphMask;
using solibre::display::GlyphRun;
using solibre::display::PixelRect;
using solibre::display::PixelTarget;
using solibre::display::PixelView;
using solibre::display::Region;
using solibre::display::Renderer;
using solibre::display::StrokePolygon;
using solibre::display::StrokeRoundedRect;

constexpr Colour kInk{.red = 1, .green = 2, .blue = 3, .alpha = 255};

void TestARectangleCanTouchItsRoundedOutPixels() {
  const FillRect fill{.rect = {.x = 1.5, .y = 2.25, .width = 3, .height = 4},
                      .colour = kInk,
                      .clip = std::nullopt};
  CHECK(fill.Bounds() == (PixelRect{1, 2, 4, 5}));
  const FillRoundedRect rounded{
      .rect = {.x = 0, .y = 0, .width = 10, .height = 10},
      .radius = 3,
      .colour = kInk,
      .clip = std::nullopt};
  CHECK(rounded.Bounds() == (PixelRect{0, 0, 10, 10}));
}

void TestABorderIsDrawnInsideItsRectangle() {
  const StrokeRoundedRect stroke{
      .rect = {.x = 10, .y = 10, .width = 20, .height = 20},
      .radius = 4,
      .width = 2,
      .colour = kInk,
      .clip = std::nullopt};
  CHECK(stroke.Bounds() == (PixelRect{10, 10, 20, 20}));
}

void TestAClipCutsTheBounds() {
  const FillRect inside{
      .rect = {.x = 0, .y = 0, .width = 100, .height = 100},
      .colour = kInk,
      .clip = PixelRect{.x = 10, .y = 10, .width = 20, .height = 20}};
  CHECK(inside.Bounds() == (PixelRect{10, 10, 20, 20}));
  const FillRect outside{
      .rect = {.x = 0, .y = 0, .width = 5, .height = 5},
      .colour = kInk,
      .clip = PixelRect{.x = 10, .y = 10, .width = 20, .height = 20}};
  CHECK(outside.Bounds().Empty());
}

void TestAPolygonCanTouchItsPointsBoundingBox() {
  const FillPolygon fill{.points = {{.x = 10, .y = 10},
                                    {.x = 10, .y = 26},
                                    {.x = 14, .y = 22},
                                    {.x = 21, .y = 28}},
                         .colour = kInk,
                         .clip = std::nullopt};
  CHECK(fill.Bounds() == (PixelRect{10, 10, 11, 18}));
  CHECK((FillPolygon{{}, kInk, std::nullopt}).Bounds().Empty());
}

void TestAnOutlineGrowsByItsWidth() {
  const StrokePolygon stroke{
      .points = {{.x = 10, .y = 10}, {.x = 10, .y = 26}, {.x = 21, .y = 28}},
      .width = 1,
      .colour = kInk,
      .clip = std::nullopt};
  CHECK(stroke.Bounds() == (PixelRect{9, 9, 13, 20}));
  const StrokePolygon wide{
      .points = {{.x = 10, .y = 10}, {.x = 10, .y = 26}, {.x = 21, .y = 28}},
      .width = 2,
      .colour = kInk,
      .clip = std::nullopt};
  CHECK(wide.Bounds() == (PixelRect{8, 8, 15, 22}));
}

GlyphRun TwoGlyphs() {
  const auto mask = std::make_shared<GlyphMask>();
  mask->width = 8;
  mask->height = 10;
  mask->bearing_x = 1;
  mask->bearing_y = 10;
  GlyphRun run;
  run.glyphs.push_back({.mask = mask, .x = 0, .y = 0});
  run.glyphs.push_back({.mask = mask, .x = 10, .y = 0});
  return run;
}

void TestGlyphsCanTouchTheirMasksRectangles() {
  const DrawGlyphs glyphs{.run = std::make_shared<const GlyphRun>(TwoGlyphs()),
                          .origin = {.x = 100, .y = 50},
                          .colour = kInk,
                          .clip = std::nullopt};
  // The pen at 100 and 110, the bitmap 1 right of it and 10 above the
  // baseline: x from 101 to 119, y from 40 to 50.
  CHECK(glyphs.Bounds() == (PixelRect{101, 40, 18, 10}));
}

void TestGlyphsAreCutByTheirClip() {
  const DrawGlyphs glyphs{
      .run = std::make_shared<const GlyphRun>(TwoGlyphs()),
      .origin = {.x = 100, .y = 50},
      .colour = kInk,
      .clip = PixelRect{.x = 0, .y = 0, .width = 110, .height = 45}};
  CHECK(glyphs.Bounds() == (PixelRect{101, 40, 9, 5}));
}

void TestAnEmptyRunHasNoBounds() {
  const DrawGlyphs none{.run = std::make_shared<const GlyphRun>(),
                        .origin = {.x = 5, .y = 5},
                        .colour = kInk,
                        .clip = std::nullopt};
  CHECK(none.Bounds().Empty());
  const DrawGlyphs absent{.run = nullptr,
                          .origin = {.x = 5, .y = 5},
                          .colour = kInk,
                          .clip = std::nullopt};
  CHECK(absent.Bounds().Empty());
  GlyphRun maskless;
  maskless.glyphs.push_back({.mask = nullptr, .x = 0, .y = 0});
  const DrawGlyphs skipped{.run = std::make_shared<const GlyphRun>(maskless),
                           .origin = {.x = 5, .y = 5},
                           .colour = kInk,
                           .clip = std::nullopt};
  CHECK(skipped.Bounds().Empty());
}

void TestAnImageCanTouchItsDestinationCutByItsClip() {
  const std::vector<std::uint32_t> pixels(4, 0);
  const PixelView view{.pixels = pixels, .width = 2, .height = 2, .stride = 2};
  const DrawImage image{.source = view,
                        .dest = {.x = 5, .y = 6, .width = 20, .height = 10},
                        .clip = std::nullopt};
  CHECK(image.Bounds() == (PixelRect{5, 6, 20, 10}));
  const DrawImage clipped{
      .source = view,
      .dest = {.x = 5, .y = 6, .width = 20, .height = 10},
      .clip = PixelRect{.x = 10, .y = 0, .width = 100, .height = 8}};
  CHECK(clipped.Bounds() == (PixelRect{10, 6, 15, 2}));
  const DrawImage outside{
      .source = view,
      .dest = {.x = 5, .y = 6, .width = 20, .height = 10},
      .clip = PixelRect{.x = 100, .y = 100, .width = 5, .height = 5}};
  CHECK(outside.Bounds().Empty());
  const DrawImage nothing{.source = view,
                          .dest = {.x = 5, .y = 6, .width = 0, .height = 10},
                          .clip = std::nullopt};
  CHECK(nothing.Bounds().Empty());
}

void TestBoundsOfAskTheCommand() {
  const Command fill =
      FillRect{.rect = {.x = 0, .y = 0, .width = 4, .height = 4},
               .colour = kInk,
               .clip = std::nullopt};
  const Command stroke =
      StrokePolygon{.points = {{.x = 0, .y = 0}, {.x = 4, .y = 4}},
                    .width = 1,
                    .colour = kInk,
                    .clip = std::nullopt};
  CHECK(BoundsOf(fill) == (PixelRect{0, 0, 4, 4}));
  CHECK(BoundsOf(stroke) == (PixelRect{-1, -1, 6, 6}));
}

// A renderer that only notes what it was given.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
class NotingRenderer : public Renderer {
 public:
  void Render(const DrawList &list, const Region &clip,
              PixelTarget &target) override {
    commands = list.size();
    rects = clip.Rects().size();
    width = target.width;
  }

  std::size_t commands = 0;
  std::size_t rects = 0;
  int width = 0;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

void TestARendererIsDrivenThroughThePort() {
  NotingRenderer noting;
  Renderer &renderer = noting;
  DrawList list;
  list.emplace_back(FillRect{.rect = {.x = 0, .y = 0, .width = 1, .height = 1},
                             .colour = kInk,
                             .clip = std::nullopt});
  std::vector<std::uint32_t> pixels(4);
  PixelTarget target{.pixels = pixels, .width = 2, .height = 2, .stride = 2};
  renderer.Render(
      list, Region(PixelRect{.x = 0, .y = 0, .width = 2, .height = 2}), target);
  CHECK(noting.commands == 1);
  CHECK(noting.rects == 1);
  CHECK(noting.width == 2);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestARectangleCanTouchItsRoundedOutPixels();
  TestABorderIsDrawnInsideItsRectangle();
  TestAClipCutsTheBounds();
  TestAPolygonCanTouchItsPointsBoundingBox();
  TestAnOutlineGrowsByItsWidth();
  TestGlyphsCanTouchTheirMasksRectangles();
  TestGlyphsAreCutByTheirClip();
  TestAnEmptyRunHasNoBounds();
  TestAnImageCanTouchItsDestinationCutByItsClip();
  TestBoundsOfAskTheCommand();
  TestARendererIsDrivenThroughThePort();
  return check_status();
}
