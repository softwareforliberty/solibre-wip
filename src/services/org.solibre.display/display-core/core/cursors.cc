#include "cursors.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <span>

#include "drawing/geometry.h"

namespace solibre::display {
namespace {

// The arrow, from its tip.
constexpr std::array<PointF, 7> kArrow = {
    {{0, 0}, {0, 16}, {4, 12}, {7, 18}, {9, 17}, {6, 11}, {11, 11}}};

// The I-beam, 12 high with serifs 5 wide and strokes 1 thick, about its
// centre.
constexpr std::array<PointF, 12> kIBeam = {{{-2.5, -6},
                                            {2.5, -6},
                                            {2.5, -5},
                                            {0.5, -5},
                                            {0.5, 5},
                                            {2.5, 5},
                                            {2.5, 6},
                                            {-2.5, 6},
                                            {-2.5, 5},
                                            {-0.5, 5},
                                            {-0.5, -5},
                                            {-2.5, -5}}};

// The two-headed arrow along x, 16 long, its heads 6 wide and 4 long on a
// shaft 2 wide, about its centre.
constexpr std::array<PointF, 10> kAcross = {{{-8, 0},
                                             {-4, -3},
                                             {-4, -1},
                                             {4, -1},
                                             {4, -3},
                                             {8, 0},
                                             {4, 3},
                                             {4, 1},
                                             {-4, 1},
                                             {-4, 3}}};

constexpr double kHalfRoot = 0.70710678118654752;

// `kAcross` turned: down the y axis, or by 45 degrees either way.
constexpr std::array<PointF, kAcross.size()> Turned(double cos, double sin) {
  std::array<PointF, kAcross.size()> out{};
  for (std::size_t i = 0; i < kAcross.size(); ++i) {
    const PointF &point = kAcross.at(i);
    out.at(i) = {point.x * cos - point.y * sin, point.x * sin + point.y * cos};
  }
  return out;
}

constexpr std::array<PointF, kAcross.size()> kVertical = Turned(0, 1);
constexpr std::array<PointF, kAcross.size()> kDiagonalDown =
    Turned(kHalfRoot, kHalfRoot);
constexpr std::array<PointF, kAcross.size()> kDiagonalUp =
    Turned(kHalfRoot, -kHalfRoot);

}  // namespace

std::span<const PointF> CursorOutline(CursorShape shape) {
  switch (shape) {
    case CursorShape::kArrow:
      return kArrow;
    case CursorShape::kIBeam:
      return kIBeam;
    case CursorShape::kHorizontal:
      return kAcross;
    case CursorShape::kVertical:
      return kVertical;
    case CursorShape::kDiagonalDown:
      return kDiagonalDown;
    case CursorShape::kDiagonalUp:
      return kDiagonalUp;
  }
  return kArrow;
}

RectF CursorBox(CursorShape shape) {
  const std::span<const PointF> outline = CursorOutline(shape);
  RectF extent{outline.front().x, outline.front().y, 0, 0};
  double right = extent.x;
  double bottom = extent.y;
  for (const PointF &point : outline) {
    extent.x = std::min(extent.x, point.x);
    extent.y = std::min(extent.y, point.y);
    right = std::max(right, point.x);
    bottom = std::max(bottom, point.y);
  }
  return {extent.x - kCursorBorder, extent.y - kCursorBorder,
          right - extent.x + 2 * kCursorBorder,
          bottom - extent.y + 2 * kCursorBorder};
}

}  // namespace solibre::display
