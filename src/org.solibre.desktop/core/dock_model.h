// The places and tiles of the menu bar's and the dock's windows (desktop
// R36, R37, Menu bar, Dock): what the views build, in screen units. Pure.
#ifndef SOLIBRE_DESKTOP_CORE_DOCK_MODEL_H_
#define SOLIBRE_DESKTOP_CORE_DOCK_MODEL_H_

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace solibre::desktop {

/// A window's place and size, in screen units.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// Plain values that the views read.
struct Box {
  int x = 0;
  int y = 0;
  int width = 0;
  int height = 0;
  friend bool operator==(const Box &, const Box &) = default;
};

/// The band at the screen's top that the bar fills.
inline constexpr int kBarHeight = 28;

/// The menu bar: its window and its titles, left to right, with the open
/// menu's title.
struct BarModel {
  Box box;
  std::vector<std::string> titles;
  std::optional<std::size_t> open;
};

/// What fills a tile (R37).
enum class Background : std::uint8_t { kNone, kRunning, kActive };

/// A tile of the dock: its app's name (the tile's label), the folder and name
/// of its icon (empty names none, so the desktop's own icon is drawn) and its
/// background.
struct Tile {
  std::string name;
  std::string bundle;
  std::string icon;
  Background background = Background::kNone;
};

/// The dock: its window and its tiles in dock order.
struct DockModel {
  Box box;
  std::vector<Tile> tiles;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// The bar's window on a screen `width` wide: at (0, 0), 28 high.
[[nodiscard]] Box BarBox(int width);

/// The dock's window for `tiles` tiles on a screen `width` by `height`:
/// centred along the bottom, 4 above its edge, 64 high and `8 + 56n + 4(n - 1)`
/// wide.
[[nodiscard]] Box DockBox(std::size_t tiles, int width, int height);

}  // namespace solibre::desktop

#endif  // SOLIBRE_DESKTOP_CORE_DOCK_MODEL_H_
