#include "cursors.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <span>
#include <vector>

#include "drawing/geometry.h"
#include "drawing/path_flatten.h"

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

// The pointing hand: its outline, in SVG path syntax in the spec's Cursors,
// and three knuckle strokes. Each curve and the arc is sampled in 32 steps,
// which keeps every segment within a quarter of a device pixel of the curve
// at the largest scale: the curves are at most 4 units long, so a step's
// sagitta is far under a hundredth of a unit.
constexpr int kHandSegments = 32;
constexpr double kKnuckleWidth = 0.8;

struct Hand {
  std::vector<PointF> outline;
  std::vector<std::vector<PointF>> marks;
};

// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
Hand MakeHand() {
  const std::vector<PathStep> path{
      MoveTo{{-2, 2}},
      ArcTo{2, 2, 0, false, true, {2, 2}},
      LineTo{{2, 8.2}},
      CubicTo{{2, 6.6}, {5, 6.6}, {5, 8.2}},
      CubicTo{{5, 6.9}, {8, 6.9}, {8, 8.6}},
      CubicTo{{8, 7.6}, {10.6, 7.6}, {10.6, 9.4}},
      LineTo{{10.6, 14}},
      CubicTo{{10.6, 17.2}, {9, 19}, {6.5, 19}},
      LineTo{{-0.5, 19}},
      CubicTo{{-2.6, 19}, {-3.6, 18}, {-4.6, 16.4}},
      LineTo{{-7.2, 12.4}},
      CubicTo{{-8, 11.2}, {-7, 9.7}, {-5.6, 10.4}},
      LineTo{{-2, 12.6}},
      Close{}};
  Hand hand;
  hand.outline = FlattenPath(path, kHandSegments);
  hand.marks.push_back(
      Capsule({2, 8.2}, {2, 10.2}, kKnuckleWidth, kHandSegments));
  hand.marks.push_back(
      Capsule({5, 8.2}, {5, 10.6}, kKnuckleWidth, kHandSegments));
  hand.marks.push_back(
      Capsule({8, 8.6}, {8, 10.6}, kKnuckleWidth, kHandSegments));
  return hand;
}
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

// The hand, flattened once at first use.
const Hand &PointingHand() {
  static const Hand kHand = MakeHand();
  return kHand;
}

}  // namespace

Figure CursorFigure(CursorShape shape) {
  switch (shape) {
    case CursorShape::kArrow:
      return {kArrow, {}};
    case CursorShape::kIBeam:
      return {kIBeam, {}};
    case CursorShape::kHorizontal:
      return {kAcross, {}};
    case CursorShape::kVertical:
      return {kVertical, {}};
    case CursorShape::kDiagonalDown:
      return {kDiagonalDown, {}};
    case CursorShape::kDiagonalUp:
      return {kDiagonalUp, {}};
    case CursorShape::kPointer:
      return {PointingHand().outline, PointingHand().marks};
  }
  return {kArrow, {}};
}

RectF CursorBox(CursorShape shape) {
  const std::span<const PointF> outline = CursorFigure(shape).outline;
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
