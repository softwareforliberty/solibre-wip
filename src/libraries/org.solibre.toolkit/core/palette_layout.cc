#include "core/palette_layout.h"

namespace solibre::toolkit::detail {

std::optional<std::size_t> SwatchAt(int x, int y, std::size_t count,
                                    int columns) {
  constexpr int kPitch = kSwatchSide + kSwatchGap;
  if (x < 0 || y < 0 || columns < 1) {
    return std::nullopt;
  }
  if (x % kPitch >= kSwatchSide || y % kPitch >= kSwatchSide) {
    return std::nullopt;
  }
  const int column = x / kPitch;
  if (column >= columns) {
    return std::nullopt;
  }
  const auto index = static_cast<std::size_t>(y / kPitch) *
                         static_cast<std::size_t>(columns) +
                     static_cast<std::size_t>(column);
  if (index >= count) {
    return std::nullopt;
  }
  return index;
}

GridSize GridSizeOf(std::size_t count, int columns) {
  const int cols = columns < 1 ? 1 : columns;
  const int rows = static_cast<int>(
      (count + static_cast<std::size_t>(cols) - 1) / static_cast<std::size_t>(cols));
  return {cols * kSwatchSide + (cols - 1) * kSwatchGap,
          rows * kSwatchSide + (rows > 0 ? rows - 1 : 0) * kSwatchGap};
}

}  // namespace solibre::toolkit::detail
