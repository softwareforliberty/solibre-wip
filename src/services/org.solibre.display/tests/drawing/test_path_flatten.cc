// Covers: toolkit-parts R74
//
// A path of lines, cubic curves and an arc flattened to points, and a capsule
// polygon: where the points fall and how far they stray from the true curve.
#include "drawing/path_flatten.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "drawing/geometry.h"

// The numbers are the cases' own, in units.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::ArcTo;
using solibre::display::Capsule;
using solibre::display::Close;
using solibre::display::CubicTo;
using solibre::display::FlattenPath;
using solibre::display::LineTo;
using solibre::display::MoveTo;
using solibre::display::PathStep;
using solibre::display::PointF;

bool Near(const PointF &point, double x, double y, double within = 1e-9) {
  return std::abs(point.x - x) <= within && std::abs(point.y - y) <= within;
}

double Distance(const PointF &one, const PointF &two) {
  return std::hypot(one.x - two.x, one.y - two.y);
}

// How far the point is from the segment between `from` and `to`.
double FromSegment(const PointF &point, const PointF &from, const PointF &to) {
  const double dx = to.x - from.x;
  const double dy = to.y - from.y;
  const double length = dx * dx + dy * dy;
  const double along =
      length == 0
          ? 0
          : std::clamp(
                ((point.x - from.x) * dx + (point.y - from.y) * dy) / length,
                0.0, 1.0);
  return Distance(point, {.x = from.x + along * dx, .y = from.y + along * dy});
}

// The point of the ellipse about `center`, with the radii, turned by
// `rotation` degrees, at the parameter angle `theta` degrees.
PointF OnEllipse(const PointF &center, double rx, double ry, double rotation,
                 double theta) {
  const double turn = rotation * std::numbers::pi / 180;
  const double angle = theta * std::numbers::pi / 180;
  const double x = rx * std::cos(angle);
  const double y = ry * std::sin(angle);
  return {.x = center.x + x * std::cos(turn) - y * std::sin(turn),
          .y = center.y + x * std::sin(turn) + y * std::cos(turn)};
}

// Whether the flattened arc has `segments` steps, each on the ellipse, from
// the parameter angle `from` through `sweep` degrees.
bool FollowsEllipse(const std::vector<PointF> &points, const PointF &center,
                    double rx, double ry, double rotation, double from,
                    double sweep, double within = 1e-9) {
  const int segments = static_cast<int>(points.size()) - 1;
  for (int step = 0; step <= segments; ++step) {
    const PointF want =
        OnEllipse(center, rx, ry, rotation, from + (sweep * step / segments));
    if (!Near(points.at(static_cast<std::size_t>(step)), want.x, want.y,
              within)) {
      return false;
    }
  }
  return true;
}

// An arc of radius 2 to `end`, not turned, the small way with the sweep flag
// set.
ArcTo RadiusTwoArcTo(const PointF &end) {
  return {.radius_x = 2,
          .radius_y = 2,
          .rotation = 0,
          .large = false,
          .sweep = true,
          .to = end};
}

void TestALineIsItsEndpoints() {
  const std::vector<PathStep> path{MoveTo{{.x = 1, .y = 2}},
                                   LineTo{{.x = 4, .y = 6}}, Close{}};
  const std::vector<PointF> points = FlattenPath(path, 8);
  CHECK(points.size() == 2);
  CHECK(Near(points.at(0), 1, 2));
  CHECK(Near(points.at(1), 4, 6));
}

void TestACubicIsSampledInEqualSteps() {
  const std::vector<PathStep> path{MoveTo{{.x = 0, .y = 0}},
                                   CubicTo{.first = {.x = 0, .y = 3},
                                           .second = {.x = 6, .y = 3},
                                           .to = {.x = 6, .y = 0}}};
  const std::vector<PointF> points = FlattenPath(path, 4);
  // The start and four samples, the last at the curve's end.
  CHECK(points.size() == 5);
  CHECK(Near(points.front(), 0, 0));
  CHECK(Near(points.back(), 6, 0));
  // At t = 1/2 the curve is at (3, 2.25).
  CHECK(Near(points.at(2), 3, 2.25));
}

// The polyline of 32 segments is within a quarter of a device pixel of the
// curve at a scale of 4.
void TestThirtyTwoSegmentsStayWithinAQuarterPixelAtScaleFour() {
  const PointF c0{.x = 5, .y = 8.2};
  const PointF c1{.x = 5, .y = 6.9};
  const PointF c2{.x = 8, .y = 6.9};
  const PointF c3{.x = 8, .y = 8.6};
  const std::vector<PathStep> path{
      MoveTo{c0}, CubicTo{.first = c1, .second = c2, .to = c3}};
  const std::vector<PointF> points = FlattenPath(path, 32);
  CHECK(points.size() == 33);
  double worst = 0;
  for (int at = 0; at <= 1000; ++at) {
    const double t = at / 1000.0;
    const double u = 1 - t;
    const PointF on{.x = u * u * u * c0.x + 3 * u * u * t * c1.x +
                         3 * u * t * t * c2.x + t * t * t * c3.x,
                    .y = u * u * u * c0.y + 3 * u * u * t * c1.y +
                         3 * u * t * t * c2.y + t * t * t * c3.y};
    double nearest = 1e9;
    for (std::size_t i = 1; i < points.size(); ++i) {
      nearest =
          std::min(nearest, FromSegment(on, points.at(i - 1), points.at(i)));
    }
    worst = std::max(worst, nearest);
  }
  CHECK(worst * 4 < 0.25);
}

void TestACircularArcIsSampledOnItsCircle() {
  // The half circle of radius 2 about (0, 2), over the top.
  const std::vector<PathStep> path{MoveTo{{.x = -2, .y = 2}},
                                   RadiusTwoArcTo({.x = 2, .y = 2})};
  const std::vector<PointF> points = FlattenPath(path, 16);
  CHECK(points.size() == 17);
  CHECK(Near(points.front(), -2, 2));
  CHECK(Near(points.back(), 2, 2, 1e-9));
  for (const PointF &point : points) {
    CHECK(std::abs(Distance(point, {0, 2}) - 2) < 1e-9);
    CHECK(point.y <= 2 + 1e-9);
  }
  CHECK(Near(points.at(8), 0, 0, 1e-9));
}

void TestTheOtherSweepGoesUnderTheChord() {
  ArcTo under = RadiusTwoArcTo({.x = 2, .y = 2});
  under.sweep = false;
  const std::vector<PathStep> path{MoveTo{{.x = -2, .y = 2}}, under};
  const std::vector<PointF> points = FlattenPath(path, 16);
  CHECK(Near(points.at(8), 0, 4, 1e-9));
}

void TestTheLargeArcFlagTakesTheLongWay() {
  // A quarter and three quarters of a circle of radius 2 between (2, 0) and
  // (0, 2): the small arc stays within the first quadrant of its centre.
  const std::vector<PathStep> small{MoveTo{{.x = 2, .y = 0}},
                                    ArcTo{.radius_x = 2,
                                          .radius_y = 2,
                                          .rotation = 0,
                                          .large = false,
                                          .sweep = true,
                                          .to = {.x = 0, .y = 2}}};
  const std::vector<PathStep> large{MoveTo{{.x = 2, .y = 0}},
                                    ArcTo{.radius_x = 2,
                                          .radius_y = 2,
                                          .rotation = 0,
                                          .large = true,
                                          .sweep = true,
                                          .to = {.x = 0, .y = 2}}};
  const std::vector<PointF> short_way = FlattenPath(small, 12);
  const std::vector<PointF> long_way = FlattenPath(large, 12);
  // The short way's circle is about (0, 0), the long way's about (2, 2).
  const PointF short_mid = short_way.at(6);
  const PointF long_mid = long_way.at(6);
  CHECK(Near(short_mid, std::sqrt(2.0), std::sqrt(2.0), 1e-9));
  CHECK(Near(long_mid, 2 + std::sqrt(2.0), 2 + std::sqrt(2.0), 1e-9));
}

void TestAnArcTooSmallForItsEndsIsScaledUp() {
  // A radius of 1 can't span 4 between its ends: it is taken as the half
  // circle of radius 2.
  const std::vector<PathStep> path{MoveTo{{.x = -2, .y = 0}},
                                   ArcTo{.radius_x = 1,
                                         .radius_y = 1,
                                         .rotation = 0,
                                         .large = false,
                                         .sweep = true,
                                         .to = {.x = 2, .y = 0}}};
  const std::vector<PointF> points = FlattenPath(path, 8);
  CHECK(Near(points.back(), 2, 0, 1e-9));
  CHECK(Near(points.at(4), 0, -2, 1e-9));
}

void TestAnEllipticArcFollowsItsRadii() {
  const std::vector<PathStep> path{MoveTo{{.x = -4, .y = 0}},
                                   ArcTo{.radius_x = 4,
                                         .radius_y = 2,
                                         .rotation = 0,
                                         .large = false,
                                         .sweep = true,
                                         .to = {.x = 4, .y = 0}}};
  const std::vector<PointF> points = FlattenPath(path, 8);
  CHECK(Near(points.at(4), 0, -2, 1e-9));
}

// A turned ellipse off the origin: radii 4 and 2, turned 30 degrees, about
// (5, 3), the arc from 20 to 110 degrees of its parameter.
void TestATurnedEllipticArcFollowsItsEllipse() {
  const PointF center{.x = 5, .y = 3};
  const PointF from = OnEllipse(center, 4, 2, 30, 20);
  const PointF to = OnEllipse(center, 4, 2, 30, 110);
  const std::vector<PathStep> positive{MoveTo{from}, ArcTo{.radius_x = 4,
                                                           .radius_y = 2,
                                                           .rotation = 30,
                                                           .large = false,
                                                           .sweep = true,
                                                           .to = to}};
  const std::vector<PathStep> negative{MoveTo{from}, ArcTo{.radius_x = 4,
                                                           .radius_y = 2,
                                                           .rotation = 30,
                                                           .large = true,
                                                           .sweep = false,
                                                           .to = to}};
  CHECK(FollowsEllipse(FlattenPath(positive, 6), center, 4, 2, 30, 20, 90));
  CHECK(FollowsEllipse(FlattenPath(negative, 6), center, 4, 2, 30, 20, -270));
}

void TestANegativeRadiusIsItsMagnitude() {
  const PointF center{.x = 5, .y = 3};
  const PointF from = OnEllipse(center, 4, 2, 30, 20);
  const PointF to = OnEllipse(center, 4, 2, 30, 110);
  const std::vector<PathStep> path{MoveTo{from}, ArcTo{.radius_x = -4,
                                                       .radius_y = -2,
                                                       .rotation = 30,
                                                       .large = false,
                                                       .sweep = true,
                                                       .to = to}};
  CHECK(FollowsEllipse(FlattenPath(path, 6), center, 4, 2, 30, 20, 90));
}

void TestATurnedArcTooSmallForItsEndsIsScaledToThemKeepingItsShape() {
  const PointF center{.x = -3, .y = 7};
  const PointF from = OnEllipse(center, 6, 3, 40, 15);
  const PointF to = OnEllipse(center, 6, 3, 40, 195);
  const std::vector<PathStep> path{MoveTo{from}, ArcTo{.radius_x = 3,
                                                       .radius_y = 1.5,
                                                       .rotation = 40,
                                                       .large = false,
                                                       .sweep = true,
                                                       .to = to}};
  // The radii are scaled to the ends exactly, up to the rounding of a square
  // root of nearly 0.
  CHECK(FollowsEllipse(FlattenPath(path, 10), center, 6, 3, 40, 15, 180, 1e-6));
}

void TestAnArcBetweenPointsOnAVerticalLineIsStillAnArc() {
  const std::vector<PathStep> path{MoveTo{{.x = 2, .y = -2}},
                                   RadiusTwoArcTo({.x = 2, .y = 2})};
  const std::vector<PointF> points = FlattenPath(path, 4);
  CHECK(points.size() == 5);
  CHECK(Near(points.at(2), 4, 0, 1e-9));
}

void TestAnArcBetweenPointsOnAHorizontalLineIsStillAnArc() {
  const std::vector<PathStep> path{MoveTo{{.x = -2, .y = 2}},
                                   RadiusTwoArcTo({.x = 2, .y = 2})};
  CHECK(FlattenPath(path, 4).size() == 5);
}

void TestAnArcToItsOwnStartAddsNothing() {
  const std::vector<PathStep> path{MoveTo{{.x = 2, .y = 2}},
                                   RadiusTwoArcTo({.x = 2, .y = 2})};
  CHECK(FlattenPath(path, 4).size() == 1);
}

void TestAnArcOfNoRadiusIsALine() {
  const std::vector<PathStep> path{MoveTo{{.x = 0, .y = 0}},
                                   ArcTo{.radius_x = 0,
                                         .radius_y = 2,
                                         .rotation = 0,
                                         .large = false,
                                         .sweep = true,
                                         .to = {.x = 3, .y = 1}},
                                   ArcTo{.radius_x = 2,
                                         .radius_y = 0,
                                         .rotation = 0,
                                         .large = false,
                                         .sweep = true,
                                         .to = {.x = 5, .y = 5}}};
  const std::vector<PointF> points = FlattenPath(path, 4);
  CHECK(points.size() == 3);
  CHECK(Near(points.at(1), 3, 1));
  CHECK(Near(points.at(2), 5, 5));
}

void TestAnEmptyPathGivesNoPoints() { CHECK(FlattenPath({}, 8).empty()); }

void TestACapsuleIsTwoRoundCapsAndTheSidesBetween() {
  const std::vector<PointF> shape =
      Capsule({.x = 0, .y = 0}, {.x = 10, .y = 0}, 2, 8);
  CHECK(shape.size() == 18);
  double left = 1e9;
  double right = -1e9;
  double top = 1e9;
  double bottom = -1e9;
  for (const PointF &point : shape) {
    left = std::min(left, point.x);
    right = std::max(right, point.x);
    top = std::min(top, point.y);
    bottom = std::max(bottom, point.y);
  }
  CHECK(std::abs(left + 1) < 1e-9);
  CHECK(std::abs(right - 11) < 1e-9);
  CHECK(std::abs(top + 1) < 1e-9);
  CHECK(std::abs(bottom - 1) < 1e-9);
  // Every point is half the width from the segment.
  for (const PointF &point : shape) {
    CHECK(std::abs(FromSegment(point, {0, 0}, {10, 0}) - 1) < 1e-9);
  }
}

void TestACapsuleOfNoLengthIsACircle() {
  const std::vector<PointF> shape =
      Capsule({.x = 3, .y = 3}, {.x = 3, .y = 3}, 4, 8);
  for (const PointF &point : shape) {
    CHECK(std::abs(Distance(point, {3, 3}) - 2) < 1e-9);
  }
}

void TestACapsuleFromAwayFromTheOriginFollowsItsSegment() {
  const std::vector<PointF> shape =
      Capsule({.x = 1, .y = 2}, {.x = 4, .y = 6}, 2, 6);
  for (const PointF &point : shape) {
    CHECK(std::abs(FromSegment(point, {1, 2}, {4, 6}) - 1) < 1e-9);
  }
  // The first point is a side of the stroke at the far end.
  CHECK(Near(shape.front(), 4 + 0.8, 6 - 0.6, 1e-9));
}

void TestACapsuleFollowsADiagonal() {
  const std::vector<PointF> shape =
      Capsule({.x = 0, .y = 0}, {.x = 3, .y = 4}, 2, 6);
  for (const PointF &point : shape) {
    CHECK(std::abs(FromSegment(point, {0, 0}, {3, 4}) - 1) < 1e-9);
  }
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestALineIsItsEndpoints();
  TestACubicIsSampledInEqualSteps();
  TestThirtyTwoSegmentsStayWithinAQuarterPixelAtScaleFour();
  TestACircularArcIsSampledOnItsCircle();
  TestTheOtherSweepGoesUnderTheChord();
  TestTheLargeArcFlagTakesTheLongWay();
  TestAnArcTooSmallForItsEndsIsScaledUp();
  TestAnEllipticArcFollowsItsRadii();
  TestATurnedEllipticArcFollowsItsEllipse();
  TestANegativeRadiusIsItsMagnitude();
  TestATurnedArcTooSmallForItsEndsIsScaledToThemKeepingItsShape();
  TestAnArcBetweenPointsOnAVerticalLineIsStillAnArc();
  TestAnArcBetweenPointsOnAHorizontalLineIsStillAnArc();
  TestAnArcToItsOwnStartAddsNothing();
  TestAnArcOfNoRadiusIsALine();
  TestAnEmptyPathGivesNoPoints();
  TestACapsuleIsTwoRoundCapsAndTheSidesBetween();
  TestACapsuleOfNoLengthIsACircle();
  TestACapsuleFromAwayFromTheOriginFollowsItsSegment();
  TestACapsuleFollowsADiagonal();
  return check_status();
}
