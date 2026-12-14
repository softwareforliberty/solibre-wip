// The fill bucket's fill (image-editor R30): a scanline flood fill over
// 4-connected pixels equal in all four channels. Pure.
#ifndef SOLIBRE_IMAGE_EDITOR_CORE_FLOOD_FILL_H_
#define SOLIBRE_IMAGE_EDITOR_CORE_FLOOD_FILL_H_

#include <vector>

#include "core/pixels.h"

namespace solibre::imageeditor {

/// Sets every pixel 4-connected to `seed` through pixels equal to `seed`'s,
/// itself included, to `color`, in an image `width` by `height` read through
/// `get(x, y) -> Rgba` and written through `set(x, y, color) -> bool`, which
/// is false when the pixel can't be written. Nothing happens when `color`
/// equals `seed`'s. Returns false when a `set` failed, the fill then
/// stopping.
template <typename Get, typename Set>
[[nodiscard]] bool FloodFill(int width, int height, PixelPoint seed, Rgba color,
                             Get &&get, Set &&set) {
  const Rgba target = get(seed.x, seed.y);
  if (target == color) {
    return true;
  }
  struct Span {
    int x;
    int y;
  };
  std::vector<Span> stack{{seed.x, seed.y}};
  while (!stack.empty()) {
    const Span at = stack.back();
    stack.pop_back();
    if (get(at.x, at.y) != target) {
      continue;
    }
    int left = at.x;
    while (left > 0 && get(left - 1, at.y) == target) {
      --left;
    }
    int right = at.x;
    while (right + 1 < width && get(right + 1, at.y) == target) {
      ++right;
    }
    for (int x = left; x <= right; ++x) {
      if (!set(x, at.y, color)) {
        return false;
      }
    }
    for (const int y : {at.y - 1, at.y + 1}) {
      if (y < 0 || y >= height) {
        continue;
      }
      bool inside = false;
      for (int x = left; x <= right; ++x) {
        const bool match = get(x, y) == target;
        if (match && !inside) {
          stack.push_back({x, y});
        }
        inside = match;
      }
    }
  }
  return true;
}

}  // namespace solibre::imageeditor

#endif  // SOLIBRE_IMAGE_EDITOR_CORE_FLOOD_FILL_H_
