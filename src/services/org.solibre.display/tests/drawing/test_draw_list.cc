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

constexpr Colour kInk{1, 2, 3, 255};

void TestARectangleCanTouchItsRoundedOutPixels() {
  const FillRect fill{{1.5, 2.25, 3, 4}, kInk, std::nullopt};
  CHECK(fill.Bounds() == (PixelRect{1, 2, 4, 5}));
  const FillRoundedRect rounded{{0, 0, 10, 10}, 3, kInk, std::nullopt};
  CHECK(rounded.Bounds() == (PixelRect{0, 0, 10, 10}));
}

void TestABorderIsDrawnInsideItsRectangle() {
  const StrokeRoundedRect stroke{{10, 10, 20, 20}, 4, 2, kInk, std::nullopt};
  CHECK(stroke.Bounds() == (PixelRect{10, 10, 20, 20}));
}

void TestAClipCutsTheBounds() {
  const FillRect inside{{0, 0, 100, 100}, kInk, PixelRect{10, 10, 20, 20}};
  CHECK(inside.Bounds() == (PixelRect{10, 10, 20, 20}));
  const FillRect outside{{0, 0, 5, 5}, kInk, PixelRect{10, 10, 20, 20}};
  CHECK(outside.Bounds().Empty());
}

void TestAPolygonCanTouchItsPointsBoundingBox() {
  const FillPolygon fill{
      {{10, 10}, {10, 26}, {14, 22}, {21, 28}}, kInk, std::nullopt};
  CHECK(fill.Bounds() == (PixelRect{10, 10, 11, 18}));
  CHECK((FillPolygon{{}, kInk, std::nullopt}).Bounds().Empty());
}

void TestAnOutlineGrowsByItsWidth() {
  const StrokePolygon stroke{
      {{10, 10}, {10, 26}, {21, 28}}, 1, kInk, std::nullopt};
  CHECK(stroke.Bounds() == (PixelRect{9, 9, 13, 20}));
  const StrokePolygon wide{
      {{10, 10}, {10, 26}, {21, 28}}, 2, kInk, std::nullopt};
  CHECK(wide.Bounds() == (PixelRect{8, 8, 15, 22}));
}

GlyphRun TwoGlyphs() {
  const auto mask = std::make_shared<GlyphMask>();
  mask->width = 8;
  mask->height = 10;
  mask->bearing_x = 1;
  mask->bearing_y = 10;
  GlyphRun run;
  run.glyphs.push_back({mask, 0, 0});
  run.glyphs.push_back({mask, 10, 0});
  return run;
}

void TestGlyphsCanTouchTheirMasksRectangles() {
  const DrawGlyphs glyphs{std::make_shared<const GlyphRun>(TwoGlyphs()),
                          {100, 50},
                          kInk,
                          std::nullopt};
  // The pen at 100 and 110, the bitmap 1 right of it and 10 above the
  // baseline: x from 101 to 119, y from 40 to 50.
  CHECK(glyphs.Bounds() == (PixelRect{101, 40, 18, 10}));
}

void TestGlyphsAreCutByTheirClip() {
  const DrawGlyphs glyphs{std::make_shared<const GlyphRun>(TwoGlyphs()),
                          {100, 50},
                          kInk,
                          PixelRect{0, 0, 110, 45}};
  CHECK(glyphs.Bounds() == (PixelRect{101, 40, 9, 5}));
}

void TestAnEmptyRunHasNoBounds() {
  const DrawGlyphs none{
      std::make_shared<const GlyphRun>(), {5, 5}, kInk, std::nullopt};
  CHECK(none.Bounds().Empty());
  const DrawGlyphs absent{nullptr, {5, 5}, kInk, std::nullopt};
  CHECK(absent.Bounds().Empty());
  GlyphRun maskless;
  maskless.glyphs.push_back({nullptr, 0, 0});
  const DrawGlyphs skipped{
      std::make_shared<const GlyphRun>(maskless), {5, 5}, kInk, std::nullopt};
  CHECK(skipped.Bounds().Empty());
}

void TestAnImageCanTouchItsDestinationCutByItsClip() {
  const std::vector<std::uint32_t> pixels(4, 0);
  const PixelView view{pixels, 2, 2, 2};
  const DrawImage image{view, {5, 6, 20, 10}, std::nullopt};
  CHECK(image.Bounds() == (PixelRect{5, 6, 20, 10}));
  const DrawImage clipped{view, {5, 6, 20, 10}, PixelRect{10, 0, 100, 8}};
  CHECK(clipped.Bounds() == (PixelRect{10, 6, 15, 2}));
  const DrawImage outside{view, {5, 6, 20, 10}, PixelRect{100, 100, 5, 5}};
  CHECK(outside.Bounds().Empty());
  const DrawImage nothing{view, {5, 6, 0, 10}, std::nullopt};
  CHECK(nothing.Bounds().Empty());
}

void TestBoundsOfAskTheCommand() {
  const Command fill = FillRect{{0, 0, 4, 4}, kInk, std::nullopt};
  const Command stroke = StrokePolygon{{{0, 0}, {4, 4}}, 1, kInk, std::nullopt};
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
  list.emplace_back(FillRect{{0, 0, 1, 1}, kInk, std::nullopt});
  std::vector<std::uint32_t> pixels(4);
  PixelTarget target{pixels, 2, 2, 2};
  renderer.Render(list, Region(PixelRect{0, 0, 2, 2}), target);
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
