#include "desktop_feed.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>
#include <variant>
#include <vector>

#include "app_model.h"
#include "found_apps.h"
#include "scene/menus.h"

namespace solibre::display {

namespace {

// What the desktop is told of a state: a pending start is a start.
RunState Told(RunState state) {
  return state == RunState::kPending ? RunState::kStarting : state;
}

}  // namespace

std::vector<DesktopMessage> FocusedSet(const FocusedView &view) {
  std::vector<DesktopMessage> set;
  set.emplace_back(
      DesktopFocusedApp{view.app ? static_cast<std::int32_t>(*view.app) : -1,
                        view.menus.Settings()});
  const std::vector<scene::MenuSpec> &menus = view.menus.Menus();
  for (std::size_t each = 0; each < menus.size(); ++each) {
    set.emplace_back(
        DesktopFocusedMenu{static_cast<std::uint32_t>(each), menus[each]});
  }
  set.emplace_back(DesktopFocusedMenusEnd{});
  return set;
}

std::vector<DesktopMessage> DesktopFeed::Changes(const FoundApps &apps,
                                                 const AppsView &view) {
  std::vector<DesktopMessage> changes;
  const auto count = static_cast<std::uint32_t>(apps.Size());
  for (std::size_t each = 0; each < apps.Size(); ++each) {
    if (each >= found_.size() || !found_[each]) {
      const FoundApp &app = apps.At(each);
      changes.emplace_back(DesktopFoundApp{static_cast<std::uint32_t>(each),
                                           count, app.id, app.name, app.path,
                                           app.icon});
    }
  }
  for (std::size_t each = 0; each < view.apps.size(); ++each) {
    const DesktopAppState now{
        static_cast<std::uint32_t>(each), Told(view.apps[each].state),
        static_cast<std::uint32_t>(view.apps[each].windows)};
    if (each >= told_.size() || told_[each] != now) {
      changes.emplace_back(now);
    }
  }
  if (!focused_ || *focused_ != view.focused) {
    proposed_ = view.focused;
    for (DesktopMessage &message : FocusedSet(view.focused)) {
      changes.push_back(std::move(message));
    }
  }
  return changes;
}

void DesktopFeed::Taken(const DesktopMessage &message) {
  if (const auto *found = std::get_if<DesktopFoundApp>(&message)) {
    if (found_.size() <= found->app) {
      found_.resize(found->app + 1);
    }
    found_[found->app] = true;
  } else if (const auto *state = std::get_if<DesktopAppState>(&message)) {
    if (told_.size() <= state->app) {
      told_.resize(state->app + 1);
    }
    told_[state->app] = *state;
  } else if (std::holds_alternative<DesktopFocusedApp>(message)) {
    in_set_ = true;
  } else if (std::holds_alternative<DesktopFocusedMenusEnd>(message)) {
    if (in_set_) {
      focused_ = proposed_;
    }
    in_set_ = false;
  }
}

void DesktopFeed::Reset() {
  found_.clear();
  told_.clear();
  focused_.reset();
  in_set_ = false;
}

}  // namespace solibre::display
