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
#include <ranges>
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

/// The kinds of window: a normal one, a panel window (toolkit-parts R11), the
/// desktop's three (desktop R35), and an app's pop-up menu (R25).
enum class WindowKind : std::uint8_t {
  kNormal,
  kPanel,
  kBar,
  kDock,
  kMenu,
  kPopUp
};

/// Whether a window of the kind draws a frame, a title bar and a border: a
/// normal window and a panel window do. The one predicate for it (R10).
[[nodiscard]] constexpr bool HasFrame(WindowKind kind) {
  switch (kind) {
    case WindowKind::kNormal:
    case WindowKind::kPanel:
      return true;
    case WindowKind::kBar:
    case WindowKind::kDock:
    case WindowKind::kMenu:
    case WindowKind::kPopUp:
      break;
  }
  return false;
}

/// Whether the kind is one of the layers above the apps' windows: the bar and
/// dock, and the menus and pop-ups (R13).
[[nodiscard]] constexpr bool IsDesktopLayer(WindowKind kind) {
  return !HasFrame(kind);
}

/// The title-bar buttons a window has (R10): close, minimize and zoom, as the
/// protocol's `buttons` bits give them, converted once. A window has the close
/// button alone unless told otherwise.
class TitleBarButtons {
 public:
  constexpr TitleBarButtons() = default;

  /// The buttons of the protocol's `buttons`: 1 close, 2 minimize, 4 zoom. Any
  /// other bit is no button.
  [[nodiscard]] static constexpr TitleBarButtons FromBits(std::uint8_t bits) {
    return TitleBarButtons(static_cast<std::uint8_t>(bits & kAll));
  }

  [[nodiscard]] constexpr bool HasClose() const {
    return (bits_ & kClose) != 0;
  }
  [[nodiscard]] constexpr bool HasMinimize() const {
    return (bits_ & kMinimize) != 0;
  }
  [[nodiscard]] constexpr bool HasZoom() const { return (bits_ & kZoom) != 0; }

  friend constexpr bool operator==(const TitleBarButtons &,
                                   const TitleBarButtons &) = default;

 private:
  static constexpr std::uint8_t kClose = 1;
  static constexpr std::uint8_t kMinimize = 2;
  static constexpr std::uint8_t kZoom = 4;
  static constexpr std::uint8_t kAll = kClose | kMinimize | kZoom;

  explicit constexpr TitleBarButtons(std::uint8_t bits) : bits_(bits) {}

  std::uint8_t bits_ = kClose;
};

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
  /// The window of the same app this one is kept directly above and closes
  /// with (R12), or that a pop-up belongs to (R26).
  std::optional<WindowKey> owner;
  /// The title-bar buttons it has (R10).
  TitleBarButtons buttons;
  /// A panel window of an app that is not the focused app: kept in the stack,
  /// neither drawn nor pressed (R11).
  bool hidden = false;
  /// The counted events display-core has sent the window's worker since the
  /// window was made, and the settles its app has answered since then (the
  /// record's `<input>` and `<settled>`, steadier-speed-checks R20).
  std::uint64_t input_count = 0;
  std::uint64_t settled_count = 0;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// A question about a window that something other than the window answers,
/// such as whether its worker's app is marked not responding, which `Window`
/// never copies. Empty reads as no for every window.
using WindowPredicate = std::function<bool(const Window &)>;

/// The frame of a content box: the title bar and border round it.
[[nodiscard]] PixelRect FrameOf(const PixelRect &content);

/// A window's frame: its content with its title bar and border when it has
/// a frame (`HasFrame`), and a desktop window's content alone (R35).
[[nodiscard]] PixelRect FrameOfWindow(const Window &window);

/// Whether the window draws a frame.
[[nodiscard]] inline bool HasFrame(const Window &window) {
  return HasFrame(window.kind);
}

/// What a menu window's removal reports (R26): the window keyboard focus
/// returns to, if there was one.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain value that the model reads.
struct MenuClosed {
  std::optional<WindowKey> returned;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// What placing a pop-up menu came to (R26).
enum class PopUpPlace : std::uint8_t {
  /// It is in the stack, focused.
  kPlaced,
  /// Its owner doesn't have the keyboard focus, which the worker saw it have
  /// when it opened the menu: a race, not a fault. The caller closes it.
  kClosed,
  /// A rule of the protocol is broken.
  kProtocolError
};

// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain value that the model reads.
struct PopUpPlaced {
  PopUpPlace outcome = PopUpPlace::kProtocolError;
  /// The pop-up, for `kPlaced`.
  Window *window = nullptr;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// The stack of windows, lowest first, in the layers of ADR 0024: normal
/// windows, each directly followed by the windows it owns; the focused app's
/// panel windows; the bar and dock; menus and pop-ups.
///
/// `Place`, `PlacePopUp`, `Raise`, `RaiseAll`, `Remove` and `SetFocusedApp`
/// re-order the windows, so each invalidates every `Window *` and every
/// reference into `BottomToTop()` and `Visible()`: callers hold keys, and
/// `Find` a window again.
class WindowStack {
 public:
  /// A stack for a screen of `width` by `height` logical units, drawn at
  /// `scale`, which the device-pixel limits of a resize are counted at.
  WindowStack(int width, int height, double scale = 1);

  /// Places a new window that has a frame, a normal one or a panel window, of
  /// the size, at `keep` when given and otherwise at the next place in
  /// Placement's order, with its frame below the menu bar's band (R40), above
  /// the other windows of its layer, and focuses it. A window kept above an
  /// `owner` (R12) goes in its owner's group. Nothing when `key` is a window
  /// already, `kind` has no frame, or `owner` is not `CanOwn`.
  Window *Place(const WindowKey &key, std::string title, int width, int height,
                std::optional<PixelRect> keep = std::nullopt,
                WindowKind kind = WindowKind::kNormal,
                std::optional<WindowKey> owner = std::nullopt);

  /// Whether `owner` can own the window `key`: a window the stack holds, shown,
  /// normal, of the same app, and not the window itself (R12, R14).
  [[nodiscard]] bool CanOwn(const WindowKey &owner, const WindowKey &key) const;

  /// Places a pop-up menu of an app, as `PlaceDesktop` places a `menu`: above
  /// everything, taking keyboard focus and making `owner`, which has it, the
  /// return window. The pop-up belongs to `owner`, which must be a window
  /// `CanOwn` accepts and that has the keyboard focus (R26): else `kClosed`,
  /// which the caller closes, and nothing is placed. A window of the key
  /// already, a second pop-up of the app, one with no size or larger than
  /// the screen, and an owner that isn't the app's
  /// own shown normal window are `kProtocolError`.
  [[nodiscard]] PopUpPlaced PlacePopUp(const WindowKey &key,
                                       const WindowKey &owner,
                                       const PixelRect &place);

  /// The app's pop-up menu that is open, if one is.
  [[nodiscard]] std::optional<WindowKey> PopUp() const;

  /// Makes `app` the focused app: its panel windows are shown (R11) and every
  /// other app's hidden, each in the place it has. A hidden window that had
  /// the focus, or was the return window, gives it to the focused app's
  /// topmost shown window, or to none, so callers read `Focused()` again.
  void SetFocusedApp(std::optional<AppId> app);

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

  /// Raises the window with its group (R12): the root of its owner chain and
  /// everything owned below it, to the top of the normal windows, owners
  /// before what they own. A panel window goes to the top of its layer (R13).
  /// The desktop's windows are never raised.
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

  /// Removes the window, which owned windows keep staying in place, with no
  /// owner; the focus goes to none if it had it, and a window
  /// that was the return window is no longer. The removal of the last menu
  /// window clears the return window and reports it, whether or not focus
  /// is elsewhere; any other removal reports nothing.
  std::optional<MenuClosed> Remove(const WindowKey &key);

  /// The topmost window whose frame holds the point, and the part of it.
  [[nodiscard]] std::optional<Hit> At(const PointF &point) const;

  /// Every window the stack holds, the lowest first, a hidden panel window
  /// too: its callers count, find and walk them all.
  [[nodiscard]] const std::vector<Window> &BottomToTop() const {
    return windows_;
  }

  /// The windows that are drawn and take presses, the lowest first.
  [[nodiscard]] auto Visible() const {
    return windows_ | std::views::filter(
                          [](const Window &window) { return !window.hidden; });
  }

 private:
  [[nodiscard]] PixelRect NextPlace(int width, int height) const;
  /// The one rule of the layers: puts the windows in order from what each is,
  /// its owner and the focused app, never losing or adding one, and keeps the
  /// focus and the return window off a hidden window.
  void Restack();
  /// Moves the focus and the return window off a hidden window.
  void KeepFocusOffHidden();
  /// Whether a pop-up of the size at the key is one the app may open now.
  [[nodiscard]] bool PopUpFits(const WindowKey &key,
                               const PixelRect &place) const;
  /// The window's owner chain's root and all it owns, owners first.
  [[nodiscard]] std::vector<WindowKey> GroupOf(const WindowKey &key) const;
  /// The focused app's topmost shown window, if it has one.
  [[nodiscard]] std::optional<WindowKey> TopmostOfFocusedApp() const;
  /// The menu window that gets the focus when the focused menu window `key`
  /// goes: the menu window it is a submenu of (R36); else none.
  [[nodiscard]] std::optional<WindowKey> FocusBackOf(
      const WindowKey &key) const;

  int width_;
  int height_;
  double scale_;
  std::vector<Window> windows_;
  std::optional<WindowKey> focus_;
  /// While a menu is shown: the window focus returns to when it goes.
  std::optional<WindowKey> return_;
  /// The app whose panel windows are shown.
  std::optional<AppId> focused_app_;
  PixelRect last_placed_;
  bool placed_any_ = false;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_WINDOWS_H_
