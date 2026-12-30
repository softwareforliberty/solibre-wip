#include "apps.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "focus_rules.h"
#include "windows.h"

namespace solibre::display {

std::optional<AppId> AppTable::Add(std::int32_t peer_pid, Connection kind,
                                   std::size_t index) {
  const auto count = [this](auto matches) {
    return static_cast<std::size_t>(std::ranges::count_if(
        apps_,
        [&matches](const auto &entry) { return matches(entry.second.kind); }));
  };
  const bool full =
      kind != Connection::kDesktop && count([](Connection each) {
                                        return each != Connection::kDesktop;
                                      }) >= kMaxApps;
  const bool too_many_unidentified = kind == Connection::kUnidentified &&
                                     count([](Connection each) {
                                       return each == Connection::kUnidentified;
                                     }) >= kMaxUnidentified;
  if (full || too_many_unidentified) {
    return std::nullopt;
  }
  const AppId app = next_++;
  AppState &state = apps_.try_emplace(app).first->second;
  state.peer_pid = peer_pid;
  state.kind = kind;
  state.index = index;
  return app;
}

std::optional<AppId> AppTable::FoundApp(std::size_t index) const {
  for (const auto &[app, state] : apps_) {
    if (state.kind == Connection::kFoundApp && state.index == index) {
      return app;
    }
  }
  return std::nullopt;
}

std::optional<AppId> AppTable::Desktop() const {
  for (const auto &[app, state] : apps_) {
    if (state.kind == Connection::kDesktop) {
      return app;
    }
  }
  return std::nullopt;
}

AppState *AppTable::Find(AppId app) {
  const auto found = apps_.find(app);
  return found == apps_.end() ? nullptr : &found->second;
}

const AppState *AppTable::Find(AppId app) const {
  const auto found = apps_.find(app);
  return found == apps_.end() ? nullptr : &found->second;
}

std::uint32_t AppTable::NextSession(AppId app) {
  AppState *state = Find(app);
  return state == nullptr ? 0 : state->sessions++;
}

bool AppTable::RecordCrash(AppId app, Millis now) {
  AppState *state = Find(app);
  return state != nullptr && state->crashes.Record(now);
}

void AppTable::AwaitWindows(AppId app,
                            const std::vector<std::uint32_t> &windows,
                            Millis now) {
  AppState *state = Find(app);
  if (state == nullptr) {
    return;
  }
  state->awaited.clear();
  for (const std::uint32_t window : windows) {
    state->awaited.push_back({.window = window, .deadline = now + kRecreate});
  }
}

void AppTable::Recreated(AppId app, std::uint32_t window) {
  if (AppState *state = Find(app)) {
    std::erase_if(state->awaited,
                  [&](const Awaited &item) { return item.window == window; });
  }
}

std::vector<AppTable::Expired> AppTable::TakeExpired(Millis now) {
  std::vector<Expired> expired;
  for (auto &[app, state] : apps_) {
    for (const Awaited &item : state.awaited) {
      if (item.deadline <= now) {
        expired.push_back({.app = app, .window = item.window});
      }
    }
    std::erase_if(state.awaited,
                  [&](const Awaited &item) { return item.deadline <= now; });
  }
  return expired;
}

std::optional<AppTable::Millis> AppTable::NextDeadline() const {
  std::optional<Millis> earliest;
  for (const auto &[app, state] : apps_) {
    for (const Awaited &item : state.awaited) {
      if (!earliest || item.deadline < *earliest) {
        earliest = item.deadline;
      }
    }
  }
  return earliest;
}

}  // namespace solibre::display
