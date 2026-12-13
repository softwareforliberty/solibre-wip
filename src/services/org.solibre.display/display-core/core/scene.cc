#include "scene.h"

#include <cmath>
#include <optional>
#include <span>
#include <utility>
#include <vector>

#include "cursors.h"
#include "drawing/colour.h"
#include "drawing/draw_list.h"
#include "drawing/geometry.h"
#include "drawing/roles.h"
#include "drawing/theme.h"

namespace solibre::display {
namespace {

constexpr double kBorderWidth = 1;

}  // namespace

int ScreenGeometry::LogicalWidth() const {
  return static_cast<int>(std::floor(width / scale));
}

int ScreenGeometry::LogicalHeight() const {
  return static_cast<int>(std::floor(height / scale));
}

void DrawScene(DrawList &list, const ScreenGeometry &screen,
               const ResolvedTheme &theme) {
  Colour background = theme.At(ColourRole::kDesktopBackground);
  background.alpha = kOpaque;
  list.emplace_back(FillRect{{0, 0, static_cast<double>(screen.width),
                              static_cast<double>(screen.height)},
                             background,
                             std::nullopt});
}

void DrawCursor(DrawList &list, const PointF &pointer, double scale,
                const ResolvedTheme &theme, CursorShape shape) {
  const double hotspot_x = std::floor(pointer.x);
  const double hotspot_y = std::floor(pointer.y);
  std::vector<PointF> points;
  const std::span<const PointF> outline = CursorOutline(shape);
  points.reserve(outline.size());
  for (const PointF &point : outline) {
    points.push_back(
        {hotspot_x + point.x * scale, hotspot_y + point.y * scale});
  }
  list.emplace_back(
      FillPolygon{points, theme.At(ColourRole::kCursorFill), std::nullopt});
  list.emplace_back(StrokePolygon{std::move(points), kBorderWidth * scale,
                                  theme.At(ColourRole::kCursorBorder),
                                  std::nullopt});
}

PixelRect CursorBounds(const PointF &pointer, double scale, CursorShape shape) {
  const RectF at_hotspot = ToDevice(CursorBox(shape), scale);
  return RoundOut({std::floor(pointer.x) + at_hotspot.x,
                   std::floor(pointer.y) + at_hotspot.y, at_hotspot.width,
                   at_hotspot.height});
}

}  // namespace solibre::display
