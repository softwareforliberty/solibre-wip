#include "grid_geometry.h"

#include <cmath>
#include <cstdint>
#include <string>

namespace solibre::display::scene {

namespace {

// The letters of the alphabet.
constexpr std::uint32_t kLetters = 26;

}  // namespace

GridBox CellBox(CellPos cell) {
  return {kGridRowHeaderWidth + kGridColumnWidth * cell.column,
          kGridColumnHeaderHeight + kGridRowHeight * cell.row, kGridColumnWidth,
          kGridRowHeight};
}

GridHit CellAt(double x, double y, double scroll_x, double scroll_y,
               std::uint32_t rows, std::uint32_t columns) {
  if (x < 0 || y < 0) {
    return {};
  }
  if (x < kGridRowHeaderWidth || y < kGridColumnHeaderHeight) {
    return {GridHit::Kind::kHeader, {}};
  }
  const double column =
      std::floor((x - kGridRowHeaderWidth + scroll_x) / kGridColumnWidth);
  const double row =
      std::floor((y - kGridColumnHeaderHeight + scroll_y) / kGridRowHeight);
  if (column < 0 || row < 0 || column >= columns || row >= rows) {
    return {};
  }
  return {
      GridHit::Kind::kCell,
      {static_cast<std::uint32_t>(row), static_cast<std::uint32_t>(column)}};
}

std::string ColumnName(std::uint32_t column) {
  std::string name;
  // Bijective base 26: there is no zero digit, so each round takes one off.
  for (std::uint32_t rest = column + 1; rest > 0; rest /= kLetters) {
    rest -= 1;
    name.insert(name.begin(), static_cast<char>('A' + rest % kLetters));
  }
  return name;
}

}  // namespace solibre::display::scene
