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

// A polygon of the figure placed at the hotspot, in device pixels.
std::vector<PointF> Placed(std::span<const PointF> polygon,
                           const PointF &hotspot, double scale) {
  std::vector<PointF> points;
  points.reserve(polygon.size());
  for (const PointF &point : polygon) {
    points.push_back(
        {hotspot.x + point.x * scale, hotspot.y + point.y * scale});
  }
  return points;
}

void DrawCursor(DrawList &list, const PointF &pointer, double scale,
                const ResolvedTheme &theme, CursorShape shape) {
  const PointF hotspot{std::floor(pointer.x), std::floor(pointer.y)};
  const Figure figure = CursorFigure(shape);
  std::vector<PointF> points = Placed(figure.outline, hotspot, scale);
  list.emplace_back(
      FillPolygon{points, theme.At(ColourRole::kCursorFill), std::nullopt});
  list.emplace_back(StrokePolygon{std::move(points), kBorderWidth * scale,
                                  theme.At(ColourRole::kCursorBorder),
                                  std::nullopt});
  for (const std::vector<PointF> &mark : figure.marks) {
    list.emplace_back(FillPolygon{Placed(mark, hotspot, scale),
                                  theme.At(ColourRole::kCursorBorder),
                                  std::nullopt});
  }
}

PixelRect CursorBounds(const PointF &pointer, double scale, CursorShape shape) {
  const RectF at_hotspot = ToDevice(CursorBox(shape), scale);
  return RoundOut({std::floor(pointer.x) + at_hotspot.x,
                   std::floor(pointer.y) + at_hotspot.y, at_hotspot.width,
                   at_hotspot.height});
}

}  // namespace solibre::display
