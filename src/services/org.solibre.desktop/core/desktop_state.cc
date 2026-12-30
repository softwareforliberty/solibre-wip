#include "desktop_state.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "about_content.h"
#include "dock_model.h"
#include "menu_content.h"

namespace solibre::desktop {

namespace {

// The bar's first two titles are the Solibre menu and the app's own menu; the
// titles from this one on are the app's further menus.
constexpr std::size_t kFirstAppMenuTitle = 2;

}  // namespace

DesktopState::DesktopState(SystemInfo info) : info_(std::move(info)) {}

Effects DesktopState::OnFoundApp(std::size_t place, std::size_t count,
                                 App app) {
  if (count == 0 || count > kMaxApps || place >= count) {
    return {};
  }
  const std::vector<std::string> before = Titles();
  count_ = count;
  apps_.resize(count);
  apps_[place] = std::move(app);
  return CloseIfTitlesChanged(before);
}

void DesktopState::OnAppState(std::size_t place, Run run, std::size_t windows) {
  if (place < apps_.size()) {
    apps_[place].run = run;
    apps_[place].windows = windows;
  }
}

Effects DesktopState::OnFocusedApp(std::optional<std::size_t> app,
                                   bool settings, std::vector<Menu> menus) {
  const std::vector<std::string> before = Titles();
  const std::optional<std::size_t> was = FocusedApp();
  const std::optional<Menu> shown =
      open_ ? std::optional<Menu>(MenuAt(*open_)) : std::nullopt;
  focused_ = app;
  settings_ = settings;
  menus_ = std::move(menus);
  if (FocusedApp() != was) {
    return CloseOpen();
  }
  Effects effects = CloseIfTitlesChanged(before);
  if (open_ && *open_ >= kFirstAppMenuTitle && shown &&
      MenuAt(*open_) != *shown) {
    // The app changed what its open menu shows, a check mark for one: the menu
    // opens again with the new items (toolkit-polish R46). The Solibre menu and
    // the app's own stay as they are.
    effects.open_menu = open_;
  }
  return effects;
}

Effects DesktopState::OnScreen(int width, int height) {
  const bool changed = width != screen_width_ || height != screen_height_;
  screen_width_ = width;
  screen_height_ = height;
  return changed ? CloseOpen() : Effects{};
}

Effects DesktopState::OnDismiss() { return CloseOpen(); }

Effects DesktopState::Escape() { return CloseOpen(); }

void DesktopState::OnAboutClosed() { about_shown_ = false; }

bool DesktopState::HasEveryApp() const {
  if (count_ == 0 || apps_.size() != count_) {
    return false;
  }
  return std::ranges::all_of(apps_,
                             [](const App &app) { return !app.id.empty(); });
}

std::optional<std::size_t> DesktopState::FocusedApp() const {
  if (focused_ && *focused_ < apps_.size()) {
    return focused_;
  }
  return std::nullopt;
}

std::vector<std::string> DesktopState::Titles() const {
  std::vector<std::string> titles{SystemMenu().title};
  if (const std::optional<std::size_t> app = FocusedApp()) {
    titles.push_back(apps_[*app].name);
    for (const Menu &menu : menus_) {
      titles.push_back(menu.title);
    }
  }
  return titles;
}

BarModel DesktopState::Bar() const {
  return BarModel{
      .box = BarBox(screen_width_), .titles = Titles(), .open = open_};
}

Menu DesktopState::MenuAt(std::size_t title) const {
  if (title == 0) {
    return SystemMenu();
  }
  const std::optional<std::size_t> app = FocusedApp();
  if (!app) {
    return {};
  }
  if (title == 1) {
    const App &focused = apps_[*app];
    return AppMenu(focused.name, settings_, focused.run == Run::kNotResponding,
                   focused.run == Run::kStopped);
  }
  const std::size_t further = title - 2;
  return further < menus_.size() ? menus_[further] : Menu{};
}

Background DesktopState::BackgroundOf(std::size_t tile) const {
  if (focused_ == tile) {
    return Background::kActive;
  }
  return apps_[tile].run == Run::kStopped ? Background::kNone
                                          : Background::kRunning;
}

std::optional<DockModel> DesktopState::Dock() const {
  if (!HasEveryApp() || screen_width_ <= 0) {
    return std::nullopt;
  }
  DockModel dock;
  dock.box = DockBox(apps_.size(), screen_width_, screen_height_);
  for (std::size_t tile = 0; tile < apps_.size(); ++tile) {
    const App &app = apps_[tile];
    dock.tiles.push_back(Tile{.name = app.name,
                              .bundle = app.bundle,
                              .icon = app.icon,
                              .background = BackgroundOf(tile)});
  }
  return dock;
}

Effects DesktopState::CloseOpen() {
  if (!open_) {
    return {};
  }
  open_.reset();
  Effects effects;
  effects.close_menu = true;
  return effects;
}

Effects DesktopState::CloseIfTitlesChanged(
    const std::vector<std::string> &before) {
  return Titles() == before ? Effects{} : CloseOpen();
}

Effects DesktopState::PressTitle(std::size_t title) {
  if (title >= Titles().size()) {
    return {};
  }
  if (open_ == title) {
    return CloseOpen();
  }
  open_ = title;
  Effects effects;
  effects.open_menu = title;
  return effects;
}

Effects DesktopState::HoverTitle(std::size_t title) {
  return open_ && *open_ != title ? PressTitle(title) : Effects{};
}

Request DesktopState::SystemAboutRequest() {
  if (about_shown_) {
    return RaiseAbout{};
  }
  about_shown_ = true;
  return ShowAbout{SystemAbout(info_)};
}

Request DesktopState::ItemRequest(std::size_t title, std::uint32_t id) {
  if (title == 0) {
    return SystemAboutRequest();
  }
  const std::optional<std::size_t> app = FocusedApp();
  if (!app) {
    return Nothing{};
  }
  if (title >= kFirstAppMenuTitle) {
    return Pick{.app = *app, .item = id};
  }
  switch (id) {
    case kAboutItem:
      return AskAbout{*app};
    case kSettingsItem:
      return OpenSettings{*app};
    case kQuitItem:
      return QuitApp{*app};
    default:
      return Nothing{};
  }
}

Effects DesktopState::PressItem(std::size_t title, std::size_t row) {
  if (open_ != title) {
    return {};
  }
  const Menu menu = MenuAt(title);
  if (row >= menu.items.size()) {
    return {};
  }
  const Item &item = menu.items[row];
  if (item.id == kSeparatorItem || !item.enabled || item.is_submenu) {
    return {};
  }
  Effects effects = CloseOpen();
  effects.request = ItemRequest(title, item.id);
  return effects;
}

Effects DesktopState::PressSubmenuItem(std::size_t title, std::size_t row,
                                       std::size_t item) {
  if (open_ != title) {
    return {};
  }
  const Menu menu = MenuAt(title);
  if (row >= menu.items.size() || !menu.items[row].is_submenu ||
      !menu.items[row].enabled) {
    return {};
  }
  const std::vector<Item> &items = menu.items[row].submenu;
  if (item >= items.size() || items[item].id == kSeparatorItem ||
      !items[item].enabled) {
    return {};
  }
  Effects effects = CloseOpen();
  effects.request = ItemRequest(title, items[item].id);
  return effects;
}

Effects DesktopState::PressTile(std::size_t tile) {
  if (open_) {
    return CloseOpen();
  }
  Effects effects;
  if (tile < apps_.size()) {
    effects.request = Activate{tile};
  }
  return effects;
}

Effects DesktopState::PressBar() { return CloseOpen(); }

}  // namespace solibre::desktop
