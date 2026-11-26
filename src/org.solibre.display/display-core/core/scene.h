// The built-in scene: where its boxes are, and the draw list for a state
// (The scene in the spec). Pure; text comes through the `TextShaper` port.
#ifndef SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_SCENE_H_
#define SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_SCENE_H_

#include <string>

#include "cursors.h"
#include "drawing/draw_list.h"
#include "drawing/geometry.h"
#include "drawing/glyphs.h"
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

/// The scene's boxes in device pixels. A text's box is as high as its font's
/// ascender less its descender; its baseline is the ascender below the top.
struct SceneLayout {
  double scale = 1;
  RectF screen;
  RectF card;
  RectF title;
  RectF label;
  RectF field;
  /// Where the typed text goes: inset 8 from the field's left, and as wide as
  /// the field less 16. Not cut, so the baseline stays where the font centres
  /// the text, even for a font taller than the field.
  RectF field_text;
  /// The part of `field_text` inside the field, which clips the typed text.
  RectF field_text_clip;
  RectF button;
  /// The button's label box: the button's width, centred on its height.
  RectF button_text;
};

enum class ButtonState { kIdle, kHovered, kPressed };

/// What the drawing depends on.
struct SceneState {
  Variant variant = Variant::kLight;
  std::string field_text;
  ButtonState button = ButtonState::kIdle;
};

/// The boxes of a screen. Positions are whole logical units, rounded down.
[[nodiscard]] SceneLayout Layout(const ScreenGeometry &screen,
                                 const ResolvedTheme &theme,
                                 TextShaper &shaper);

/// Adds the scene to `list`: the opaque background, card, title, label,
/// field with its text, and button with its label. Each text is shaped here.
void DrawScene(DrawList &list, const SceneLayout &layout,
               const SceneState &state, const ResolvedTheme &theme,
               TextShaper &shaper);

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
