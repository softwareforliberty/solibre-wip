// Which screen, connector and mode the core shows: R10's and R11's choice
// over plain values. Pure.
#ifndef SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_OUTPUT_H_
#define SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_OUTPUT_H_

#include <cstddef>
#include <optional>
#include <span>
#include <vector>

namespace solibre::display {

struct ModeInfo {
  int width = 0;
  int height = 0;
  bool preferred = false;
};

struct ConnectorInfo {
  bool connected = false;
  std::vector<ModeInfo> modes;
};

struct ScreenInfo {
  bool holds_master = false;
  std::vector<ConnectorInfo> connectors;
};

/// Indexes into the screens given, that screen's connectors and that
/// connector's modes.
struct Choice {
  std::size_t screen = 0;
  std::size_t connector = 0;
  std::size_t mode = 0;
};

/// The first screen that holds master and has a connected connector with at
/// least one mode; on it, the first such connector, and its preferred mode,
/// else its first mode.
[[nodiscard]] std::optional<Choice> ChooseScreen(
    std::span<const ScreenInfo> screens);

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_OUTPUT_H_
