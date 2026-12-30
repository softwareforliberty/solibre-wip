#include "draw_list.h"

#include <algorithm>
#include <memory>
#include <optional>
#include <span>
#include <variant>

#include "geometry.h"
#include "glyphs.h"

namespace solibre::display {
namespace {

PixelRect Clipped(const PixelRect &bounds,
                  const std::optional<PixelRect> &clip) {
  return clip ? Intersect(bounds, *clip) : bounds;
}

// The points' bounding box, grown by `grow` on every side.
PixelRect PointsBounds(std::span<const PointF> points, double grow) {
  if (points.empty()) {
    return {};
  }
  RectF box{
      .x = points.front().x, .y = points.front().y, .width = 0, .height = 0};
  double right = box.x;
  double bottom = box.y;
  for (const PointF &point : points) {
    box.x = std::min(box.x, point.x);
    box.y = std::min(box.y, point.y);
    right = std::max(right, point.x);
    bottom = std::max(bottom, point.y);
  }
  box.width = right - box.x;
  box.height = bottom - box.y;
  return RoundOut({.x = box.x - grow,
                   .y = box.y - grow,
                   .width = box.width + 2 * grow,
                   .height = box.height + 2 * grow});
}

}  // namespace

PixelRect FillRect::Bounds() const { return Clipped(RoundOut(rect), clip); }

PixelRect FillRoundedRect::Bounds() const {
  return Clipped(RoundOut(rect), clip);
}

PixelRect StrokeRoundedRect::Bounds() const {
  return Clipped(RoundOut(rect), clip);
}

PixelRect FillPolygon::Bounds() const {
  return Clipped(PointsBounds(points, 0), clip);
}

PixelRect StrokePolygon::Bounds() const {
  return Clipped(PointsBounds(points, width), clip);
}

PixelRect DrawGlyphs::Bounds() const {
  PixelRect bounds;
  if (run != nullptr) {
    for (const PlacedGlyph &glyph : run->glyphs) {
      if (glyph.mask == nullptr) {
        continue;
      }
      const GlyphMask &mask = *glyph.mask;
      bounds = Bounding(bounds,
                        RoundOut({.x = origin.x + glyph.x + mask.bearing_x,
                                  .y = origin.y + glyph.y - mask.bearing_y,
                                  .width = static_cast<double>(mask.width),
                                  .height = static_cast<double>(mask.height)}));
    }
  }
  return Clipped(bounds, clip);
}

PixelRect DrawImage::Bounds() const { return Clipped(dest, clip); }

PixelRect BoundsOf(const Command &command) {
  return std::visit([](const auto &shape) { return shape.Bounds(); }, command);
}

}  // namespace solibre::display
