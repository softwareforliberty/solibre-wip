// The pixels of a drawing by the worker, for the look tests: those of a box,
// and a theme color as one of them.
#ifndef TESTS_ORG_SOLIBRE_TOOLKIT_PIXELS_H_
#define TESTS_ORG_SOLIBRE_TOOLKIT_PIXELS_H_

#include <cstdint>
#include <vector>

#include "../../../services/org.solibre.display/tests/render/reference.h"
#include "drawing/colour.h"
#include "drawing/geometry.h"

namespace solibre::toolkit::testing {

/// The pixels of `box` in `image`, drawn at scale 1.
[[nodiscard]] inline std::vector<std::uint32_t> PixelsIn(
    const display::testing::Image &image, const display::RectF &box) {
  std::vector<std::uint32_t> pixels;
  const int bottom = static_cast<int>(box.y + box.height);
  const int right = static_cast<int>(box.x + box.width);
  for (int y = static_cast<int>(box.y); y < bottom; ++y) {
    for (int x = static_cast<int>(box.x); x < right; ++x) {
      pixels.push_back(image.At(x, y));
    }
  }
  return pixels;
}

/// The pixel `along` units from the start of `box`, halfway down it, without
/// its alpha.
[[nodiscard]] inline std::uint32_t PixelAt(const display::testing::Image &image,
                                           const display::RectF &box,
                                           double along) {
  return image.At(static_cast<int>(box.x + along),
                  static_cast<int>(box.y + (box.height / 2))) &
         0xFFFFFFU;
}

/// `color` as a pixel of an image, without its alpha.
[[nodiscard]] inline std::uint32_t PixelOf(const display::Colour &color) {
  return display::testing::Rgb(color.red, color.green, color.blue);
}

}  // namespace solibre::toolkit::testing

#endif  // TESTS_ORG_SOLIBRE_TOOLKIT_PIXELS_H_
