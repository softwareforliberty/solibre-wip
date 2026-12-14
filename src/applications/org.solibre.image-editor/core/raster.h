// The geometry of the drawing tools (image-editor R24 to R29): Bresenham's
// line, the stroke coverage of a path, an ellipse's distances, and Shift's
// constraints. Pure functions over numbers.
#ifndef SOLIBRE_IMAGE_EDITOR_CORE_RASTER_H_
#define SOLIBRE_IMAGE_EDITOR_CORE_RASTER_H_

#include <cstdlib>

#include "core/pixels.h"

namespace solibre::imageeditor {

/// A place in pixels with a fraction: a pixel's center is (x + 0.5, y + 0.5).
struct PointF {
  double x = 0;
  double y = 0;
};

/// The center of the pixel `p`.
[[nodiscard]] PointF CenterOf(PixelPoint p);

/// The distance from `p` to the segment from `a` to `b`, which may be a
/// point.
[[nodiscard]] double DistanceToSegment(PointF p, PointF a, PointF b);

/// Stroke coverage (spec Definitions): clamp(size / 2 + 0.5 - distance, 0, 1).
[[nodiscard]] double StrokeCoverage(int size, double distance);

/// Calls `visit(x, y)` for each pixel of the 8-connected Bresenham line from
/// `a` to `b`, both ends included, in order from `a`.
template <typename Visit>
void ForEachLinePixel(PixelPoint a, PixelPoint b, Visit &&visit) {
  const int dx = std::abs(b.x - a.x);
  const int dy = -std::abs(b.y - a.y);
  const int sx = a.x < b.x ? 1 : -1;
  const int sy = a.y < b.y ? 1 : -1;
  int error = dx + dy;
  int x = a.x;
  int y = a.y;
  while (true) {
    visit(x, y);
    if (x == b.x && y == b.y) {
      return;
    }
    const int doubled = 2 * error;
    if (doubled >= dy) {
      error += dy;
      x += sx;
    }
    if (doubled <= dx) {
      error += dx;
      y += sy;
    }
  }
}

/// Shift on a Line (R27): `to` moved to the nearest of the 8 directions from
/// `from`.
[[nodiscard]] PixelPoint ConstrainLine(PixelPoint from, PixelPoint to);

/// Shift on a Rectangle or Ellipse (R27): `to` moved so both parts of the
/// vector from `from` have the larger magnitude, a zero part taking the sign
/// +.
[[nodiscard]] PixelPoint ConstrainSquare(PixelPoint from, PixelPoint to);

/// An axis-aligned ellipse: the center and the two semi-axes, in pixels.
struct Ellipse {
  PointF center;
  double a = 0;
  double b = 0;
};

/// The ellipse of R28: through the midpoints of the four edges of the
/// rectangle between the centers of `s` and `t`.
[[nodiscard]] Ellipse EllipseOf(PixelPoint s, PixelPoint t);

/// The distance from `p` to the ellipse's outline, negative inside.
[[nodiscard]] double SignedDistanceToEllipse(const Ellipse &ellipse, PointF p);

/// The distance from `p` to the closed rectangle's outline of R28: the four
/// edges between the centers of `s`, `t`, (sx, ty) and (tx, sy).
[[nodiscard]] double DistanceToRectangleOutline(PointF p, PixelPoint s,
                                                PixelPoint t);

/// The pixel `under` with `color` laid down at coverage `k` (0 to 1): each
/// channel round(k * c + (1 - k) * p), the color's alpha being 255.
[[nodiscard]] Rgba LayDown(Rgb color, double k, Rgba under);

}  // namespace solibre::imageeditor

#endif  // SOLIBRE_IMAGE_EDITOR_CORE_RASTER_H_
