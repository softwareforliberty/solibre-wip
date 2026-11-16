#include "raster.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>

#include "drawing/colour.h"

namespace solibre::display::raster {
namespace {

constexpr std::uint32_t kChannel = 0xFFU;

int Channel(std::uint32_t pixel, int shift) {
  return static_cast<int>((pixel >> shift) & kChannel);
}

// One channel: the colour's by `alpha` and what is under it by the rest.
std::uint32_t Mix(int source, std::uint32_t pixel, int shift, int alpha) {
  return static_cast<std::uint32_t>(
      Div255((source * alpha) + (Channel(pixel, shift) * (kFull - alpha))));
}

std::uint32_t BlendPixel(const Colour &colour, std::uint32_t pixel, int alpha) {
  return (Mix(colour.red, pixel, kRedShift, alpha) << kRedShift) |
         (Mix(colour.green, pixel, kGreenShift, alpha) << kGreenShift) |
         Mix(colour.blue, pixel, 0, alpha);
}

// The alpha of a colour over a pixel covered by `coverage`.
int AlphaOf(const Colour &colour, int coverage) {
  return Div255(coverage * colour.alpha);
}

}  // namespace

void BlendRun(std::span<std::uint32_t> row, const Colour &colour,
              int coverage) {
  const int alpha = AlphaOf(colour, coverage);
  if (alpha == 0) {
    return;
  }
  if (alpha == kFull) {
    std::ranges::fill(row, Pack(colour));
    return;
  }
  for (std::uint32_t &pixel : row) {
    pixel = BlendPixel(colour, pixel, alpha);
  }
}

void BlendCoverage(std::span<std::uint32_t> row, const Colour &colour,
                   std::span<const std::uint8_t> coverage) {
  const bool opaque = colour.alpha == kOpaque;
  std::size_t at = 0;
  while (at < row.size()) {
    if (opaque && coverage[at] == kFull) {
      std::size_t end = at + 1;
      while (end < row.size() && coverage[end] == kFull) {
        ++end;
      }
      std::ranges::fill(row.subspan(at, end - at), Pack(colour));
      at = end;
      continue;
    }
    const int alpha = AlphaOf(colour, coverage[at]);
    if (alpha != 0) {
      row[at] = BlendPixel(colour, row[at], alpha);
    }
    ++at;
  }
}

}  // namespace solibre::display::raster
