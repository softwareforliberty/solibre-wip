#include "core/checker.h"

namespace solibre::imageeditor {

namespace {

constexpr int kSquareUnits = 8;
constexpr std::uint8_t kLight = 0xff;
constexpr std::uint8_t kDark = 0xd0;

std::uint8_t Over(std::uint8_t c, std::uint8_t alpha, std::uint8_t under) {
  return static_cast<std::uint8_t>((c * alpha + under * (255 - alpha) + 127) /
                                   255);
}

}  // namespace

std::uint32_t Composite(int x, int y, Rgba color, Zoom zoom) {
  const int u = UnitsPerPixel(zoom);
  const bool dark = ((x * u / kSquareUnits) + (y * u / kSquareUnits)) % 2 != 0;
  const std::uint8_t under = dark ? kDark : kLight;
  const auto r = Over(color.r, color.a, under);
  const auto g = Over(color.g, color.a, under);
  const auto b = Over(color.b, color.a, under);
  return (static_cast<std::uint32_t>(r) << 16) |
         (static_cast<std::uint32_t>(g) << 8) | b;
}

std::vector<std::uint32_t> CompositeRect(const Canvas &canvas,
                                         const PixelRect &rect, Zoom zoom) {
  std::vector<std::uint32_t> out;
  out.reserve(static_cast<std::size_t>(rect.width) *
              static_cast<std::size_t>(rect.height));
  for (int y = rect.y; y < rect.y + rect.height; ++y) {
    for (int x = rect.x; x < rect.x + rect.width; ++x) {
      out.push_back(Composite(x, y, canvas.At(x, y), zoom));
    }
  }
  return out;
}

}  // namespace solibre::imageeditor
