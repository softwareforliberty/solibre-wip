// Writing pixels: integer source-over blending of a straight colour, over a
// run of pixels with one coverage or a coverage for each. Pure.
#ifndef SOLIBRE_DISPLAY_DISPLAY_CORE_RENDER_RASTER_H_
#define SOLIBRE_DISPLAY_DISPLAY_CORE_RENDER_RASTER_H_

#include <cstdint>
#include <span>

#include "core/colour.h"

namespace solibre::display::raster {

/// Full coverage.
inline constexpr int kFull = 255;

/// Where each channel sits in an XRGB8888 pixel, and the bits in a byte.
inline constexpr int kRedShift = 16;
inline constexpr int kGreenShift = 8;
inline constexpr int kByteBits = 8;

/// `x / 255` rounded, for `x` from 0 to 255 * 255, by shifts.
[[nodiscard]] constexpr int Div255(int x) {
  const int biased = x + 128;
  return (biased + (biased >> kByteBits)) >> kByteBits;
}

/// A colour as an XRGB8888 pixel.
[[nodiscard]] constexpr std::uint32_t Pack(const Colour &colour) {
  return (static_cast<std::uint32_t>(colour.red) << kRedShift) |
         (static_cast<std::uint32_t>(colour.green) << kGreenShift) |
         colour.blue;
}

/// Draws `colour` over every pixel of `row` with the same `coverage` (0 to
/// 255). A run that hides what is under it, a coverage of 255 of an opaque
/// colour, is a fill, which reads no pixel.
void BlendRun(std::span<std::uint32_t> row, const Colour &colour, int coverage);

/// Draws `colour` over the pixels of `row` by their own coverage, one byte
/// each, which has as many as `row`. Runs of 255 of an opaque colour are
/// fills.
void BlendCoverage(std::span<std::uint32_t> row, const Colour &colour,
                   std::span<const std::uint8_t> coverage);

}  // namespace solibre::display::raster

#endif  // SOLIBRE_DISPLAY_DISPLAY_CORE_RENDER_RASTER_H_
