#include "output.h"

#include <algorithm>
#include <cstddef>
#include <optional>
#include <span>

namespace solibre::display {
namespace {

bool IsUsable(const ConnectorInfo &connector) {
  return connector.connected && !connector.modes.empty();
}

std::size_t PreferredMode(const ConnectorInfo &connector) {
  const auto preferred = std::ranges::find_if(
      connector.modes, [](const ModeInfo &mode) { return mode.preferred; });
  return preferred == connector.modes.end()
             ? 0
             : static_cast<std::size_t>(preferred - connector.modes.begin());
}

}  // namespace

std::optional<Choice> ChooseScreen(std::span<const ScreenInfo> screens) {
  for (std::size_t screen = 0; screen < screens.size(); ++screen) {
    if (!screens[screen].holds_master) {
      continue;
    }
    const auto &connectors = screens[screen].connectors;
    const auto usable = std::ranges::find_if(connectors, IsUsable);
    if (usable != connectors.end()) {
      return Choice{
          .screen = screen,
          .connector = static_cast<std::size_t>(usable - connectors.begin()),
          .mode = PreferredMode(*usable)};
    }
  }
  return std::nullopt;
}

}  // namespace solibre::display
