// What the desktop knows of the apps and its menu bar (desktop R23 to R27,
// R36 to R39): the found apps and their states, the focused app and its
// menus, the open menu and the shown About, and what a press on a title, an
// item or a tile asks for. No widget and no call: the views draw the models
// and carry out the effects. Pure.
#ifndef SOLIBRE_DESKTOP_CORE_DESKTOP_STATE_H_
#define SOLIBRE_DESKTOP_CORE_DESKTOP_STATE_H_

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "about_content.h"
#include "dock_model.h"
#include "menu_content.h"

namespace solibre::desktop {

/// Whether an app runs, as the desktop is told (`app-state`).
enum class Run : std::uint8_t { kStopped, kStarting, kRunning, kNotResponding };

/// A found app, as the core sent it, and its state.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// Plain values that the views read.
struct App {
  std::string id;
  std::string name;
  /// The app's bundle folder and the name of its icon, which is empty for
  /// none.
  std::string bundle;
  std::string icon;
  Run run = Run::kStopped;
  std::size_t windows = 0;
};

/// What a press asks the program to ask of the core or to show.
struct Nothing {};
struct Activate {
  std::size_t app = 0;
};
struct QuitApp {
  std::size_t app = 0;
};
struct OpenSettings {
  std::size_t app = 0;
};
struct Pick {
  std::size_t app = 0;
  std::uint32_t item = 0;
};
/// Shows About Solibre's window.
struct ShowAbout {
  AboutContent content;
};
/// Asks the app to show its own About window (toolkit-parts R32).
struct AskAbout {
  std::size_t app = 0;
};
/// Raises and focuses the About window shown.
struct RaiseAbout {};
using Request = std::variant<Nothing, Activate, QuitApp, OpenSettings, Pick,
                             ShowAbout, AskAbout, RaiseAbout>;

/// What the program does after the state changed.
struct Effects {
  /// Closes the open menu's window.
  bool close_menu = false;
  /// Opens the menu of this title, closing any open one first.
  std::optional<std::size_t> open_menu;
  Request request;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

class DesktopState {
 public:
  /// The most found apps the core sends (its `count`).
  static constexpr std::size_t kMaxApps = 16;

  /// The desktop, with what its System About shows.
  explicit DesktopState(SystemInfo info);

  /// The core tells of an app: its `place` among `count` found apps. A
  /// change of the bar's titles closes the open menu (R26).
  [[nodiscard]] Effects OnFoundApp(std::size_t place, std::size_t count,
                                   App app);
  /// The core tells of an app's state and window count.
  void OnAppState(std::size_t place, Run run, std::size_t windows);
  /// The core tells of the focused app, whether it handles Settings and its
  /// further menus. A change of the focused app or of the bar's titles closes
  /// the open menu (R26).
  [[nodiscard]] Effects OnFocusedApp(std::optional<std::size_t> app,
                                     bool settings, std::vector<Menu> menus);
  /// The screen is `width` by `height` units, as the core told. A new size
  /// closes the open menu, since the bar and the dock are made again (R36).
  [[nodiscard]] Effects OnScreen(int width, int height);
  /// The core asks to close the menu (`dismiss`), or Escape was pressed.
  [[nodiscard]] Effects OnDismiss();
  [[nodiscard]] Effects Escape();
  /// The shown About window was closed, by its button or by the program.
  void OnAboutClosed();

  /// Whether every found app of the count has been told, so the dock is made.
  [[nodiscard]] bool HasEveryApp() const;
  [[nodiscard]] const std::vector<App> &Apps() const { return apps_; }
  [[nodiscard]] std::optional<std::size_t> Focused() const { return focused_; }
  /// The open menu's title, or none.
  [[nodiscard]] std::optional<std::size_t> Open() const { return open_; }

  /// The bar: its window and titles, left to right, the System menu's, and
  /// with a focused app its name and its further menus' (R23).
  [[nodiscard]] BarModel Bar() const;
  /// The menu under a title, as the menu window shows it (R24, R25), or an
  /// empty one for a title there isn't.
  [[nodiscard]] Menu MenuAt(std::size_t title) const;
  /// The dock, once every found app has come and the screen is known (R37),
  /// else none.
  [[nodiscard]] std::optional<DockModel> Dock() const;

  /// A press on a title opens its menu, or closes it when it is open (R26).
  [[nodiscard]] Effects PressTitle(std::size_t title);
  /// The pointer came onto a title: opens its menu while another is open
  /// (R26).
  [[nodiscard]] Effects HoverTitle(std::size_t title);
  /// A press on a row of the open menu (R27): the menu closes and the row's
  /// request is made, unless the row is disabled or a separator.
  [[nodiscard]] Effects PressItem(std::size_t title, std::size_t row);
  /// A press on item `item` of the submenu of row `row` of the open menu
  /// (file-tracking R36): as `PressItem`, with the submenu item's request.
  [[nodiscard]] Effects PressSubmenuItem(std::size_t title, std::size_t row,
                                         std::size_t item);
  /// A press on a tile: it activates its app (R38), unless a menu is open,
  /// when it only closes it (R26).
  [[nodiscard]] Effects PressTile(std::size_t tile);
  /// A press on the bar outside its titles: only closes an open menu (R26).
  [[nodiscard]] Effects PressBar();

 private:
  /// The focused app's index, when it is one the desktop knows.
  [[nodiscard]] std::optional<std::size_t> FocusedApp() const;
  [[nodiscard]] std::vector<std::string> Titles() const;
  [[nodiscard]] Background BackgroundOf(std::size_t tile) const;
  /// Closes the open menu when it is open, as the effects of a press that
  /// only closes it.
  [[nodiscard]] Effects CloseOpen();
  /// Closes the open menu when the bar's titles are no longer `before`.
  [[nodiscard]] Effects CloseIfTitlesChanged(
      const std::vector<std::string> &before);
  /// The request of the item `id` of the menu under `title` (R25, R27).
  [[nodiscard]] Request ItemRequest(std::size_t title, std::uint32_t id);
  /// The request that shows About Solibre, or raises its window when it is
  /// shown (R39).
  [[nodiscard]] Request SystemAboutRequest();

  SystemInfo info_;
  std::vector<App> apps_;
  std::size_t count_ = 0;
  std::optional<std::size_t> focused_;
  bool settings_ = false;
  std::vector<Menu> menus_;
  std::optional<std::size_t> open_;
  int screen_width_ = 0;
  int screen_height_ = 0;
  bool about_shown_ = false;
};

}  // namespace solibre::desktop

#endif  // SOLIBRE_DESKTOP_CORE_DESKTOP_STATE_H_
