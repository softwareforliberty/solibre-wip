#include "core/raster.h"

#include <algorithm>
#include <cmath>

namespace solibre::imageeditor {

namespace {

constexpr int kMaxRootSteps = 150;

// Eberly's root of the closest point's equation, bisected (Distance from a
// Point to an Ellipse, Geometric Tools): z0, z1 are the point's coordinates
// over the semi-axes, in the first quadrant; r0 the squared axes' ratio.
double ClosestRoot(double r0, double z0, double z1, double g) {
  const double n0 = r0 * z0;
  double s0 = z1 - 1;
  double s1 = g < 0 ? 0 : std::hypot(n0, z1) - 1;
  double s = 0;
  for (int i = 0; i < kMaxRootSteps; ++i) {
    s = (s0 + s1) / 2;
    if (s == s0 || s == s1) {
      break;
    }
    const double ratio0 = n0 / (s + r0);
    const double ratio1 = z1 / (s + 1);
    const double value = ratio0 * ratio0 + ratio1 * ratio1 - 1;
    if (value > 0) {
      s0 = s;
    } else if (value < 0) {
      s1 = s;
    } else {
      break;
    }
  }
  return s;
}

// The distance from (y0, y1), both at least 0, to the ellipse with the
// semi-axes e0 >= e1 > 0.
double DistanceInQuadrant(double e0, double e1, double y0, double y1) {
  if (y1 > 0) {
    if (y0 > 0) {
      const double z0 = y0 / e0;
      const double z1 = y1 / e1;
      const double g = z0 * z0 + z1 * z1 - 1;
      if (g == 0) {
        return 0;
      }
      const double r0 = (e0 / e1) * (e0 / e1);
      const double sbar = ClosestRoot(r0, z0, z1, g);
      const double x0 = r0 * y0 / (sbar + r0);
      const double x1 = y1 / (sbar + 1);
      return std::hypot(x0 - y0, x1 - y1);
    }
    return std::abs(y1 - e1);
  }
  const double numerator = e0 * y0;
  const double denominator = e0 * e0 - e1 * e1;
  if (numerator < denominator) {
    const double xde0 = numerator / denominator;
    const double x0 = e0 * xde0;
    const double x1 = e1 * std::sqrt(1 - xde0 * xde0);
    return std::hypot(x0 - y0, x1);
  }
  return std::abs(y0 - e0);
}

int Sign(int v) { return v < 0 ? -1 : 1; }

}  // namespace

PointF CenterOf(PixelPoint p) { return {p.x + 0.5, p.y + 0.5}; }

double DistanceToSegment(PointF p, PointF a, PointF b) {
  const double dx = b.x - a.x;
  const double dy = b.y - a.y;
  const double length2 = dx * dx + dy * dy;
  double t = 0;
  if (length2 > 0) {
    t = std::clamp(((p.x - a.x) * dx + (p.y - a.y) * dy) / length2, 0.0, 1.0);
  }
  return std::hypot(p.x - (a.x + t * dx), p.y - (a.y + t * dy));
}

double StrokeCoverage(int size, double distance) {
  return std::clamp(size / 2.0 + 0.5 - distance, 0.0, 1.0);
}

PixelPoint ConstrainLine(PixelPoint from, PixelPoint to) {
  const int dx = to.x - from.x;
  const int dy = to.y - from.y;
  const int ax = std::abs(dx);
  const int ay = std::abs(dy);
  // The nearest of the 8 directions, by angle: the tangent of 22.5 degrees
  // is about 0.4142, so a part under that fraction of the other is zeroed.
  constexpr double kTan = 0.41421356237309503;
  if (ay <= kTan * ax) {
    return {to.x, from.y};
  }
  if (ax <= kTan * ay) {
    return {from.x, to.y};
  }
  const int m = std::max(ax, ay);
  return {from.x + Sign(dx) * m, from.y + Sign(dy) * m};
}

PixelPoint ConstrainSquare(PixelPoint from, PixelPoint to) {
  const int dx = to.x - from.x;
  const int dy = to.y - from.y;
  const int m = std::max(std::abs(dx), std::abs(dy));
  return {from.x + Sign(dx) * m, from.y + Sign(dy) * m};
}

Ellipse EllipseOf(PixelPoint s, PixelPoint t) {
  const PointF a = CenterOf(s);
  const PointF b = CenterOf(t);
  return Ellipse{{(a.x + b.x) / 2, (a.y + b.y) / 2},
                 std::abs(b.x - a.x) / 2,
                 std::abs(b.y - a.y) / 2};
}

double SignedDistanceToEllipse(const Ellipse &ellipse, PointF p) {
  const double x = std::abs(p.x - ellipse.center.x);
  const double y = std::abs(p.y - ellipse.center.y);
  const double a = ellipse.a;
  const double b = ellipse.b;
  if (a == 0 || b == 0) {
    // A degenerate ellipse is the segment of its longer axis.
    const double px = std::max(0.0, x - a);
    const double py = std::max(0.0, y - b);
    return std::hypot(px, py);
  }
  const bool inside = (x * x) / (a * a) + (y * y) / (b * b) < 1;
  const double distance =
      a >= b ? DistanceInQuadrant(a, b, x, y) : DistanceInQuadrant(b, a, y, x);
  return inside ? -distance : distance;
}

double DistanceToRectangleOutline(PointF p, PixelPoint s, PixelPoint t) {
  const PointF c0 = CenterOf(s);
  const PointF c2 = CenterOf(t);
  const PointF c1{c2.x, c0.y};
  const PointF c3{c0.x, c2.y};
  return std::min({DistanceToSegment(p, c0, c1), DistanceToSegment(p, c1, c2),
                   DistanceToSegment(p, c2, c3), DistanceToSegment(p, c3, c0)});
}

Rgba LayDown(Rgb color, double k, Rgba under) {
  const auto mix = [k](std::uint8_t c, std::uint8_t p) {
    return static_cast<std::uint8_t>(std::lround(k * c + (1 - k) * p));
  };
  return Rgba{mix(color.r, under.r), mix(color.g, under.g),
              mix(color.b, under.b), mix(255, under.a)};
}

}  // namespace solibre::imageeditor
