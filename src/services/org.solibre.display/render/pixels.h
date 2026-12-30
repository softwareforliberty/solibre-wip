// The conversions the renderer's drawing code shares: doubles to pixels, to
// coverage bytes, and a row of a target. Pure.
#ifndef SOLIBRE_DISPLAY_RENDER_PIXELS_H_
#define SOLIBRE_DISPLAY_RENDER_PIXELS_H_

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>

#include "drawing/draw_list.h"
#include "raster.h"

namespace solibre::display::pixels {

/// Far past any screen, so that a huge value can still be an `int`.
inline constexpr double kLimit = 1e9;

/// `value` as an `int`, held to `kLimit` either way.
[[nodiscard]] inline int ToInt(double value) {
  return static_cast<int>(std::clamp(value, -kLimit, kLimit));
}

/// A coverage from 0 to 1 as a byte from 0 to 255; one outside is held to it.
[[nodiscard]] inline int ToByte(double coverage) {
  return static_cast<int>(
      std::lround(std::clamp(coverage, 0.0, 1.0) * raster::kFull));
}

/// The overlap of the cell [cell, cell + 1) with [low, high), 0 to 1.
[[nodiscard]] inline double CellCoverage(double low, double high, int cell) {
  const double start = std::max(low, static_cast<double>(cell));
  const double end = std::min(high, static_cast<double>(cell) + 1);
  return std::clamp(end - start, 0.0, 1.0);
}

/// The row of `target` from column `x` for `count` pixels.
// The caller writes the pixels it gives, so the target is not const, though
// the span it holds would let it be.
// NOLINTNEXTLINE(misc-const-correctness)
[[nodiscard]] inline std::span<std::uint32_t> RowAt(PixelTarget &target, int y,
                                                    int x, int count) {
  const auto start =
      (static_cast<std::size_t>(y) * static_cast<std::size_t>(target.stride)) +
      static_cast<std::size_t>(x);
  return target.pixels.subspan(start, static_cast<std::size_t>(count));
}

}  // namespace solibre::display::pixels

#endif  // SOLIBRE_DISPLAY_RENDER_PIXELS_H_
