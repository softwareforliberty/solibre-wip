#include "box_shape.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <utility>
#include <vector>

#include "drawing/geometry.h"
#include "scene_tree.h"

namespace solibre::display {
namespace {

constexpr std::size_t kSides = 4;
// An arc is cut into this many steps, a few more than the eye needs at a
// corner's size.
constexpr int kArcSteps = 12;
constexpr double kQuarterTurn = std::numbers::pi / 2;
constexpr double kHalf = 0.5;

// The four of a box's corners or edges, clockwise from the top-left (the top).
using Flags = std::array<bool, kSides>;

// One corner of the box: the centre of its arc, the angle the arc starts at,
// its radius (0 for a square corner) and the point a square corner takes.
struct Corner {
  PointF centre;
  double start = 0;
  double radius = 0;
  PointF square;
};

Flags FlagsOf(const BoxCorners &corners) {
  return {corners.top_left, corners.top_right, corners.bottom_right,
          corners.bottom_left};
}

Flags FlagsOf(const BoxEdges &edges) {
  return {edges.top, edges.right, edges.bottom, edges.left};
}

std::array<Corner, kSides> CornersOf(const RectF &box, double radius,
                                     const Flags &rounded) {
  const double cut =
      std::max(std::min(radius, std::min(box.width, box.height) * kHalf), 0.0);
  const auto at = [&](std::size_t index) {
    return rounded.at(index) ? cut : 0.0;
  };
  const double right = box.x + box.width;
  const double bottom = box.y + box.height;
  return {{
      {.centre = {.x = box.x + at(0), .y = box.y + at(0)},
       .start = 2 * kQuarterTurn,
       .radius = at(0),
       .square = {.x = box.x, .y = box.y}},
      {.centre = {.x = right - at(1), .y = box.y + at(1)},
       .start = 3 * kQuarterTurn,
       .radius = at(1),
       .square = {.x = right, .y = box.y}},
      {.centre = {.x = right - at(2), .y = bottom - at(2)},
       .start = 0,
       .radius = at(2),
       .square = {.x = right, .y = bottom}},
      {.centre = {.x = box.x + at(3), .y = bottom - at(3)},
       .start = kQuarterTurn,
       .radius = at(3),
       .square = {.x = box.x, .y = bottom}},
  }};
}

// The points of a corner's arc at `radius`, clockwise, or the square corner
// when the corner is not rounded.
std::vector<PointF> ArcPoints(const Corner &corner, double radius) {
  if (corner.radius <= 0) {
    return {corner.square};
  }
  std::vector<PointF> points;
  points.reserve(kArcSteps + 1);
  for (int step = 0; step <= kArcSteps; ++step) {
    const double angle = corner.start + (kQuarterTurn * step / kArcSteps);
    points.push_back({.x = corner.centre.x + (radius * std::cos(angle)),
                      .y = corner.centre.y + (radius * std::sin(angle))});
  }
  return points;
}

// How far edge `edge` stops short of the corner `index` it meets: the arc of a
// rounded corner, or, at a square corner, the width of a horizontal edge's
// border when the edge is vertical, so the two do not draw the corner twice.
double Trim(const Corner &corner, std::size_t index, std::size_t edge,
            const Flags &edges, double width) {
  if (corner.radius > 0) {
    return corner.radius;
  }
  const bool vertical = edge % 2 == 1;
  // The horizontal edge at this corner: the top at the corners 0 and 1, the
  // bottom at 2 and 3.
  const std::size_t horizontal = index < 2 ? 0 : 2;
  return vertical && edges.at(horizontal) ? width : 0;
}

// The rectangle of an edge's straight line, `begin` short of the corner it
// starts at and `end` short of the one it ends at, going clockwise.
std::vector<PointF> EdgeLine(const RectF &box, std::size_t edge, double begin,
                             double end, double width) {
  const double right = box.x + box.width;
  const double bottom = box.y + box.height;
  switch (edge) {
    case 0:  // Top, left to right.
      return {{.x = box.x + begin, .y = box.y},
              {.x = right - end, .y = box.y},
              {.x = right - end, .y = box.y + width},
              {.x = box.x + begin, .y = box.y + width}};
    case 1:  // Right, top to bottom.
      return {{.x = right - width, .y = box.y + begin},
              {.x = right, .y = box.y + begin},
              {.x = right, .y = bottom - end},
              {.x = right - width, .y = bottom - end}};
    case 2:  // Bottom, right to left.
      return {{.x = box.x + end, .y = bottom - width},
              {.x = right - begin, .y = bottom - width},
              {.x = right - begin, .y = bottom},
              {.x = box.x + end, .y = bottom}};
    default:  // Left, bottom to top.
      return {{.x = box.x, .y = box.y + end},
              {.x = box.x + width, .y = box.y + end},
              {.x = box.x + width, .y = bottom - begin},
              {.x = box.x, .y = bottom - begin}};
  }
}

}  // namespace

std::vector<PointF> BoxOutline(const RectF &box, double radius,
                               const BoxCorners &corners) {
  std::vector<PointF> outline;
  for (const Corner &corner : CornersOf(box, radius, FlagsOf(corners))) {
    const std::vector<PointF> arc = ArcPoints(corner, corner.radius);
    outline.insert(outline.end(), arc.begin(), arc.end());
  }
  return outline;
}

std::vector<std::vector<PointF>> BorderPolygons(const RectF &box, double radius,
                                                const BoxCorners &corners,
                                                const BoxEdges &edges,
                                                double width) {
  std::vector<std::vector<PointF>> polygons;
  if (width <= 0) {
    return polygons;
  }
  const Flags bordered = FlagsOf(edges);
  const std::array<Corner, kSides> shape =
      CornersOf(box, radius, FlagsOf(corners));
  for (std::size_t edge = 0; edge < kSides; ++edge) {
    if (!bordered.at(edge)) {
      continue;
    }
    const std::size_t to = (edge + 1) % kSides;
    polygons.push_back(
        EdgeLine(box, edge, Trim(shape.at(edge), edge, edge, bordered, width),
                 Trim(shape.at(to), to, edge, bordered, width), width));
  }
  // A rounded corner takes the border round its arc when both its edges do.
  for (std::size_t index = 0; index < kSides; ++index) {
    const Corner &corner = shape.at(index);
    if (corner.radius <= 0 || !bordered.at(index) ||
        !bordered.at((index + kSides - 1) % kSides)) {
      continue;
    }
    std::vector<PointF> band = ArcPoints(corner, corner.radius);
    const std::vector<PointF> inner =
        ArcPoints(corner, std::max(corner.radius - width, 0.0));
    band.insert(band.end(), inner.rbegin(), inner.rend());
    polygons.push_back(std::move(band));
  }
  return polygons;
}

}  // namespace solibre::display
