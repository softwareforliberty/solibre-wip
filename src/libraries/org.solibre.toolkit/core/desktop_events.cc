#include "desktop_events.h"

#include <cstddef>
#include <functional>
#include <optional>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

#include <solibre/toolkit/types.h>

#include "protocol/app.h"
#include "scene/limits.h"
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
    to.push_back({.item = item.item,
                  .title = NoneIfEmpty(item.title),
                  .enabled = item.enabled,
                  .shortcut = item.shortcut,
                  .checked = item.checkable ? std::optional<bool>(item.checked)
                                            : std::nullopt,
                  .is_submenu = item.submenu});
  }
}

// The room the items ask of the memory: each with its strings, twice over for
// the growth of the list that takes them.
std::size_t RoomFor(std::size_t held, const std::vector<app::MenuItem> &items) {
  std::size_t bytes = 2 * (held + items.size()) * sizeof(MenuItemInfo);
  for (const app::MenuItem &item : items) {
    bytes += item.title.size() + item.shortcut.size();
  }
  return bytes;
}

}  // namespace

bool DesktopEvents::Fits(std::size_t bytes) const {
  const auto room = memory_->Allocate(bytes);
  if (!room) {
    return false;
  }
  memory_->Free(*room, bytes);
  return true;
}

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
  const FoundAppInfo info{.app = found.app,
                          .count = found.count,
                          .id = found.id,
                          .name = found.name,
                          .bundle = found.bundle,
                          .icon = NoneIfEmpty(found.icon)};
  if (!on_found_app_) {
    found_[info.app] = info;
    return;
  }
  const auto handler = on_found_app_;
  handler(info);
}

void DesktopEvents::On(const app::AppState &state) {
  const AppStateInfo info{.app = state.app,
                          .state = RunStateOf(state.state),
                          .windows = state.windows};
  if (!on_app_state_) {
    states_[info.app] = info;
    return;
  }
  const auto handler = on_app_state_;
  handler(info);
}

void DesktopEvents::On(const app::FocusedApp &focused) {
  gathering_ = FocusedAppInfo{};
  submenu_at_.clear();
  dropped_ = false;
  if (focused.app >= 0) {
    gathering_.app = static_cast<std::size_t>(focused.app);
  }
  gathering_.settings = focused.settings;
}

void DesktopEvents::On(const app::FocusedMenu &menu) {
  // At most the menus a set may have; a worker that sends more is not heard.
  if (dropped_ || gathering_.menus.size() >= display::scene::kMaxMenus ||
      !Fits(2 * (gathering_.menus.size() + 1) * sizeof(MenuInfo) +
            menu.title.size())) {
    dropped_ = true;
    return;
  }
  gathering_.menus.push_back(MenuInfo{.title = menu.title, .items = {}});
}

void DesktopEvents::On(const app::FocusedMenuItems &batch) {
  if (dropped_ || batch.target >= gathering_.menus.size()) {
    return;
  }
  MenuInfo &menu = gathering_.menus.at(batch.target);
  if (batch.list == 0) {
    if (!Fits(RoomFor(menu.items.size(), batch.items))) {
      dropped_ = true;
      return;
    }
    const std::size_t first = menu.items.size();
    AddItems(menu.items, batch.items);
    for (std::size_t each = 0; each < batch.items.size(); ++each) {
      if (batch.items.at(each).submenu) {
        submenu_at_[{batch.target, batch.items.at(each).item}] = first + each;
      }
    }
    return;
  }
  // A submenu's list, found by the item that opens it, none when no item of
  // the menu does.
  const auto holder = submenu_at_.find({batch.target, batch.list});
  if (holder == submenu_at_.end()) {
    return;
  }
  MenuItemInfo &item = menu.items.at(holder->second);
  if (!Fits(RoomFor(item.submenu.size(), batch.items))) {
    dropped_ = true;
    return;
  }
  AddItems(item.submenu, batch.items);
}

void DesktopEvents::On(const app::FocusedMenuItemsEnd & /*end*/) {}

void DesktopEvents::On(const app::FocusedMenusEnd & /*end*/) {
  FocusedAppInfo whole = std::exchange(gathering_, {});
  submenu_at_.clear();
  if (std::exchange(dropped_, false)) {
    // The set that can't be held is not shown: the last one stays.
    return;
  }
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
