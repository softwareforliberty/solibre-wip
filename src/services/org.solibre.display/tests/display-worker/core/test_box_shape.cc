// Covers: toolkit-polish R53
//
// A box's outline with chosen rounded corners, and its border on chosen
// edges: a square corner stays a point, a border follows a rounded corner's
// arc only when both its edges are on, and an edge that is off has no border.
#include "core/box_shape.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

#include "../../../../../../tests/support/check.h"
#include "../../../../../../tests/support/cxx/expect.h"
#include "core/scene_tree.h"
#include "drawing/geometry.h"

// The numbers are the cases' boxes.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::BorderPolygons;
using solibre::display::BoxCorners;
using solibre::display::BoxEdges;
using solibre::display::BoxOutline;
using solibre::display::PointF;
using solibre::display::RectF;
using solibre::testing::Expect;

constexpr RectF kBox{.x = 10, .y = 20, .width = 100, .height = 60};
constexpr double kRadius = 12;
constexpr double kWidth = 2;
constexpr double kTolerance = 1e-6;

// The corners rounded, from the top-left clockwise.
BoxCorners Rounded(bool top_left, bool top_right, bool bottom_right,
                   bool bottom_left) {
  return {.top_left = top_left,
          .top_right = top_right,
          .bottom_right = bottom_right,
          .bottom_left = bottom_left};
}

// The edges bordered, from the top clockwise.
BoxEdges Bordered(bool top, bool right, bool bottom, bool left) {
  return {.top = top, .right = right, .bottom = bottom, .left = left};
}

// The first polygon, or none, so a missing one fails its check, not the run.
std::vector<PointF> First(const std::vector<std::vector<PointF>> &polygons) {
  return polygons.empty() ? std::vector<PointF>{} : polygons.front();
}

bool Has(const std::vector<PointF> &points, double x, double y) {
  return std::ranges::any_of(points, [&](const PointF &point) {
    return std::abs(point.x - x) < kTolerance &&
           std::abs(point.y - y) < kTolerance;
  });
}

// Whether any point lies strictly inside the square of side `kRadius` that
// holds the corner at (x, y), so is on a curve cut from it.
bool CutsCorner(const std::vector<PointF> &points, double x, double y) {
  return std::ranges::any_of(points, [&](const PointF &point) {
    return std::abs(point.x - x) < kRadius - kTolerance &&
           std::abs(point.y - y) < kRadius - kTolerance &&
           std::abs(point.x - x) > kTolerance &&
           std::abs(point.y - y) > kTolerance;
  });
}

bool AnyCuts(const std::vector<std::vector<PointF>> &polygons, double x,
             double y) {
  return std::ranges::any_of(polygons, [&](const std::vector<PointF> &points) {
    return CutsCorner(points, x, y);
  });
}

void TestASquareCornerIsAPointAndARoundedOneAnArc() {
  const std::vector<PointF> outline =
      BoxOutline(kBox, kRadius, Rounded(false, true, false, false));

  Expect(Has(outline, 10, 20));
  Expect(Has(outline, 10, 80));
  Expect(Has(outline, 110, 80));
  Expect(!Has(outline, 110, 20));
  Expect(Has(outline, 98, 20));
  Expect(Has(outline, 110, 32));
  Expect(CutsCorner(outline, 110, 20));
  Expect(!CutsCorner(outline, 10, 20));
}

void TestAllCornersRoundedMakesEveryCornerAnArc() {
  const std::vector<PointF> outline = BoxOutline(kBox, kRadius, BoxCorners{});

  Expect(CutsCorner(outline, 10, 20));
  Expect(CutsCorner(outline, 110, 20));
  Expect(CutsCorner(outline, 110, 80));
  Expect(CutsCorner(outline, 10, 80));
}

void TestARadiusPastHalfTheShorterSideIsCutToIt() {
  const std::vector<PointF> outline =
      BoxOutline(kBox, 100, Rounded(true, false, false, false));

  Expect(Has(outline, 40, 20));
  Expect(Has(outline, 10, 50));
}

void TestEveryEdgeOnAtRoundedCornersBordersAlongTheArcs() {
  const auto polygons =
      BorderPolygons(kBox, kRadius, BoxCorners{}, BoxEdges{}, kWidth);

  Expect(AnyCuts(polygons, 10, 20));
  Expect(AnyCuts(polygons, 110, 20));
  Expect(AnyCuts(polygons, 110, 80));
  Expect(AnyCuts(polygons, 10, 80));
}

void TestOneEdgeOnEndsItsLineWhereTheArcBegins() {
  const auto polygons = BorderPolygons(
      kBox, kRadius, BoxCorners{}, Bordered(true, false, false, false), kWidth);

  Expect(polygons.size() == 1);
  Expect(Has(First(polygons), 22, 20));
  Expect(Has(First(polygons), 98, 22));
  Expect(!AnyCuts(polygons, 10, 20));
  Expect(!AnyCuts(polygons, 110, 20));
}

void TestAnEdgeThatIsOffHasNoBorder() {
  const auto polygons =
      BorderPolygons(kBox, kRadius, Rounded(false, false, false, false),
                     Bordered(true, true, false, true), kWidth);

  // The bottom edge is off, so nothing is drawn along y = 78 to 80 between
  // the two sides.
  Expect(std::ranges::none_of(polygons, [](const std::vector<PointF> &points) {
    return std::ranges::any_of(points, [](const PointF &point) {
      return point.x > 12 && point.x < 108 && point.y > 78;
    });
  }));
  Expect(polygons.size() == 3);
}

void TestASquareCornerWithBothEdgesOnIsFilledByThem() {
  const auto polygons = BorderPolygons(
      kBox, kRadius, Rounded(false, false, false, false), BoxEdges{}, kWidth);

  Expect(polygons.size() == 4);
  Expect(Has(First(polygons), 10, 20));
  Expect(Has(First(polygons), 110, 22));
}

void TestNoWidthMeansNoBorder() {
  Expect(BorderPolygons(kBox, kRadius, BoxCorners{}, BoxEdges{}, 0).empty());
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestASquareCornerIsAPointAndARoundedOneAnArc();
  TestAllCornersRoundedMakesEveryCornerAnArc();
  TestARadiusPastHalfTheShorterSideIsCutToIt();
  TestEveryEdgeOnAtRoundedCornersBordersAlongTheArcs();
  TestOneEdgeOnEndsItsLineWhereTheArcBegins();
  TestAnEdgeThatIsOffHasNoBorder();
  TestASquareCornerWithBothEdgesOnIsFilledByThem();
  TestNoWidthMeansNoBorder();
  return check_status();
}
