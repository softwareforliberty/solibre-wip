// The core's state: the pointer, the field, the button and the variant; the
// damage each change makes; and the draw list of a frame. Pure.
#ifndef SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_SESSION_H_
#define SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_SESSION_H_

#include <cstddef>

#include "drawing/damage.h"
#include "drawing/draw_list.h"
#include "drawing/geometry.h"
#include "drawing/glyphs.h"
#include "drawing/theme.h"
#include "input_events.h"
#include "pointer.h"
#include "scene.h"
#include "text_field.h"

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

  /// Applies an event (R15, R21 to R23) and adds the damage it makes.
  void Handle(const InputEvent &event);

  /// Whether anything changed since the frame on screen (R29).
  [[nodiscard]] bool WantsFrame() const;

  /// The frame for `buffer`. The scene's commands and their shaped text are
  /// kept from one frame to the next, and made again only when the field, the
  /// button or the variant changed, so a frame of pointer motion alone makes
  /// only the cursor's.
  [[nodiscard]] Frame BuildFrame(std::size_t buffer);

  /// `buffer` now holds the current state and is the frame on its way to the
  /// screen.
  void FrameShown(std::size_t buffer);

  [[nodiscard]] const SceneState &State() const { return state_; }
  [[nodiscard]] PointF PointerPosition() const { return pointer_.Position(); }

 private:
  void Damage(const PixelRect &rect);
  void HandleKey(const KeyPress &key);
  void HandleButton(const PointerButton &button);
  void MovePointer(double x, double y, bool absolute);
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
  bool left_held_ = false;
  bool press_began_over_button_ = false;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_SESSION_H_
