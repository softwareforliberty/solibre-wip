#include "desktop_events.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

#include <solibre/toolkit/types.h>

#include "protocol/app.h"
#include "values.h"

namespace solibre::toolkit::detail {
namespace {

namespace app = display::protocol::app;

AppRunState RunStateOf(app::RunState state) {
  switch (state) {
    case app::RunState::kStopped:
      return AppRunState::kStopped;
    case app::RunState::kStarting:
      return AppRunState::kStarting;
    case app::RunState::kRunning:
      return AppRunState::kRunning;
    case app::RunState::kNotResponding:
      break;
  }
  return AppRunState::kNotResponding;
}

// Gives each kept value to `handler`, in the order of its key, and keeps none.
// A copy of the handler is called, as it may set another in its place.
template <typename Handler, typename Kept>
void GiveKept(const Handler &handler, Kept &kept) {
  if (!handler) {
    return;
  }
  const Handler copy = handler;
  for (const auto &entry : std::exchange(kept, {})) {
    copy(entry.second);
  }
}

// Adds the items to the end of the menu's.
void AddItems(std::vector<MenuItemInfo> &to,
              const std::vector<app::MenuItem> &items) {
  for (const app::MenuItem &item : items) {
    to.push_back(
        {item.item, NoneIfEmpty(item.title), item.enabled, item.shortcut,
         item.checkable ? std::optional<bool>(item.checked) : std::nullopt,
         item.submenu});
  }
}

// The items of the submenu item `holder` of the menu, which are `items`; none
// are added when no item of the menu opens a submenu with that id.
void AddSubmenuItems(MenuInfo &menu, std::uint32_t holder,
                     const std::vector<app::MenuItem> &items) {
  const auto found =
      std::ranges::find_if(menu.items, [holder](const MenuItemInfo &item) {
        return item.is_submenu && item.item == holder;
      });
  if (found != menu.items.end()) {
    AddItems(found->submenu, items);
  }
}

}  // namespace

void DesktopEvents::OnFoundApp(
    std::function<void(const FoundAppInfo &)> handler) {
  on_found_app_ = std::move(handler);
  GiveKept(on_found_app_, found_);
}

void DesktopEvents::OnAppState(
    std::function<void(const AppStateInfo &)> handler) {
  on_app_state_ = std::move(handler);
  GiveKept(on_app_state_, states_);
}

void DesktopEvents::OnFocusedApp(
    std::function<void(const FocusedAppInfo &)> handler) {
  on_focused_app_ = std::move(handler);
  if (!on_focused_app_ || !focused_) {
    return;
  }
  const auto copy = on_focused_app_;
  const FocusedAppInfo waiting = std::move(*focused_);
  focused_.reset();
  copy(waiting);
}

void DesktopEvents::OnDismiss(std::function<void()> handler) {
  on_dismiss_ = std::move(handler);
}

void DesktopEvents::Clear() {
  on_found_app_ = nullptr;
  on_app_state_ = nullptr;
  on_focused_app_ = nullptr;
  on_dismiss_ = nullptr;
}

bool DesktopEvents::Handle(const app::FromWorker &message) {
  return std::visit(
      [this]<typename One>(const One &one) {
        if constexpr (std::is_same_v<One, app::FoundApp> ||
                      std::is_same_v<One, app::AppState> ||
                      std::is_same_v<One, app::FocusedApp> ||
                      std::is_same_v<One, app::FocusedMenu> ||
                      std::is_same_v<One, app::FocusedMenuItems> ||
                      std::is_same_v<One, app::FocusedMenuItemsEnd> ||
                      std::is_same_v<One, app::FocusedMenusEnd> ||
                      std::is_same_v<One, app::Dismiss>) {
          On(one);
          return true;
        } else {
          return false;
        }
      },
      message);
}

void DesktopEvents::On(const app::FoundApp &found) {
  const FoundAppInfo info{found.app,  found.count,  found.id,
                          found.name, found.bundle, NoneIfEmpty(found.icon)};
  if (!on_found_app_) {
    found_[info.app] = info;
    return;
  }
  const auto handler = on_found_app_;
  handler(info);
}

void DesktopEvents::On(const app::AppState &state) {
  const AppStateInfo info{state.app, RunStateOf(state.state), state.windows};
  if (!on_app_state_) {
    states_[info.app] = info;
    return;
  }
  const auto handler = on_app_state_;
  handler(info);
}

void DesktopEvents::On(const app::FocusedApp &focused) {
  gathering_ = FocusedAppInfo{};
  if (focused.app >= 0) {
    gathering_.app = static_cast<std::size_t>(focused.app);
  }
  gathering_.settings = focused.settings;
}

void DesktopEvents::On(const app::FocusedMenu &menu) {
  MenuInfo info{menu.title, {}};
  AddItems(info.items, menu.items);
  gathering_.menus.push_back(std::move(info));
}

void DesktopEvents::On(const app::FocusedMenuItems &batch) {
  if (batch.target >= gathering_.menus.size()) {
    return;
  }
  MenuInfo &menu = gathering_.menus.at(batch.target);
  if (batch.list == 0) {
    AddItems(menu.items, batch.items);
  } else {
    AddSubmenuItems(menu, batch.list, batch.items);
  }
}

void DesktopEvents::On(const app::FocusedMenuItemsEnd & /*end*/) {}

void DesktopEvents::On(const app::FocusedMenusEnd & /*end*/) {
  FocusedAppInfo whole = std::exchange(gathering_, {});
  if (!on_focused_app_) {
    focused_ = std::move(whole);
    return;
  }
  const auto handler = on_focused_app_;
  handler(whole);
}

void DesktopEvents::On(const app::Dismiss & /*dismiss*/) {
  if (!on_dismiss_) {
    return;
  }
  const auto handler = on_dismiss_;
  handler();
}

}  // namespace solibre::toolkit::detail
