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

// A polygon of the figure placed at the hotspot, in device pixels.
std::vector<PointF> Placed(std::span<const PointF> polygon,
                           const PointF &hotspot, double scale) {
  std::vector<PointF> points;
  points.reserve(polygon.size());
  for (const PointF &point : polygon) {
    points.push_back(
        {.x = hotspot.x + point.x * scale, .y = hotspot.y + point.y * scale});
  }
  return points;
}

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
  list.emplace_back(
      FillRect{.rect = {.x = 0,
                        .y = 0,
                        .width = static_cast<double>(screen.width),
                        .height = static_cast<double>(screen.height)},
               .colour = background,
               .clip = std::nullopt});
}

void DrawCursor(DrawList &list, const PointF &pointer, double scale,
                const ResolvedTheme &theme, CursorShape shape) {
  const PointF hotspot{.x = std::floor(pointer.x), .y = std::floor(pointer.y)};
  const Figure figure = CursorFigure(shape);
  std::vector<PointF> points = Placed(figure.outline, hotspot, scale);
  list.emplace_back(FillPolygon{.points = points,
                                .colour = theme.At(ColourRole::kCursorFill),
                                .clip = std::nullopt});
  list.emplace_back(StrokePolygon{.points = std::move(points),
                                  .width = kBorderWidth * scale,
                                  .colour = theme.At(ColourRole::kCursorBorder),
                                  .clip = std::nullopt});
  for (const std::vector<PointF> &mark : figure.marks) {
    list.emplace_back(FillPolygon{.points = Placed(mark, hotspot, scale),
                                  .colour = theme.At(ColourRole::kCursorBorder),
                                  .clip = std::nullopt});
  }
}

PixelRect CursorBounds(const PointF &pointer, double scale, CursorShape shape) {
  const RectF at_hotspot = ToDevice(CursorBox(shape), scale);
  return RoundOut({.x = std::floor(pointer.x) + at_hotspot.x,
                   .y = std::floor(pointer.y) + at_hotspot.y,
                   .width = at_hotspot.width,
                   .height = at_hotspot.height});
}

}  // namespace solibre::display
