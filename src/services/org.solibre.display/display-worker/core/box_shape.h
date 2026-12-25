// A box whose rounded corners and bordered edges are chosen one by one
// (toolkit-polish R53), as polygons. Pure.
#ifndef SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_BOX_SHAPE_H_
#define SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_BOX_SHAPE_H_

#include <vector>

#include "drawing/geometry.h"
#include "scene_tree.h"

namespace solibre::display {

/// The outline of `box`, clockwise from the top-left: each corner in
/// `corners` rounded by `radius` (cut to half the box's shorter side), each
/// other square.
[[nodiscard]] std::vector<PointF> BoxOutline(const RectF &box, double radius,
                                             const BoxCorners &corners);

/// The polygons that fill the border of `box`, `width` wide inside it, on the
/// edges in `edges`. A rounded corner takes the border round its arc only
/// when both its edges are on; with one on, that edge's line ends where the
/// arc begins.
[[nodiscard]] std::vector<std::vector<PointF>> BorderPolygons(
    const RectF &box, double radius, const BoxCorners &corners,
    const BoxEdges &edges, double width);

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_BOX_SHAPE_H_
