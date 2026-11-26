// The core's state: the pointer, the field, the button and the variant; the
// damage each change makes; and the draw list of a frame. Pure.
#ifndef SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_SESSION_H_
#define SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_SESSION_H_

#include <cstddef>
#include <optional>

#include "cursors.h"
#include "drawing/damage.h"
#include "drawing/draw_list.h"
#include "drawing/geometry.h"
#include "drawing/glyphs.h"
#include "drawing/theme.h"
#include "input_events.h"
#include "pointer.h"
#include "scene.h"
#include "text_field.h"
#include "windows.h"

namespace solibre::display {

/// What to draw into one buffer, and what to tell the kernel.
struct Frame {
  DrawList list;
  /// Everything changed since the buffer last held a frame.
  Region clip;
  /// Everything changed since the frame on screen.
  Region kernel;
  /// Whether `clip` covers more than half the screen's pixels.
  bool full = false;
};

class Session {
 public:
  static constexpr std::size_t kBuffers = 2;

  /// Starts as R18 and R24 say: the `light` variant, an empty field, the
  /// button idle and the pointer at the centre. Everything is damaged.
  Session(const ScreenGeometry &screen, Theme theme, TextShaper &shaper);

  /// Applies an event (R15, R21 to R23) and adds the damage it makes. True
  /// when it switched the variant, which the model sends to the workers.
  bool Handle(const InputEvent &event);

  /// Applies R15 to a motion, moves the cursor, adds the damage it makes and
  /// gives the new position, which the model gives the router (R38).
  PointF MovePointer(const PointerMotion &motion);
  PointF MovePointer(const PointerAbsolute &absolute);

  /// The cursor takes the shape (R50), damaging the bounds of the old shape
  /// and the new one at the pointer; the same shape again damages nothing.
  void SetCursorShape(CursorShape shape);

  /// Whether the card is under the pointer: it isn't while a window is. The
  /// button hovers and takes presses only while it is.
  void SetCardUnderPointer(bool under);

  /// Damages a rectangle in logical units, rounded out to device pixels and
  /// cut to the screen: the rows of the spec's Damage table that the model
  /// works out for its windows.
  void DamageUnits(const PixelRect &units);

  /// Damages a rectangle in device pixels, cut to the screen.
  void Damage(const PixelRect &rect);

  /// Whether anything changed since the frame on screen (R29).
  [[nodiscard]] bool WantsFrame() const;

  /// The frame for `buffer` (R36): the card, then each window of the stack
  /// bottom to top (its last frame's pixels, or `window.background` until it
  /// has one, and its decorations, with the close button hovered for
  /// `close_hovered`), then the cursor. The card's commands and their shaped
  /// text are kept from one frame to the next, and made again only when the
  /// field, the button or the variant changed, so a frame of pointer motion
  /// alone makes only the cursor's.
  [[nodiscard]] Frame BuildFrame(
      std::size_t buffer, const WindowStack &stack,
      const std::optional<WindowKey> &close_hovered = std::nullopt,
      const WindowPredicate &not_responding = nullptr);

  /// `buffer` now holds the current state and is the frame on its way to the
  /// screen.
  void FrameShown(std::size_t buffer);

  [[nodiscard]] const SceneState &State() const { return state_; }
  [[nodiscard]] PointF PointerPosition() const { return pointer_.Position(); }

 private:
  void HandleKey(const KeyPress &key);
  bool HandleButton(const PointerButton &button);
  PointF AfterMove(const PointF &before);
  void DrawWindows(DrawList &list, const WindowStack &stack,
                   const std::optional<WindowKey> &close_hovered,
                   const WindowPredicate &not_responding);
  void ShowButton();
  [[nodiscard]] bool OverButton() const;
  void SwitchVariant();

  ScreenGeometry screen_;
  PixelRect screen_rect_;
  Theme theme_;
  TextShaper *shaper_;
  ResolvedTheme resolved_;
  SceneLayout layout_;
  SceneState state_;
  TextField field_;
  Pointer pointer_;
  DamageTracker damage_;
  DrawList scene_list_;
  bool scene_stale_ = true;
  bool card_under_pointer_ = true;
  bool left_held_ = false;
  CursorShape cursor_ = CursorShape::kArrow;
  bool press_began_over_button_ = false;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_SESSION_H_
