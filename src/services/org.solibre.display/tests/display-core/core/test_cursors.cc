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

#include "../../../../../../tests/support/check.h"
#include "drawing/geometry.h"

// The numbers are the spec's sizes.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::CursorBox;
using solibre::display::CursorOutline;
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
  for (const PointF &point : CursorOutline(shape)) {
    extent.left = std::min(extent.left, point.x);
    extent.top = std::min(extent.top, point.y);
    extent.right = std::max(extent.right, point.x);
    extent.bottom = std::max(extent.bottom, point.y);
  }
  return extent;
}

bool Has(CursorShape shape, double x, double y) {
  const std::span<const PointF> outline = CursorOutline(shape);
  return std::ranges::any_of(outline, [&](const PointF &point) {
    return std::abs(point.x - x) < 1e-6 && std::abs(point.y - y) < 1e-6;
  });
}

void TestTheArrowIsTheOutlineTheCoreAlwaysDrew() {
  const std::span<const PointF> arrow = CursorOutline(CursorShape::kArrow);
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

void TestEveryBoxIsItsOutlineGrownByTheBorder() {
  for (const CursorShape shape :
       {CursorShape::kArrow, CursorShape::kIBeam, CursorShape::kHorizontal,
        CursorShape::kVertical, CursorShape::kDiagonalDown,
        CursorShape::kDiagonalUp}) {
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
  TestTheIBeamIsTwelveHighWithSerifsFiveWideCentredOnItsHotspot();
  TestTheHorizontalArrowIsSixteenLongWithHeadsSixWide();
  TestTheVerticalArrowIsTheHorizontalOneTurned();
  TestTheDiagonalArrowsAreSixteenLongAlongTheirDiagonal();
  TestEveryBoxIsItsOutlineGrownByTheBorder();
  return check_status();
}
