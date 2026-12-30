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
constexpr std::array<PointF, 7> kArrow = {{{.x = 0, .y = 0},
                                           {.x = 0, .y = 16},
                                           {.x = 4, .y = 12},
                                           {.x = 7, .y = 18},
                                           {.x = 9, .y = 17},
                                           {.x = 6, .y = 11},
                                           {.x = 11, .y = 11}}};

// The I-beam, 12 high with serifs 5 wide and strokes 1 thick, about its
// centre.
constexpr std::array<PointF, 12> kIBeam = {{{.x = -2.5, .y = -6},
                                            {.x = 2.5, .y = -6},
                                            {.x = 2.5, .y = -5},
                                            {.x = 0.5, .y = -5},
                                            {.x = 0.5, .y = 5},
                                            {.x = 2.5, .y = 5},
                                            {.x = 2.5, .y = 6},
                                            {.x = -2.5, .y = 6},
                                            {.x = -2.5, .y = 5},
                                            {.x = -0.5, .y = 5},
                                            {.x = -0.5, .y = -5},
                                            {.x = -2.5, .y = -5}}};

// The two-headed arrow along x, 16 long, its heads 6 wide and 4 long on a
// shaft 2 wide, about its centre.
constexpr std::array<PointF, 10> kAcross = {{{.x = -8, .y = 0},
                                             {.x = -4, .y = -3},
                                             {.x = -4, .y = -1},
                                             {.x = 4, .y = -1},
                                             {.x = 4, .y = -3},
                                             {.x = 8, .y = 0},
                                             {.x = 4, .y = 3},
                                             {.x = 4, .y = 1},
                                             {.x = -4, .y = 1},
                                             {.x = -4, .y = 3}}};

constexpr double kHalfRoot = 0.70710678118654752;

// `kAcross` turned: down the y axis, or by 45 degrees either way.
constexpr std::array<PointF, kAcross.size()> Turned(double cos, double sin) {
  std::array<PointF, kAcross.size()> out{};
  for (std::size_t i = 0; i < kAcross.size(); ++i) {
    const PointF &point = kAcross.at(i);
    out.at(i) = {.x = point.x * cos - point.y * sin,
                 .y = point.x * sin + point.y * cos};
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
  const std::vector<PathStep> path{MoveTo{{.x = -2, .y = 2}},
                                   ArcTo{.radius_x = 2,
                                         .radius_y = 2,
                                         .rotation = 0,
                                         .large = false,
                                         .sweep = true,
                                         .to = {.x = 2, .y = 2}},
                                   LineTo{{.x = 2, .y = 8.2}},
                                   CubicTo{.first = {.x = 2, .y = 6.6},
                                           .second = {.x = 5, .y = 6.6},
                                           .to = {.x = 5, .y = 8.2}},
                                   CubicTo{.first = {.x = 5, .y = 6.9},
                                           .second = {.x = 8, .y = 6.9},
                                           .to = {.x = 8, .y = 8.6}},
                                   CubicTo{.first = {.x = 8, .y = 7.6},
                                           .second = {.x = 10.6, .y = 7.6},
                                           .to = {.x = 10.6, .y = 9.4}},
                                   LineTo{{.x = 10.6, .y = 14}},
                                   CubicTo{.first = {.x = 10.6, .y = 17.2},
                                           .second = {.x = 9, .y = 19},
                                           .to = {.x = 6.5, .y = 19}},
                                   LineTo{{.x = -0.5, .y = 19}},
                                   CubicTo{.first = {.x = -2.6, .y = 19},
                                           .second = {.x = -3.6, .y = 18},
                                           .to = {.x = -4.6, .y = 16.4}},
                                   LineTo{{.x = -7.2, .y = 12.4}},
                                   CubicTo{.first = {.x = -8, .y = 11.2},
                                           .second = {.x = -7, .y = 9.7},
                                           .to = {.x = -5.6, .y = 10.4}},
                                   LineTo{{.x = -2, .y = 12.6}},
                                   Close{}};
  Hand hand;
  hand.outline = FlattenPath(path, kHandSegments);
  hand.marks.push_back(Capsule({.x = 2, .y = 8.2}, {.x = 2, .y = 10.2},
                               kKnuckleWidth, kHandSegments));
  hand.marks.push_back(Capsule({.x = 5, .y = 8.2}, {.x = 5, .y = 10.6},
                               kKnuckleWidth, kHandSegments));
  hand.marks.push_back(Capsule({.x = 8, .y = 8.6}, {.x = 8, .y = 10.6},
                               kKnuckleWidth, kHandSegments));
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
      return {.outline = kArrow, .marks = {}};
    case CursorShape::kIBeam:
      return {.outline = kIBeam, .marks = {}};
    case CursorShape::kHorizontal:
      return {.outline = kAcross, .marks = {}};
    case CursorShape::kVertical:
      return {.outline = kVertical, .marks = {}};
    case CursorShape::kDiagonalDown:
      return {.outline = kDiagonalDown, .marks = {}};
    case CursorShape::kDiagonalUp:
      return {.outline = kDiagonalUp, .marks = {}};
    case CursorShape::kPointer:
      return {.outline = PointingHand().outline, .marks = PointingHand().marks};
  }
  return {.outline = kArrow, .marks = {}};
}

RectF CursorBox(CursorShape shape) {
  const std::span<const PointF> outline = CursorFigure(shape).outline;
  RectF extent{
      .x = outline.front().x, .y = outline.front().y, .width = 0, .height = 0};
  double right = extent.x;
  double bottom = extent.y;
  for (const PointF &point : outline) {
    extent.x = std::min(extent.x, point.x);
    extent.y = std::min(extent.y, point.y);
    right = std::max(right, point.x);
    bottom = std::max(bottom, point.y);
  }
  return {.x = extent.x - kCursorBorder,
          .y = extent.y - kCursorBorder,
          .width = right - extent.x + 2 * kCursorBorder,
          .height = bottom - extent.y + 2 * kCursorBorder};
}

}  // namespace solibre::display
