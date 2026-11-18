#include "apps.h"

#include <cstdint>
#include <optional>
#include <vector>

#include "windows.h"

namespace solibre::display {

std::optional<AppId> AppTable::Add(std::int32_t peer_pid) {
  if (apps_.size() >= kMaxApps) {
    return std::nullopt;
  }
  const AppId app = next_++;
  apps_.try_emplace(app).first->second.peer_pid = peer_pid;
  return app;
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
  if (state == nullptr) {
    return false;
  }
  state->crashes.push_back(now);
  if (state->crashes.size() > kCrashLimit) {
    state->crashes.pop_front();
  }
  return state->crashes.size() == kCrashLimit &&
         now - state->crashes.front() <= kCrashWindow;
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
    state->awaited.push_back({window, now + kRecreate});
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
        expired.push_back({app, item.window});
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
