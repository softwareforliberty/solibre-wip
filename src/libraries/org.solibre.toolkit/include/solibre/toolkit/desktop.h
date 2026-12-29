// What the desktop program does that no other app does (desktop R51, R65):
// hears of the apps and the focused app's menus, asks for apps to be
// activated, quit and picked from, raises windows, and makes the windows of
// the menu bar, the dock and the menus.
#ifndef SOLIBRE_TOOLKIT_DESKTOP_H_
#define SOLIBRE_TOOLKIT_DESKTOP_H_

// jscpd:ignore-start (each header names what it uses)
#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
#include <string>
#include <vector>

#include <solibre/toolkit/error.h>
#include <solibre/toolkit/export.h>
#include <solibre/toolkit/types.h>
#include <solibre/toolkit/widget.h>
#include <solibre/toolkit/window.h>
// jscpd:ignore-end

namespace solibre::toolkit {

class Application;
class PopUpMenuCore;

namespace detail {
class DesktopEvents;
class DesktopPort;
}  // namespace detail

/// The kinds of window only the desktop makes with a place of its own.
enum class DesktopWindowKind : std::uint8_t {
  /// The menu bar.
  kBar,
  /// The dock.
  kDock,
};

/// An item of a submenu of a menu window: a title, whether it is enabled and
/// a shortcut text; an empty title is a separator.
struct MenuWindowItem {
  /// The title, 1 to 64 bytes; empty for a separator.
  std::string title;
  /// Whether the item can be picked.
  bool enabled = true;
  /// The shortcut text shown at the right, at most 16 bytes.
  std::string shortcut;
};

/// The items of the submenu of the item of a menu window at `at`.
struct MenuWindowSubmenu {
  /// The place in the menu, from 0, of the item that becomes the submenu item.
  std::size_t at = 0;
  /// The submenu's items, at least one.
  std::vector<MenuWindowItem> items;
};

/// The desktop's calls, over an `Application`, which must outlive it. Each
/// that asks for something fails with `Error::kNotDesktop` on a connection
/// the display did not start as the desktop's (`Environment::desktop`), and
/// with `Error::kNotConnected` before `Connect`.
class SOLIBRE_TOOLKIT_EXPORT Desktop final {
 public:
  /// The desktop's calls of `application`, which is connected. At most one
  /// `Desktop` hears the desktop's messages at a time: the handlers of the
  /// last one to set them are the ones that run.
  explicit Desktop(Application &application);
  Desktop(const Desktop &) = delete;
  Desktop &operator=(const Desktop &) = delete;
  Desktop(Desktop &&) = delete;
  Desktop &operator=(Desktop &&) = delete;
  /// Takes every handler away: the messages that come after are kept again
  /// for the next handlers.
  ~Desktop();

  /// Sets what runs, on the thread of the event loop, for each app the core
  /// found: one call for each, with the count. It is first given what came
  /// before it was set, from `Connect` on: the newest of each app, in dock
  /// order.
  void OnFoundApp(std::function<void(const FoundAppInfo &)> handler);
  /// Sets what runs for each change of an app's state, first given the newest
  /// of each app that came before it was set, in dock order.
  void OnAppState(std::function<void(const AppStateInfo &)> handler);
  /// Sets what runs for each change of the focused app, with its Settings
  /// state and its further menus: one call for the whole set, first given the
  /// newest set that came before it was set.
  void OnFocusedApp(std::function<void(const FocusedAppInfo &)> handler);
  /// Sets what runs for a press outside the desktop's windows while a menu is
  /// shown. A `dismiss` that came before it was set is dropped.
  void OnDismiss(std::function<void()> handler);

  /// Asks the core to activate the app at the place in dock order, 0 to 15:
  /// `Error::kOutOfRange` for any other, and `Error::kTooManyChanges` when
  /// the turn's transaction is full.
  [[nodiscard]] std::expected<void, Error> Activate(std::size_t app);
  /// Asks the core to quit the app at the place in dock order, checked as
  /// `Activate` is.
  [[nodiscard]] std::expected<void, Error> QuitApp(std::size_t app);
  /// Asks the core to open Settings of the app at the place in dock order,
  /// checked as `Activate` is.
  [[nodiscard]] std::expected<void, Error> OpenSettings(std::size_t app);
  /// Asks the core to have the app at the place in dock order show its About
  /// window (toolkit-parts R32): the app is sent `about`, which a busy or hung
  /// app keeps one of. Checked as `Activate` is.
  [[nodiscard]] std::expected<void, Error> ShowAbout(std::size_t app);
  /// Asks the core to pick the item, 1 to 2147483647, of the app at the place
  /// in dock order: `Error::kOutOfRange` for any other item, and checked as
  /// `Activate` is.
  [[nodiscard]] std::expected<void, Error> Pick(std::size_t app,
                                                std::uint32_t item);

  /// Asks the core to raise `window`, a normal window of the desktop's own,
  /// above the other normal windows and focus it. `Error::kOutOfRange` for
  /// the window of a bar, a dock or a menu.
  [[nodiscard]] std::expected<void, Error> RaiseWindow(const Window &window);

  /// Makes the window of the bar or the dock at `at`, `size` units, with no
  /// decorations, above every other window. `Error::kTooManyDesktopWindows`
  /// for a second of its kind, `Error::kWindowTooSmall` for a side below 1,
  /// and the errors of a window's size and place; nothing is made.
  [[nodiscard]] std::expected<std::reference_wrapper<Window>, Error>
  CreateWindow(DesktopWindowKind kind, Point at, Size size);

  /// Makes a menu window below `anchor`, a widget of the bar's window, that
  /// shows the items of `menu`, a `PopUpMenu<T>`'s `Core()`, sized to them,
  /// which takes keyboard focus (toolkit-parts R27). Its picks and Escape
  /// come back as `menu`'s answer: the item's value, or none for Escape.
  /// `Error::kAnchorNotInBar` for any other widget, `Error::kOutOfRange` for a
  /// menu with no item and `Error::kTooManyDesktopWindows` for a third menu,
  /// making nothing.
  [[nodiscard]] std::expected<std::reference_wrapper<Window>, Error>
  CreateMenuWindow(const Widget &anchor, PopUpMenuCore &menu);

  /// As above, and each of `submenus` makes the item of `menu` at its `at`, a
  /// place from 0, a submenu item that opens its items in a second window the
  /// call reserves (file-tracking R29, R36). A pick in a submenu runs
  /// `on_submenu_pick` with that `at` and the place of the item in the
  /// submenu, closes the menu window and its submenu, and gives `menu` no
  /// answer. `Error::kOutOfRange` for an `at` past the menu or at a
  /// separator, a submenu with no item or an empty title; nothing is made.
  [[nodiscard]] std::expected<std::reference_wrapper<Window>, Error>
  CreateMenuWindow(
      const Widget &anchor, PopUpMenuCore &menu,
      const std::vector<MenuWindowSubmenu> &submenus,
      std::function<void(std::size_t at, std::size_t item)> on_submenu_pick);

 private:
  [[nodiscard]] std::expected<void, Error> Ready() const;
  Application *application_;
  detail::DesktopEvents *events_;
  detail::DesktopPort *requests_;
};

}  // namespace solibre::toolkit

#endif  // SOLIBRE_TOOLKIT_DESKTOP_H_
