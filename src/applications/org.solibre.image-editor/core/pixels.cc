#include "core/pixels.h"

#include <algorithm>

namespace solibre::imageeditor {

namespace {

bool Empty(const PixelRect &r) { return r.width <= 0 || r.height <= 0; }

}  // namespace

PixelRect Union(const PixelRect &a, const PixelRect &b) {
  if (Empty(a)) {
    return Empty(b) ? PixelRect{} : b;
  }
  if (Empty(b)) {
    return a;
  }
  const int x0 = std::min(a.x, b.x);
  const int y0 = std::min(a.y, b.y);
  const int x1 = std::max(a.x + a.width, b.x + b.width);
  const int y1 = std::max(a.y + a.height, b.y + b.height);
  return PixelRect{x0, y0, x1 - x0, y1 - y0};
}

PixelRect Intersection(const PixelRect &a, const PixelRect &b) {
  const int x0 = std::max(a.x, b.x);
  const int y0 = std::max(a.y, b.y);
  const int x1 = std::min(a.x + a.width, b.x + b.width);
  const int y1 = std::min(a.y + a.height, b.y + b.height);
  if (x1 <= x0 || y1 <= y0) {
    return PixelRect{};
  }
  return PixelRect{x0, y0, x1 - x0, y1 - y0};
}

}  // namespace solibre::imageeditor
