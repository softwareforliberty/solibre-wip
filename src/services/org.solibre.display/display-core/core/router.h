// Where each input event goes (R38 to R40): to a worker as a pointer, key,
// focus or close message, or to a move, which the router does itself on the
// window stack; an event over no window, or a key with none focused, goes
// nowhere (system-settings R10). It keeps no pointer of its own: it takes the
// position the session gives, and tracks the grab, the content box the pointer
// is in and the close button's hover. Pure.
#ifndef SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_ROUTER_H_
#define SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_ROUTER_H_

#include <cstdint>
#include <optional>
#include <variant>
#include <vector>

#include "cursors.h"
#include "drawing/geometry.h"
#include "input_events.h"
#include "protocol/worker.h"
#include "windows.h"

namespace solibre::display {

/// The messages the router gives a worker, which the model sends to the
/// window's worker.
using WorkerInput =
    std::variant<protocol::worker::Pointer, protocol::worker::Key,
                 protocol::worker::Scroll, protocol::worker::Focus,
                 protocol::worker::Close>;

/// The message is for the worker of the window `window.app` owns.
struct ToWorker {
  WindowKey window;
  WorkerInput message;
};

/// The window's content box changed size or place, by a resize: the model
/// sends its worker the new size (R47).
struct WindowResized {
  WindowKey window;
};

/// A box in logical units whose look changed: a window raised, focused,
/// moved, or its close button hovered.
struct Redraw {
  PixelRect area;
};

/// A press that the desktop is told of and that goes nowhere else, with its
/// release: one outside the desktop's windows, or on the dock, while a `menu`
/// window is shown (R26). The model sends `dismiss`. While an app's pop-up
/// menu is shown (R26), a press that isn't on it is this too, naming the
/// pop-up, which the model closes.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain value that the model reads.
struct Dismissed {
  std::optional<WindowKey> pop_up;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

using Routed = std::variant<ToWorker, Redraw, WindowResized, Dismissed>;

class InputRouter {
 public:
  /// Routes the event, with the pointer at `position` once the event is
  /// applied, over `stack`, which a press raises and focuses on and a drag
  /// moves in. Each pointer and scroll message carries `modifiers`, those held
  /// (canvas-slider R6, R22), which decide nothing here.
  [[nodiscard]] std::vector<Routed> Route(const InputEvent &event,
                                          const PointF &position,
                                          WindowStack &stack,
                                          std::uint8_t modifiers);

  /// The shape of the cursor over `hit` (R50): the arrow, but the I-beam over
  /// a window's content whose worker asked for `text`.
  [[nodiscard]] static CursorShape CursorFor(
      const std::optional<Hit> &hit,
      protocol::worker::CursorShape worker_shape);

  /// The cursor of a resize's edge or corner (R50): its two-headed arrow.
  [[nodiscard]] static CursorShape CursorForEdge(ResizeEdge edge);

  /// The edge or corner a resize is moving, until the left button is released
  /// (R50); nothing when none is.
  [[nodiscard]] std::optional<ResizeEdge> ResizeGrab() const;

  /// The window whose close button the pointer is over.
  [[nodiscard]] std::optional<WindowKey> CloseHovered() const {
    return hovered_;
  }

  /// Forgets a window that is gone, so no grab or hover names it.
  void Forget(const WindowKey &key);

 private:
  enum class Grab { kNone, kWindow, kMove, kClose, kResize, kSwallow };

  void OnMotion(const PointF &position, WindowStack &stack,
                std::vector<Routed> &out);
  void OnButton(const PointerButton &button, const PointF &position,
                WindowStack &stack, std::vector<Routed> &out);
  void Press(const PointerButton &button, const PointF &position,
             WindowStack &stack, std::vector<Routed> &out);
  [[nodiscard]] bool MotionGrabbed(const PointF &position, WindowStack &stack,
                                   std::vector<Routed> &out);
  void BeginGrab(Grab grab, WindowKey window);
  void PressContent(const Window *window, WindowKey key,
                    const PointerButton &button, const PointF &position,
                    std::vector<Routed> &out);
  void PressBackground(WindowStack &stack, std::vector<Routed> &out);
  void ReleaseToWindow(const PointerButton &button, const PointF &position,
                       const WindowStack &stack,
                       std::vector<Routed> &out) const;
  void PressFrame(const Hit &hit, const PointF &position, WindowStack &stack);
  void MoveGrabbed(const PointF &position, WindowStack &stack,
                   std::vector<Routed> &out);
  void EndGrab(const PointerButton &button, const PointF &position,
               WindowStack &stack, std::vector<Routed> &out);
  void ResizeGrabbed(const PointF &position, WindowStack &stack,
                     std::vector<Routed> &out);
  void ClickClose(const PointF &position, const WindowStack &stack,
                  std::vector<Routed> &out) const;
  void Release(const PointerButton &button, const PointF &position,
               WindowStack &stack, std::vector<Routed> &out);
  void Cross(const PointF &position, const WindowStack &stack,
             std::vector<Routed> &out);
  void Hover(const std::optional<WindowKey> &now, const WindowStack &stack,
             std::vector<Routed> &out);

  Grab grab_ = Grab::kNone;
  WindowKey grabbed_;
  PointF last_;
  /// A resize's edge, the window's content box when it began and the
  /// pointer's place then.
  ResizeEdge resize_edge_ = ResizeEdge::kNone;
  PixelRect resize_start_;
  PointF resize_anchor_;
  int held_ = 0;
  std::optional<WindowKey> inside_;
  std::optional<WindowKey> hovered_;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_ROUTER_H_
