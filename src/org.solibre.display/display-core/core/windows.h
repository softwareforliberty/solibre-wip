// The windows the core shows (R34, R38 to R40, Placement): their places in
// logical units, their stacking and focus, the part of one a point is over,
// and the pixels each shows. Pure.
#ifndef SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_WINDOWS_H_
#define SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_WINDOWS_H_

#include <compare>
#include <cstddef>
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

/// The kinds of window (desktop R35): a normal one, and the desktop's three.
enum class WindowKind : std::uint8_t { kNormal, kBar, kDock, kMenu };

// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain pair that is compared and keyed on.
struct WindowKey {
  AppId app = 0;
  std::uint32_t id = 0;
  auto operator<=>(const WindowKey &) const = default;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// The parts of a window's frame, as the pointer can be over them.
enum class Part { kContent, kCloseButton, kTitleBar, kBorder, kResize };

/// The edge or corner of a resizable window that its resize area names.
enum class ResizeEdge : std::uint8_t {
  kNone,
  kLeft,
  kRight,
  kTop,
  kBottom,
  kTopLeft,
  kTopRight,
  kBottomLeft,
  kBottomRight,
};

// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain pair that is returned and read.
struct Hit {
  WindowKey window;
  Part part = Part::kContent;
  /// The edge of a `kResize` part, `kNone` for any other.
  ResizeEdge edge = ResizeEdge::kNone;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// The title bar's height, and the border's width, in logical units
/// ([Decorations](spec.md#decorations)).
inline constexpr int kTitleBarHeight = 28;
inline constexpr int kFrameBorder = 1;
/// The close button: its centre from the content box's left and above its top,
/// and the side of the square that takes presses.
inline constexpr int kCloseCentreX = 16;
inline constexpr int kCloseCentreY = 14;
inline constexpr int kCloseSquare = 20;
/// The menu bar's band at the top of the screen, which no frame is placed,
/// moved or resized above (R40), and the dock's band at its bottom, which
/// Placement keeps new windows out of, whether or not a dock is shown.
inline constexpr int kMenuBarBand = 28;
inline constexpr int kDockBand = 68;
/// The least a normal window's content box's top may be: its title bar and
/// border stay below the menu bar's band.
inline constexpr int kLeastContentTop =
    kMenuBarBand + kTitleBarHeight + kFrameBorder;
/// How much of its title bar a moved window keeps on the screen.
inline constexpr int kKeptTitleBar = 32;
/// A resizable window's resize area: a band this wide outside its border,
/// whose part within `kResizeCorner` of a corner along an edge is the
/// corner's ([Decorations](spec.md#decorations)).
inline constexpr int kResizeBand = 5;
inline constexpr int kResizeCorner = 12;
/// The least a window's minimum may be, and the most a window's size is, along
/// an edge, in logical units (R47).
inline constexpr int kLeastWindowSize = 64;
inline constexpr int kMostWindowSize = 4096;
/// The device pixels a window has along an edge, and all of an app
/// connection's windows have together (R47, Limits).
inline constexpr int kMaxWindowDevicePixels = 8192;
inline constexpr std::int64_t kMaxAppDevicePixels =
    std::int64_t{64} * 1024 * 1024;

/// A window, with its content box in logical units on the screen.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain record that the model and the drawing read.
struct Window {
  WindowKey key;
  std::string title;
  PixelRect content;
  /// The least size the window may be resized to and whether it may be
  /// (R47): its app's `min-width`, `min-height` and `resizable`.
  int min_width = kLeastWindowSize;
  int min_height = kLeastWindowSize;
  bool resizable = false;
  bool unresponsive = false;
  /// The pixels it shows, and which worker's buffer they are: the lease is
  /// all it holds of them.
  std::unique_ptr<PixelLease> shown;
  WorkerId worker = 0;
  std::uint32_t buffer = 0;
  /// Normal, or one of the desktop's (R35): the desktop's have no frame.
  WindowKind kind = WindowKind::kNormal;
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

/// A window's frame: a normal window's content with its title bar and
/// border, and a desktop window's content alone, which has none (R35).
[[nodiscard]] PixelRect FrameOfWindow(const Window &window);

/// What a menu window's removal reports (R26): the window keyboard focus
/// returns to, if there was one.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain value that the model reads.
struct MenuClosed {
  std::optional<WindowKey> returned;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

class WindowStack {
 public:
  /// A stack for a screen of `width` by `height` logical units, drawn at
  /// `scale`, which the device-pixel limits of a resize are counted at.
  WindowStack(int width, int height, double scale = 1);

  /// Places a new normal window of the size, at `keep` when given and
  /// otherwise at the next place in Placement's order, with its frame below
  /// the menu bar's band (R40), above the other normal windows and below the
  /// desktop's, and focuses it. Nothing when `key` is a window already.
  Window *Place(const WindowKey &key, std::string title, int width, int height,
                std::optional<PixelRect> keep = std::nullopt);

  /// Places a window of the desktop at `place`, kept on the screen by moving
  /// it left and up, with no frame, above the normal windows: the bar and
  /// the dock below the menus, a `menu` above them, which takes keyboard
  /// focus and makes the window that had it the return window (R26), or
  /// `takes_over`, the return window of a menu this one replaces in the same
  /// sync, when none is shown. Nothing when `key` is a window already, or
  /// `kind` is `kNormal`.
  Window *PlaceDesktop(const WindowKey &key, WindowKind kind, std::string title,
                       const PixelRect &place,
                       std::optional<WindowKey> takes_over = std::nullopt);

  [[nodiscard]] Window *Find(const WindowKey &key);
  [[nodiscard]] const Window *Find(const WindowKey &key) const;

  /// Gives the window a new title (R54); false when the stack holds no such
  /// window.
  [[nodiscard]] bool SetTitle(const WindowKey &key, std::string title);

  /// Moves the normal window to the top of the normal windows. The desktop's
  /// windows are never raised.
  void Raise(const WindowKey &key);

  /// Raises each normal window of `keys` above the other normal windows,
  /// keeping the order they have in the stack (R17).
  void RaiseAll(const std::vector<WindowKey> &keys);

  /// Focuses the window, or none; the one that was focused, if the focus
  /// changed. While a menu is shown the menu keeps the focus and the target
  /// becomes the return window instead, and the old return window is what
  /// is reported.
  std::optional<WindowKey> Focus(const std::optional<WindowKey> &key);
  [[nodiscard]] std::optional<WindowKey> Focused() const { return focus_; }

  /// Whether a `menu` window is shown, and the window keyboard focus returns
  /// to when it goes (R26).
  [[nodiscard]] bool MenuShown() const;
  [[nodiscard]] std::optional<WindowKey> ReturnWindow() const {
    return return_;
  }

  /// Moves the window by the units, keeping at least `kKeptTitleBar` of its
  /// title bar on the screen.
  void MoveBy(const WindowKey &key, int dx, int dy);

  /// Resizes the resizable window from `edge`, by the pointer's motion of `dx`
  /// by `dy` since the resize began with the window at `start`, and gives its
  /// content box: between its minimum and 4,096 units along each edge, within
  /// 8,192 device pixels along each, with the windows of its app connection
  /// within 64 Mi device pixels together, and keeping 32 units of its title
  /// bar on the screen (R47). The edge or corner opposite stays where it was.
  /// A window that isn't there or isn't resizable is left as it is.
  PixelRect Resize(const WindowKey &key, ResizeEdge edge,
                   const PixelRect &start, int dx, int dy);

  /// Removes the window; the focus goes to none if it had it, and a window
  /// that was the return window is no longer. The removal of the last menu
  /// window clears the return window and reports it, whether or not focus
  /// is elsewhere; any other removal reports nothing.
  std::optional<MenuClosed> Remove(const WindowKey &key);

  /// The topmost window whose frame holds the point, and the part of it.
  [[nodiscard]] std::optional<Hit> At(const PointF &point) const;

  /// The windows, the lowest first.
  [[nodiscard]] const std::vector<Window> &BottomToTop() const {
    return windows_;
  }

 private:
  [[nodiscard]] PixelRect NextPlace(int width, int height) const;
  /// The index after the last normal window, where the desktop's begin.
  [[nodiscard]] std::size_t FirstDesktop() const;

  int width_;
  int height_;
  double scale_;
  std::vector<Window> windows_;
  std::optional<WindowKey> focus_;
  /// While a menu is shown: the window focus returns to when it goes.
  std::optional<WindowKey> return_;
  PixelRect last_placed_;
  bool placed_any_ = false;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_WINDOWS_H_
