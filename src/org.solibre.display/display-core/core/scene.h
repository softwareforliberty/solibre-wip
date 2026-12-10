// The built-in scene: the screen's background and the cursor (The scene in
// the spec). Pure.
#ifndef SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_SCENE_H_
#define SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_SCENE_H_

#include "cursors.h"
#include "drawing/draw_list.h"
#include "drawing/geometry.h"
#include "drawing/theme.h"

namespace solibre::display {

/// The screen in device pixels and the scale: one logical unit is `scale`
/// pixels.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain value with two questions to ask of it.
struct ScreenGeometry {
  int width = 0;
  int height = 0;
  double scale = 1;

  /// The scene's logical size: the pixels divided by the scale, rounded down.
  [[nodiscard]] int LogicalWidth() const;
  [[nodiscard]] int LogicalHeight() const;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// Adds the scene to `list` (system-settings R9): the screen's `desktop.
/// background`, drawn opaque. Nothing else belongs to the core's own scene.
void DrawScene(DrawList &list, const ScreenGeometry &screen,
               const ResolvedTheme &theme);

/// Adds the cursor's two commands, its hotspot on the device pixel that holds
/// `pointer` (the position rounded down), so they differ from one frame to
/// another only by a whole-pixel offset. The shape is the arrow unless given.
void DrawCursor(DrawList &list, const PointF &pointer, double scale,
                const ResolvedTheme &theme,
                CursorShape shape = CursorShape::kArrow);

/// The cursor's bounds at `pointer`, on the same pixel `DrawCursor` uses: the
/// shape's box (the arrow's is from (-1, -1) to (12, 19) logical units from
/// the hotspot), rounded out.
[[nodiscard]] PixelRect CursorBounds(const PointF &pointer, double scale,
                                     CursorShape shape = CursorShape::kArrow);

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_SCENE_H_
