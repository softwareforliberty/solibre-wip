// A window's committed tree as a draw list (R26): the window's background,
// then the nodes in order, each clipped by the boxes above it that clip. Pure.
#ifndef SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_SCENE_DRAW_H_
#define SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_SCENE_DRAW_H_

#include "drawing/draw_list.h"
#include "drawing/geometry.h"
#include "drawing/glyphs.h"
#include "drawing/theme.h"
#include "scene_tree.h"

namespace solibre::display {

/// Adds the commands that draw `tree` at `scale`, in device pixels: the whole
/// window filled with `window.background` (opaque), then each node, parents
/// before their children and siblings in order. A box draws its fill and then
/// its border inside its box, a text its one line, a surface its pixels
/// scaled to its box, a region nothing. A box with `clip` clips its children
/// to its box.
void DrawWindow(DrawList &list, const Tree &tree, const Theme &theme,
                Variant variant, TextShaper &shaper, double scale);

/// The device pixels a node can draw into: its box, rounded out. Nothing for a
/// node the tree doesn't have.
[[nodiscard]] PixelRect NodeBounds(const Tree &tree, NodeId node, double scale);

/// The device pixels of a box in logical units, rounded out.
[[nodiscard]] PixelRect DeviceBounds(const UnitRect &box, double scale);

/// The device pixels a commit's changed nodes must redraw: each one's old and
/// new box, rounded out.
[[nodiscard]] Region ChangeDamage(const ChangedWindow &changed, double scale);

/// The size of a window's buffer: its content box in device pixels.
[[nodiscard]] PixelRect BufferSize(const Tree &tree, double scale);

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_SCENE_DRAW_H_
