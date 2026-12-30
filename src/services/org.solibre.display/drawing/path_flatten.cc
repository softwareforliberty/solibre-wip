#include "path_flatten.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <span>
#include <variant>
#include <vector>

#include "geometry.h"

namespace solibre::display {
namespace {

constexpr double kHalf = 0.5;
constexpr double kDegreesInHalfTurn = 180.0;
constexpr double kFullTurn = 2 * std::numbers::pi;

// A point of the cubic at `t`, from 0 to 1.
PointF OnCubic(const PointF &from, const CubicTo &cubic, double t) {
  const double u = 1 - t;
  const double a = u * u * u;
  const double b = 3 * u * u * t;
  const double c = 3 * u * t * t;
  const double d = t * t * t;
  return {.x = (a * from.x) + (b * cubic.first.x) + (c * cubic.second.x) +
               (d * cubic.to.x),
          .y = (a * from.y) + (b * cubic.first.y) + (c * cubic.second.y) +
               (d * cubic.to.y)};
}

// An arc as the center and angles it is sampled by, which SVG's implementation
// notes work out of the endpoints:
// https://www.w3.org/TR/SVG11/implnote.html#ArcConversionEndpointToCenter
struct Arc {
  PointF center;
  double radius_x = 0;
  double radius_y = 0;
  double cos_rotation = 1;
  double sin_rotation = 0;
  double start = 0;
  double sweep = 0;
};

// The angle a point makes at the center of the unit circle.
double AngleOf(double x, double y) { return std::atan2(y, x); }

// The squares of the radii and the endpoints' offsets, as the notes' step 2
// has them: the center's distance along its axis from the chord's middle.
double CenterOffset(double rx, double ry, double x, double y) {
  const double numerator =
      (rx * rx * ry * ry) - (rx * rx * y * y) - (ry * ry * x * x);
  const double denominator = (rx * rx * y * y) + (ry * ry * x * x);
  return std::sqrt(std::max(0.0, numerator / denominator));
}

// 1. The arc's center and angles, for radii that are not 0 and endpoints
// that differ (the caller has taken those two cases).
Arc ArcOf(const PointF &from, const ArcTo &step) {
  const double turn = step.rotation * std::numbers::pi / kDegreesInHalfTurn;
  Arc arc;
  arc.cos_rotation = std::cos(turn);
  arc.sin_rotation = std::sin(turn);
  const double half_dx = (from.x - step.to.x) * kHalf;
  const double half_dy = (from.y - step.to.y) * kHalf;
  const double x1 = (arc.cos_rotation * half_dx) + (arc.sin_rotation * half_dy);
  const double y1 =
      (-arc.sin_rotation * half_dx) + (arc.cos_rotation * half_dy);
  double rx = std::abs(step.radius_x);
  double ry = std::abs(step.radius_y);
  // 2. Radii too small to reach the end are scaled up until they do.
  const double scale = (x1 * x1 / (rx * rx)) + (y1 * y1 / (ry * ry));
  if (scale > 1) {
    rx *= std::sqrt(scale);
    ry *= std::sqrt(scale);
  }
  const double sign = step.large == step.sweep ? -1.0 : 1.0;
  const double coefficient = sign * CenterOffset(rx, ry, x1, y1);
  const double cx = coefficient * rx * y1 / ry;
  const double cy = -coefficient * ry * x1 / rx;
  arc.radius_x = rx;
  arc.radius_y = ry;
  arc.center = {.x = (arc.cos_rotation * cx) - (arc.sin_rotation * cy) +
                     ((from.x + step.to.x) * kHalf),
                .y = (arc.sin_rotation * cx) + (arc.cos_rotation * cy) +
                     ((from.y + step.to.y) * kHalf)};
  arc.start = AngleOf((x1 - cx) / rx, (y1 - cy) / ry);
  const double end = AngleOf((-x1 - cx) / rx, (-y1 - cy) / ry);
  arc.sweep = end - arc.start;
  // 3. The direction of the sweep decides which way round it goes.
  if (!step.sweep && arc.sweep > 0) {
    arc.sweep -= kFullTurn;
  } else if (step.sweep && arc.sweep < 0) {
    arc.sweep += kFullTurn;
  }
  return arc;
}

// A point of the arc at `t`, from 0 to 1.
PointF OnArc(const Arc &arc, double t) {
  const double angle = arc.start + (t * arc.sweep);
  const double x = arc.radius_x * std::cos(angle);
  const double y = arc.radius_y * std::sin(angle);
  return {.x = arc.center.x + (x * arc.cos_rotation) - (y * arc.sin_rotation),
          .y = arc.center.y + (x * arc.sin_rotation) + (y * arc.cos_rotation)};
}

// Adds `segments` samples of a curve, each a step of `t` after the last, the
// final one at the curve's own end point.
template <typename Sample>
void AddSamples(std::vector<PointF> &points, int segments, const PointF &end,
                const Sample &sample) {
  for (int step = 1; step < segments; ++step) {
    points.push_back(sample(static_cast<double>(step) / segments));
  }
  points.push_back(end);
}

// Adds an arc's steps from the last point.
void AddArc(std::vector<PointF> &points, const ArcTo &arc, int segments) {
  const PointF from = points.back();
  if (from.x == arc.to.x && from.y == arc.to.y) {
    // SVG leaves out an arc whose ends are one point.
    return;
  }
  if (arc.radius_x == 0 || arc.radius_y == 0) {
    points.push_back(arc.to);
    return;
  }
  const Arc about = ArcOf(from, arc);
  AddSamples(points, segments, arc.to,
             [&about](double t) { return OnArc(about, t); });
}

}  // namespace

std::vector<PointF> FlattenPath(std::span<const PathStep> path, int segments) {
  std::vector<PointF> points;
  for (const PathStep &step : path) {
    if (const auto *move = std::get_if<MoveTo>(&step)) {
      points.push_back(move->to);
    } else if (points.empty()) {
      // A path starts with a move: until then nothing is drawn.
      continue;
    } else if (const auto *line = std::get_if<LineTo>(&step)) {
      points.push_back(line->to);
    } else if (const auto *cubic = std::get_if<CubicTo>(&step)) {
      const PointF from = points.back();
      AddSamples(points, segments, cubic->to,
                 [&from, cubic](double t) { return OnCubic(from, *cubic, t); });
    } else if (const auto *arc = std::get_if<ArcTo>(&step)) {
      AddArc(points, *arc, segments);
    }
  }
  return points;
}

std::vector<PointF> Capsule(const PointF &from, const PointF &to, double width,
                            int segments) {
  const double radius = width * kHalf;
  const double along = AngleOf(to.x - from.x, to.y - from.y);
  std::vector<PointF> shape;
  shape.reserve(2 * (static_cast<std::size_t>(segments) + 1));
  // The cap at `to` turns from one side of the stroke to the other through its
  // end, then the cap at `from` back through its start.
  const auto add_cap = [&](const PointF &center, double first) {
    for (int step = 0; step <= segments; ++step) {
      const double angle =
          first + (std::numbers::pi * static_cast<double>(step) / segments);
      shape.push_back({.x = center.x + (radius * std::cos(angle)),
                       .y = center.y + (radius * std::sin(angle))});
    }
  };
  add_cap(to, along - (std::numbers::pi * kHalf));
  add_cap(from, along + (std::numbers::pi * kHalf));
  return shape;
}

}  // namespace solibre::display
