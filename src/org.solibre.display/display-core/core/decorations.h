// A window's decorations (R42, R36): the title bar, its title, the close
// button, the border and the unresponsive mark, in the theme's roles. Pure.
#ifndef SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_DECORATIONS_H_
#define SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_DECORATIONS_H_

#include "drawing/draw_list.h"
#include "drawing/geometry.h"
#include "drawing/glyphs.h"
#include "drawing/theme.h"
#include "windows.h"

namespace solibre::display {

/// The boxes of [Decorations](spec.md#decorations) for a content box, in
/// logical units.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain value that the drawing and the routing read.
struct FrameBoxes {
  /// The border's outer box: the title bar and content box with 1 unit round.
  PixelRect frame;
  PixelRect title_bar;
  /// What the title is clipped to: the title bar's width less 64, centred.
  PixelRect title_clip;
  PixelRect content;
  /// The square round the close button's centre that takes presses.
  PixelRect close_square;
  /// The close button's circle: its box, which is square.
  PixelRect close_circle;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

[[nodiscard]] FrameBoxes FrameGeometry(const PixelRect &content);

/// Adds the window's decorations to the list, over its content, at the scale:
/// the border, the title bar in the colour its state gives (unresponsive or
/// not responding over focused over inactive), the title (with ` (not
/// responding)` after it for a window whose app is, and that is not
/// unresponsive: the worker's flag, which `Window` never copies), the close
/// button (hovered or not) and, for an unresponsive window, the overlay over
/// the content box. A not-responding window has no overlay: its content stays
/// live (toolkit-demo R48).
void DrawDecorations(DrawList &list, const Window &window, bool focused,
                     bool hovered, bool not_responding,
                     const ResolvedTheme &theme, TextShaper &shaper,
                     double scale);

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_DECORATIONS_H_
