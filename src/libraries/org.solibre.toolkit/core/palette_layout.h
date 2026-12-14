// Where a palette's swatches are (image-editor R11, Palette): a grid of
// 16 by 16 unit swatches with 2 units between. Pure.
#ifndef SOLIBRE_TOOLKIT_CORE_PALETTE_LAYOUT_H_
#define SOLIBRE_TOOLKIT_CORE_PALETTE_LAYOUT_H_

#include <cstddef>
#include <optional>

namespace solibre::toolkit::detail {

/// The side of a swatch, and the gap between two, in units.
inline constexpr int kSwatchSide = 16;
inline constexpr int kSwatchGap = 2;

/// The index of the swatch at the place (`x`, `y`) in units from the palette's
/// top left, in a grid of `columns` holding `count` swatches, or none in a
/// gap, outside the grid or past the last swatch.
[[nodiscard]] std::optional<std::size_t> SwatchAt(int x, int y,
                                                  std::size_t count,
                                                  int columns);

/// The width and the height in units of a grid of `count` swatches in
/// `columns` columns.
struct GridSize {
  int width = 0;
  int height = 0;
};
[[nodiscard]] GridSize GridSizeOf(std::size_t count, int columns);

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_CORE_PALETTE_LAYOUT_H_
