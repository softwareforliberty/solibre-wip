#include "apps_record.h"

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

#include "app_model.h"
#include "found_apps.h"

namespace solibre::display {

namespace {

// The record's word for a state, or nothing for a state it has no line for.
std::optional<std::string_view> StateText(RunState state) {
  switch (state) {
    case RunState::kStopped:
    case RunState::kPending:
      break;
    case RunState::kStarting:
      return "starting";
    case RunState::kRunning:
      return "running";
    case RunState::kNotResponding:
      return "not-responding";
  }
  return std::nullopt;
}

}  // namespace

std::string AppsRecordText(const FoundApps &apps, const AppsView &view) {
  std::string text;
  for (std::size_t each = 0; each < view.apps.size(); ++each) {
    const AppView &app = view.apps[each];
    const auto state = StateText(app.state);
    if (!state) {
      continue;
    }
    text += apps.At(each).id + ' ' + std::to_string(app.pid) + ' ' +
            std::string(*state) + (app.focused ? " 1 " : " 0 ") +
            std::to_string(app.windows) + '\n';
  }
  return text;
}

}  // namespace solibre::display
