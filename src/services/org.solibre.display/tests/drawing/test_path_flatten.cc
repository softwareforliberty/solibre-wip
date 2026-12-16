// Covers: toolkit-parts R74
//
// A path of lines, cubic curves and an arc flattened to points, and a capsule
// polygon: where the points fall and how far they stray from the true curve.
#include "drawing/path_flatten.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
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
  return Distance(point, {from.x + along * dx, from.y + along * dy});
}

void TestALineIsItsEndpoints() {
  const std::vector<PathStep> path{MoveTo{{1, 2}}, LineTo{{4, 6}}, Close{}};
  const std::vector<PointF> points = FlattenPath(path, 8);
  CHECK(points.size() == 2);
  CHECK(Near(points.at(0), 1, 2));
  CHECK(Near(points.at(1), 4, 6));
}

void TestACubicIsSampledInEqualSteps() {
  const std::vector<PathStep> path{MoveTo{{0, 0}},
                                   CubicTo{{0, 3}, {6, 3}, {6, 0}}};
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
  const PointF c0{5, 8.2};
  const PointF c1{5, 6.9};
  const PointF c2{8, 6.9};
  const PointF c3{8, 8.6};
  const std::vector<PathStep> path{MoveTo{c0}, CubicTo{c1, c2, c3}};
  const std::vector<PointF> points = FlattenPath(path, 32);
  CHECK(points.size() == 33);
  double worst = 0;
  for (int at = 0; at <= 1000; ++at) {
    const double t = at / 1000.0;
    const double u = 1 - t;
    const PointF on{u * u * u * c0.x + 3 * u * u * t * c1.x +
                        3 * u * t * t * c2.x + t * t * t * c3.x,
                    u * u * u * c0.y + 3 * u * u * t * c1.y +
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
  const std::vector<PathStep> path{MoveTo{{-2, 2}},
                                   ArcTo{2, 2, 0, false, true, {2, 2}}};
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
  const std::vector<PathStep> path{MoveTo{{-2, 2}},
                                   ArcTo{2, 2, 0, false, false, {2, 2}}};
  const std::vector<PointF> points = FlattenPath(path, 16);
  CHECK(Near(points.at(8), 0, 4, 1e-9));
}

void TestTheLargeArcFlagTakesTheLongWay() {
  // A quarter and three quarters of a circle of radius 2 between (2, 0) and
  // (0, 2): the small arc stays within the first quadrant of its centre.
  const std::vector<PathStep> small{MoveTo{{2, 0}},
                                    ArcTo{2, 2, 0, false, true, {0, 2}}};
  const std::vector<PathStep> large{MoveTo{{2, 0}},
                                    ArcTo{2, 2, 0, true, true, {0, 2}}};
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
  const std::vector<PathStep> path{MoveTo{{-2, 0}},
                                   ArcTo{1, 1, 0, false, true, {2, 0}}};
  const std::vector<PointF> points = FlattenPath(path, 8);
  CHECK(Near(points.back(), 2, 0, 1e-9));
  CHECK(Near(points.at(4), 0, -2, 1e-9));
}

void TestAnEllipticArcFollowsItsRadii() {
  const std::vector<PathStep> path{MoveTo{{-4, 0}},
                                   ArcTo{4, 2, 0, false, true, {4, 0}}};
  const std::vector<PointF> points = FlattenPath(path, 8);
  CHECK(Near(points.at(4), 0, -2, 1e-9));
}

void TestAnEmptyPathGivesNoPoints() { CHECK(FlattenPath({}, 8).empty()); }

void TestACapsuleIsTwoRoundCapsAndTheSidesBetween() {
  const std::vector<PointF> shape = Capsule({0, 0}, {10, 0}, 2, 8);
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
  const std::vector<PointF> shape = Capsule({3, 3}, {3, 3}, 4, 8);
  for (const PointF &point : shape) {
    CHECK(std::abs(Distance(point, {3, 3}) - 2) < 1e-9);
  }
}

void TestACapsuleFollowsADiagonal() {
  const std::vector<PointF> shape = Capsule({0, 0}, {3, 4}, 2, 6);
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
  TestAnEmptyPathGivesNoPoints();
  TestACapsuleIsTwoRoundCapsAndTheSidesBetween();
  TestACapsuleOfNoLengthIsACircle();
  TestACapsuleFollowsADiagonal();
  return check_status();
}
