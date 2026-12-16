// A path of lines, cubic curves and elliptic arcs flattened to a polygon, and
// the polygon of a round-capped stroke (toolkit-parts R74, Cursors). Pure.
#ifndef SOLIBRE_DISPLAY_DRAWING_PATH_FLATTEN_H_
#define SOLIBRE_DISPLAY_DRAWING_PATH_FLATTEN_H_

#include <span>
#include <variant>
#include <vector>

#include "geometry.h"

namespace solibre::display {

// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// Plain values that describe a path, as SVG's path data does.

/// Starts the path at a point.
struct MoveTo {
  PointF to;
};

/// A straight line to a point.
struct LineTo {
  PointF to;
};

/// A cubic curve to a point, bent by two control points.
struct CubicTo {
  PointF first;
  PointF second;
  PointF to;
};

/// An arc of an ellipse to a point, as SVG's `A` command has it: the radii,
/// the turn of the ellipse's x axis in degrees, whether to take the larger of
/// the two arcs, and whether it is drawn in the direction of rising angle
/// (clockwise on a screen whose y runs down).
struct ArcTo {
  double radius_x = 0;
  double radius_y = 0;
  double rotation = 0;
  bool large = false;
  bool sweep = false;
  PointF to;
};

/// Closes the path: its last point joins its first, which a polygon does
/// itself.
struct Close {};
// NOLINTEND(misc-non-private-member-variables-in-classes)

using PathStep = std::variant<MoveTo, LineTo, CubicTo, ArcTo, Close>;

/// The points of a path of one outline, in order: each curve and arc is cut
/// into `segments` equal steps of its parameter, so the polygon is the curve
/// sampled. An arc whose radii are too small to reach its end is scaled up
/// until it does, and one with a radius of 0 is a line, as SVG says.
[[nodiscard]] std::vector<PointF> FlattenPath(std::span<const PathStep> path,
                                              int segments);

/// The polygon of a stroke from `from` to `to`, `width` wide, with a
/// semicircular cap at each end of `segments` steps: a circle when the two
/// points are one.
[[nodiscard]] std::vector<PointF> Capsule(const PointF &from, const PointF &to,
                                          double width, int segments);

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DRAWING_PATH_FLATTEN_H_
