// A window's resolved frame as a draw list (R26): the window's background,
// then the nodes in order, each clipped by the boxes above it that clip, and
// only those that meet the damage. Pure.
#ifndef SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_SCENE_DRAW_H_
#define SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_SCENE_DRAW_H_

#include "drawing/draw_list.h"
#include "drawing/geometry.h"
#include "frame.h"
#include "scene_tree.h"

namespace solibre::display {

/// Adds the commands that draw `frame`, in device pixels: the whole window
/// filled with its background (opaque), then each node whose shown part meets
/// `damage`, parents before their children and siblings in order. A box
/// draws its fill and then its border inside its box, a text its lines, a
/// field its box and then its text or placeholder, a surface its pixels
/// scaled to its box, a region nothing. A button, a scroll and a list draw as
/// boxes until their own looks come.
void DrawFrame(DrawList &list, const ResolvedFrame &frame,
               const Region &damage);

/// The device pixels of a box in logical units, rounded out.
[[nodiscard]] PixelRect DeviceBounds(const RectF &box, double scale);

/// The size of a window's buffer: its content box in device pixels.
[[nodiscard]] PixelRect BufferSize(const Tree &tree, double scale);

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_SCENE_DRAW_H_
