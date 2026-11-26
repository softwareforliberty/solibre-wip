// The windows the core shows (R34, R38 to R40, Placement): their places in
// logical units, their stacking and focus, the part of one a point is over,
// and the pixels each shows. Pure.
#ifndef SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_WINDOWS_H_
#define SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_WINDOWS_H_

#include <compare>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "drawing/geometry.h"
#include "pixels.h"
#include "protocol/worker.h"

namespace solibre::display {

/// What the model calls an app connection and a worker, and a window's id on
/// its app's side. A window belongs to its app, so it outlives its worker.
using AppId = std::uint32_t;
using WorkerId = std::uint32_t;

// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain pair that is compared and keyed on.
struct WindowKey {
  AppId app = 0;
  std::uint32_t id = 0;
  auto operator<=>(const WindowKey &) const = default;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// The parts of a window's frame, as the pointer can be over them.
enum class Part { kContent, kCloseButton, kTitleBar, kBorder };

struct Hit {
  WindowKey window;
  Part part = Part::kContent;
};

/// The title bar's height, and the border's width, in logical units
/// ([Decorations](spec.md#decorations)).
inline constexpr int kTitleBarHeight = 28;
inline constexpr int kFrameBorder = 1;
/// The close button: its centre from the content box's left and above its top,
/// and the side of the square that takes presses.
inline constexpr int kCloseCentreX = 16;
inline constexpr int kCloseCentreY = 14;
inline constexpr int kCloseSquare = 20;
/// How much of its title bar a moved window keeps on the screen.
inline constexpr int kKeptTitleBar = 32;

/// A window, with its content box in logical units on the screen.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain record that the model and the drawing read.
struct Window {
  WindowKey key;
  std::string title;
  PixelRect content;
  bool unresponsive = false;
  /// The pixels it shows, and which worker's buffer they are: the lease is
  /// all it holds of them.
  std::unique_ptr<PixelLease> shown;
  WorkerId worker = 0;
  std::uint32_t buffer = 0;
  /// The shape its worker asked for over its content (R50).
  protocol::worker::CursorShape cursor = protocol::worker::CursorShape::kArrow;
  /// The worker whose buffer `shown` is, which is not `worker` after a
  /// restart until the new worker's first frame is shown.
  WorkerId shown_worker = 0;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// A question about a window that something other than the window answers,
/// such as whether its worker's app is marked not responding, which `Window`
/// never copies. Empty reads as no for every window.
using WindowPredicate = std::function<bool(const Window &)>;

/// The frame of a content box: the title bar and border round it.
[[nodiscard]] PixelRect FrameOf(const PixelRect &content);

class WindowStack {
 public:
  /// A stack for a screen of `width` by `height` logical units.
  WindowStack(int width, int height);

  /// Places a new window of the size, at `keep` when given and otherwise at the
  /// next place in Placement's order, and raises and focuses it. Nothing when
  /// `key` is a window already.
  Window *Place(const WindowKey &key, std::string title, int width, int height,
                std::optional<PixelRect> keep = std::nullopt);

  [[nodiscard]] Window *Find(const WindowKey &key);
  [[nodiscard]] const Window *Find(const WindowKey &key) const;

  /// Moves the window to the top of the stack.
  void Raise(const WindowKey &key);

  /// Focuses the window, or none; the one that was focused, if the focus
  /// changed.
  std::optional<WindowKey> Focus(const std::optional<WindowKey> &key);
  [[nodiscard]] std::optional<WindowKey> Focused() const { return focus_; }

  /// Moves the window by the units, keeping at least `kKeptTitleBar` of its
  /// title bar on the screen.
  void MoveBy(const WindowKey &key, int dx, int dy);

  /// Removes the window; the focus goes to none if it had it.
  void Remove(const WindowKey &key);

  /// The topmost window whose frame holds the point, and the part of it.
  [[nodiscard]] std::optional<Hit> At(const PointF &point) const;

  /// The windows, the lowest first.
  [[nodiscard]] const std::vector<Window> &BottomToTop() const {
    return windows_;
  }

 private:
  [[nodiscard]] PixelRect NextPlace(int width, int height) const;

  int width_;
  int height_;
  std::vector<Window> windows_;
  std::optional<WindowKey> focus_;
  PixelRect last_placed_;
  bool placed_any_ = false;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_WINDOWS_H_
