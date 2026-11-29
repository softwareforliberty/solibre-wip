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

Box BarBox(int width) { return Box{0, 0, width, kBarHeight}; }

Box DockBox(std::size_t tiles, int width, int height) {
  if (tiles == 0) {
    return Box{};
  }
  const int count = static_cast<int>(tiles);
  const int dock_width =
      kDockPadding + kTileSide * count + kTileGap * (count - 1);
  return Box{(width - dock_width) / 2, height - kDockBottomGap - kDockHeight,
             dock_width, kDockHeight};
}

}  // namespace solibre::desktop
