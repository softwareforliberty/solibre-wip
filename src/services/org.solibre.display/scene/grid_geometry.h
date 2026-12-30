// The grid's geometry (spreadsheet R13, R16, Toolkit API's default look): the
// sizes of its columns, rows and headers in units, a cell's box, what a point
// is over and the column names. The worker draws and hit-tests by it, and the
// toolkit names the same sizes. Pure.
#ifndef SOLIBRE_DISPLAY_SCENE_GRID_GEOMETRY_H_
#define SOLIBRE_DISPLAY_SCENE_GRID_GEOMETRY_H_

#include <cstdint>
#include <string>

namespace solibre::display::scene {

inline constexpr double kGridColumnWidth = 100;
inline constexpr double kGridRowHeight = 24;
inline constexpr double kGridRowHeaderWidth = 48;
inline constexpr double kGridColumnHeaderHeight = 24;
/// A cell's padding, in units (R14).
inline constexpr double kGridCellPadding = 4;

/// A cell, counted from zero.
struct CellPos {
  std::uint32_t row = 0;
  std::uint32_t column = 0;
  friend bool operator==(const CellPos &, const CellPos &) = default;
};

/// A box in units, from its top left.
struct GridBox {
  double x = 0;
  double y = 0;
  double width = 0;
  double height = 0;
};

/// The cell's box from the grid's top left, the headers included and no
/// scroll taken off: cell 0, 0 starts at (48, 24).
[[nodiscard]] GridBox CellBox(CellPos cell);

/// What a point is over.
struct GridHit {
  enum class Kind : std::uint8_t { kNone, kHeader, kCell };
  Kind kind = Kind::kNone;
  /// The cell, when `kind` is `kCell`.
  CellPos cell;
};

/// What the point (`x`, `y`), in units from the grid's top left, is over,
/// when the cells are scrolled by `scroll_x` and `scroll_y`, in a grid of
/// `rows` and `columns`: a point past the grid or off its top left is over
/// none, one over a header is over the header, whatever the scroll.
[[nodiscard]] GridHit CellAt(double x, double y, double scroll_x,
                             double scroll_y, std::uint32_t rows,
                             std::uint32_t columns);

/// The name of a column: `A` to `Z`, then `AA`.
[[nodiscard]] std::string ColumnName(std::uint32_t column);

}  // namespace solibre::display::scene

#endif  // SOLIBRE_DISPLAY_SCENE_GRID_GEOMETRY_H_
