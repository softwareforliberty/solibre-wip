// Covers: toolkit-demo R50, Cursors
//
// The cursor's shapes: the arrow the core always drew, the I-beam 12 units
// high with serifs 5 wide, and the four two-headed arrows 16 units long with
// heads 6 wide, each centred on its hotspot, and each one's box, its outline
// grown by the 1-unit border.
#include "core/cursors.h"

#include <algorithm>
#include <cmath>
#include <span>
#include <vector>

#include "../../../../../../tests/support/check.h"
#include "drawing/geometry.h"

// The numbers are the spec's sizes.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::CursorBox;
using solibre::display::CursorFigure;
using solibre::display::CursorShape;
using solibre::display::PointF;
using solibre::display::RectF;

constexpr double kEpsilon = 1e-9;

struct Extent {
  double left = 1e9;
  double top = 1e9;
  double right = -1e9;
  double bottom = -1e9;
};

Extent ExtentOf(CursorShape shape) {
  Extent extent;
  for (const PointF &point : CursorFigure(shape).outline) {
    extent.left = std::min(extent.left, point.x);
    extent.top = std::min(extent.top, point.y);
    extent.right = std::max(extent.right, point.x);
    extent.bottom = std::max(extent.bottom, point.y);
  }
  return extent;
}

bool Has(CursorShape shape, double x, double y) {
  const std::span<const PointF> outline = CursorFigure(shape).outline;
  return std::ranges::any_of(outline, [&](const PointF &point) {
    return std::abs(point.x - x) < 1e-6 && std::abs(point.y - y) < 1e-6;
  });
}

void TestTheArrowIsTheOutlineTheCoreAlwaysDrew() {
  const std::span<const PointF> arrow =
      CursorFigure(CursorShape::kArrow).outline;
  CHECK(arrow.size() == 7);
  CHECK(arrow[0] == (PointF{0, 0}));
  CHECK(arrow[1] == (PointF{0, 16}));
  CHECK(arrow[6] == (PointF{11, 11}));
  CHECK(CursorBox(CursorShape::kArrow) == (RectF{-1, -1, 13, 20}));
}

void TestTheIBeamIsTwelveHighWithSerifsFiveWideCentredOnItsHotspot() {
  const Extent extent = ExtentOf(CursorShape::kIBeam);
  CHECK(extent.bottom - extent.top == 12);
  CHECK(extent.right - extent.left == 5);
  CHECK(extent.left == -extent.right);
  CHECK(extent.top == -extent.bottom);
  CHECK(CursorBox(CursorShape::kIBeam) == (RectF{-3.5, -7, 7, 14}));
}

void TestTheHorizontalArrowIsSixteenLongWithHeadsSixWide() {
  const Extent flat = ExtentOf(CursorShape::kHorizontal);
  CHECK(flat.right - flat.left == 16);
  CHECK(flat.bottom - flat.top == 6);
  CHECK(Has(CursorShape::kHorizontal, -8, 0));
  CHECK(Has(CursorShape::kHorizontal, 8, 0));
  CHECK(CursorBox(CursorShape::kHorizontal) == (RectF{-9, -4, 18, 8}));
}

void TestTheVerticalArrowIsTheHorizontalOneTurned() {
  const Extent tall = ExtentOf(CursorShape::kVertical);
  CHECK(tall.bottom - tall.top == 16);
  CHECK(tall.right - tall.left == 6);
  CHECK(Has(CursorShape::kVertical, 0, -8));
  CHECK(Has(CursorShape::kVertical, 0, 8));
  CHECK(CursorBox(CursorShape::kVertical) == (RectF{-4, -9, 8, 18}));
}

void TestTheDiagonalArrowsAreSixteenLongAlongTheirDiagonal() {
  const double tip = 8 * std::sqrt(0.5);
  CHECK(Has(CursorShape::kDiagonalDown, -tip, -tip));
  CHECK(Has(CursorShape::kDiagonalDown, tip, tip));
  CHECK(Has(CursorShape::kDiagonalUp, -tip, tip));
  CHECK(Has(CursorShape::kDiagonalUp, tip, -tip));
  for (const CursorShape shape :
       {CursorShape::kDiagonalDown, CursorShape::kDiagonalUp}) {
    const Extent extent = ExtentOf(shape);
    CHECK(std::abs(extent.left + extent.right) < kEpsilon);
    CHECK(std::abs(extent.top + extent.bottom) < kEpsilon);
  }
}

// Covers: toolkit-parts R74
void TestTheFixedShapesHaveNoMarks() {
  for (const CursorShape shape :
       {CursorShape::kArrow, CursorShape::kIBeam, CursorShape::kHorizontal,
        CursorShape::kVertical, CursorShape::kDiagonalDown,
        CursorShape::kDiagonalUp}) {
    CHECK(CursorFigure(shape).marks.empty());
  }
}

// Covers: toolkit-parts R74
void TestThePointingHandIsTheSpecsOutlineFromTheTopOfItsFingertip() {
  const auto figure = CursorFigure(CursorShape::kPointer);
  // The fingertip's arc starts at (-2, 2) and ends at (2, 2), over (0, 0).
  CHECK(std::abs(figure.outline.front().x + 2) < kEpsilon);
  CHECK(std::abs(figure.outline.front().y - 2) < kEpsilon);
  const Extent extent = ExtentOf(CursorShape::kPointer);
  CHECK(std::abs(extent.top) < 1e-6);
  CHECK(std::abs(extent.bottom - 19) < 1e-6);
  CHECK(std::abs(extent.right - 10.6) < 1e-6);
  CHECK(extent.left < -7);
  CHECK(extent.left > -8);
  // The outline's curves are sampled in many short steps.
  CHECK(figure.outline.size() > 100);
}

// Covers: toolkit-parts R74: its bounds are about (-8.5, -1) to (11.6, 20).
void TestTheHandsBoundsAreItsOutlineGrownByTheBorder() {
  const RectF box = CursorBox(CursorShape::kPointer);
  CHECK(box.x < -8);
  CHECK(box.x > -8.6);
  CHECK(std::abs(box.y + 1) < 1e-6);
  CHECK(std::abs(box.x + box.width - 11.6) < 1e-6);
  CHECK(std::abs(box.y + box.height - 20) < 1e-6);
}

// Whether every point of the polygon lies inside the extent.
bool Inside(const std::vector<PointF> &polygon, const Extent &extent) {
  return std::ranges::all_of(polygon, [&extent](const PointF &point) {
    return point.x > extent.left && point.x < extent.right &&
           point.y > extent.top && point.y < extent.bottom;
  });
}

// Covers: toolkit-parts R74
void TestTheHandHasThreeKnuckleStrokesInsideItsOutline() {
  const auto figure = CursorFigure(CursorShape::kPointer);
  CHECK(figure.marks.size() == 3);
  const Extent extent = ExtentOf(CursorShape::kPointer);
  for (const auto &mark : figure.marks) {
    CHECK(Inside(mark, extent));
  }
  // The first runs from (2, 8.2) to (2, 10.2), 0.8 wide with round caps.
  const auto &first = figure.marks.front();
  const auto [lowest, highest] = std::ranges::minmax_element(
      first, {}, [](const PointF &point) { return point.y; });
  CHECK(std::abs(lowest->y - 7.8) < 1e-6);
  CHECK(std::abs(highest->y - 10.6) < 1e-6);
}

void TestEveryBoxIsItsOutlineGrownByTheBorder() {
  for (const CursorShape shape :
       {CursorShape::kArrow, CursorShape::kIBeam, CursorShape::kHorizontal,
        CursorShape::kVertical, CursorShape::kDiagonalDown,
        CursorShape::kDiagonalUp, CursorShape::kPointer}) {
    const Extent extent = ExtentOf(shape);
    const RectF box = CursorBox(shape);
    CHECK(std::abs(box.x - (extent.left - 1)) < kEpsilon);
    CHECK(std::abs(box.y - (extent.top - 1)) < kEpsilon);
    CHECK(std::abs(box.width - (extent.right - extent.left + 2)) < kEpsilon);
    CHECK(std::abs(box.height - (extent.bottom - extent.top + 2)) < kEpsilon);
  }
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestTheArrowIsTheOutlineTheCoreAlwaysDrew();
  TestTheFixedShapesHaveNoMarks();
  TestThePointingHandIsTheSpecsOutlineFromTheTopOfItsFingertip();
  TestTheHandsBoundsAreItsOutlineGrownByTheBorder();
  TestTheHandHasThreeKnuckleStrokesInsideItsOutline();
  TestTheIBeamIsTwelveHighWithSerifsFiveWideCentredOnItsHotspot();
  TestTheHorizontalArrowIsSixteenLongWithHeadsSixWide();
  TestTheVerticalArrowIsTheHorizontalOneTurned();
  TestTheDiagonalArrowsAreSixteenLongAlongTheirDiagonal();
  TestEveryBoxIsItsOutlineGrownByTheBorder();
  return check_status();
}
