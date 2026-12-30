#include "desktop_views.h"

#include <cstddef>
#include <optional>
#include <tuple>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/desktop.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/types.h>
#include <solibre/toolkit/widget.h>

#include "about_view.h"
#include "bar_view.h"
#include "core/about_content.h"
#include "core/desktop_state.h"
#include "core/dock_model.h"
#include "core/menu_content.h"
#include "dock_view.h"
#include "menu_view.h"

namespace solibre::desktop {

using toolkit::Ignore;

namespace {

// The title of the focused app's menu, whose `Quit` item follows its state.
constexpr std::size_t kAppMenu = 1;

// The core's run state, as the state keeps it.
Run RunOf(toolkit::AppRunState state) {
  switch (state) {
    case toolkit::AppRunState::kStopped:
      return Run::kStopped;
    case toolkit::AppRunState::kStarting:
      return Run::kStarting;
    case toolkit::AppRunState::kRunning:
      return Run::kRunning;
    case toolkit::AppRunState::kNotResponding:
      break;
  }
  return Run::kNotResponding;
}

// The core's found app, as the state keeps it.
App AppOf(const toolkit::FoundAppInfo &found) {
  return App{.id = found.id,
             .name = found.name,
             .bundle = found.bundle,
             .icon = found.icon.value_or(""),
             .run = Run::kStopped,
             .windows = 0};
}

// The core's item of a menu of the focused app, as the state keeps it.
// NOLINTNEXTLINE(misc-no-recursion): an item holds its submenu's items
Item ItemOf(const toolkit::MenuItemInfo &item) {
  Item made{.id = item.item,
            .title = item.title.value_or(""),
            .enabled = item.enabled,
            .shortcut = item.shortcut,
            .checked = item.checked,
            .is_submenu = item.is_submenu};
  for (const toolkit::MenuItemInfo &inner : item.submenu) {
    made.submenu.push_back(ItemOf(inner));
  }
  return made;
}

// The core's menus of the focused app, as the state keeps them.
std::vector<Menu> MenusOf(const std::vector<toolkit::MenuInfo> &menus) {
  std::vector<Menu> made;
  for (const toolkit::MenuInfo &menu : menus) {
    Menu one{.title = menu.title, .items = {}};
    for (const toolkit::MenuItemInfo &item : menu.items) {
      one.items.push_back(ItemOf(item));
    }
    made.push_back(std::move(one));
  }
  return made;
}

}  // namespace

DesktopViews::DesktopViews(toolkit::Application &application,
                           toolkit::Desktop &desktop, SystemInfo info)
    : application_(&application),
      desktop_(&desktop),
      state_(std::move(info)),
      bar_(desktop,
           BarView::Presses{.title =
                                [this](std::size_t title) {
                                  Apply(state_.PressTitle(title));
                                },
                            .hover =
                                [this](std::size_t title) {
                                  Apply(state_.HoverTitle(title));
                                },
                            .bar = [this] { Apply(state_.PressBar()); }}),
      menu_(application, desktop,
            MenuView::Presses{.item =
                                  [this](std::size_t row) {
                                    if (const auto title = state_.Open()) {
                                      Apply(state_.PressItem(*title, row));
                                    }
                                  },
                              .escape = [this] { Apply(state_.Escape()); },
                              .submenu_item =
                                  [this](std::size_t row, std::size_t item) {
                                    if (const auto title = state_.Open()) {
                                      Apply(state_.PressSubmenuItem(*title, row,
                                                                    item));
                                    }
                                  }}),
      dock_(application, desktop,
            [this](std::size_t tile) { Apply(state_.PressTile(tile)); }),
      about_(application, desktop, [this] { state_.OnAboutClosed(); }) {}

bool DesktopViews::Start() {
  const toolkit::Size screen = application_->ScreenSize();
  std::ignore = state_.OnScreen(screen.width, screen.height);
  application_->OnEnvironment(
      [this](const toolkit::Environment &next) { OnScreen(next); });
  desktop_->OnFoundApp([this](const toolkit::FoundAppInfo &found) {
    Apply(state_.OnFoundApp(found.app, found.count, AppOf(found)));
    MakeDock();
  });
  desktop_->OnAppState([this](const toolkit::AppStateInfo &info) {
    state_.OnAppState(info.app, RunOf(info.state), info.windows);
    if (const auto dock = state_.Dock()) {
      dock_.Style(*dock);
    }
    // The focused app's open menu follows its state (`Force Quit`).
    if (state_.Open() == kAppMenu) {
      OpenMenu(kAppMenu);
    }
  });
  desktop_->OnFocusedApp([this](const toolkit::FocusedAppInfo &focused) {
    Apply(state_.OnFocusedApp(focused.app, focused.settings,
                              MenusOf(focused.menus)));
    bar_.SetTitles(state_.Bar().titles);
    if (const auto dock = state_.Dock()) {
      dock_.Style(*dock);
    }
  });
  desktop_->OnDismiss([this] { Apply(state_.OnDismiss()); });
  MakeBarAndDock();
  return bar_.Made();
}

void DesktopViews::Apply(const Effects &effects) {
  if (effects.close_menu) {
    menu_.Close();
  }
  if (effects.open_menu) {
    OpenMenu(*effects.open_menu);
  }
  bar_.SetOpen(state_.Open());
  Carry(effects.request);
}

// What a press asked for, carried out through the toolkit's calls and views.
void DesktopViews::Carry(const Request &request) {
  std::visit(
      [this](const auto &asked) {
        using Asked = std::decay_t<decltype(asked)>;
        if constexpr (std::is_same_v<Asked, Activate>) {
          Ignore(desktop_->Activate(asked.app));
        } else if constexpr (std::is_same_v<Asked, QuitApp>) {
          Ignore(desktop_->QuitApp(asked.app));
        } else if constexpr (std::is_same_v<Asked, OpenSettings>) {
          Ignore(desktop_->OpenSettings(asked.app));
        } else if constexpr (std::is_same_v<Asked, Pick>) {
          Ignore(desktop_->Pick(asked.app, asked.item));
        } else if constexpr (std::is_same_v<Asked, ShowAbout>) {
          if (!about_.Show(asked.content)) {
            state_.OnAboutClosed();
          }
        } else if constexpr (std::is_same_v<Asked, AskAbout>) {
          Ignore(desktop_->ShowAbout(asked.app));
        } else if constexpr (std::is_same_v<Asked, RaiseAbout>) {
          about_.Raise();
        }
      },
      request);
}

// The menu of a title, below it; when its window can't be made, the state is
// told the menu is not open.
void DesktopViews::OpenMenu(std::size_t title) {
  const toolkit::Widget *anchor = bar_.Title(title);
  if (anchor == nullptr || !menu_.Open(*anchor, state_.MenuAt(title))) {
    menu_.Close();
    std::ignore = state_.OnDismiss();
  }
}

void DesktopViews::OnScreen(const toolkit::Environment &environment) {
  Apply(state_.OnScreen(environment.screen.width, environment.screen.height));
  const std::optional<DockModel> dock = state_.Dock();
  const bool bar_stale = bar_.Made() && bar_.MadeAt() != state_.Bar().box;
  const bool dock_stale = dock_.Made() && dock && dock_.MadeAt() != dock->box;
  if (bar_stale) {
    bar_.Remove();
  }
  if (dock_stale) {
    dock_.Remove();
  }
  if (bar_stale || dock_stale) {
    Remake();
  }
}

void DesktopViews::Remake() {
  application_->Post(
      [this] { application_->Post([this] { MakeBarAndDock(); }); });
}

void DesktopViews::MakeBarAndDock() {
  if (!bar_.Made()) {
    std::ignore = bar_.Make(state_.Bar());
  }
  MakeDock();
}

void DesktopViews::MakeDock() {
  if (const auto dock = state_.Dock()) {
    std::ignore = dock_.Make(*dock);
  }
}

}  // namespace solibre::desktop
