#include "dock_model.h"

#include <cstddef>

namespace solibre::desktop {

namespace {

// The dock's height, its gap above the screen's bottom edge, the tiles' side,
// the gap between tiles and the padding with the border round them, all in
// screen units (Dock).
constexpr int kDockHeight = 64;
constexpr int kDockBottomGap = 4;
constexpr int kTileSide = 56;
constexpr int kTileGap = 4;
constexpr int kDockPadding = 8;

}  // namespace

Box BarBox(int width) {
  return Box{.x = 0, .y = 0, .width = width, .height = kBarHeight};
}

Box DockBox(std::size_t tiles, int width, int height) {
  if (tiles == 0) {
    return Box{};
  }
  const int count = static_cast<int>(tiles);
  const int dock_width =
      kDockPadding + kTileSide * count + kTileGap * (count - 1);
  return Box{.x = (width - dock_width) / 2,
             .y = height - kDockBottomGap - kDockHeight,
             .width = dock_width,
             .height = kDockHeight};
}

}  // namespace solibre::desktop
