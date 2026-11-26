// The shapes the core's cursor takes (R50, Cursors): the arrow, the I-beam and
// the four two-headed arrows of the resize areas, as outlines in logical
// units from the hotspot, and the box each takes. Pure.
#ifndef SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_CURSORS_H_
#define SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_CURSORS_H_

#include <cstdint>
#include <span>

#include "drawing/geometry.h"

namespace solibre::display {

/// A cursor shape: the arrow (its hotspot is its tip), the I-beam and the
/// two-headed arrows (each centred on its hotspot): horizontal, vertical, and
/// the diagonals from top left to bottom right and from bottom left to top
/// right.
enum class CursorShape : std::uint8_t {
  kArrow,
  kIBeam,
  kHorizontal,
  kVertical,
  kDiagonalDown,
  kDiagonalUp,
};

/// The width of a cursor's border, in logical units.
inline constexpr double kCursorBorder = 1;

/// The shape's outline from its hotspot, in logical units.
[[nodiscard]] std::span<const PointF> CursorOutline(CursorShape shape);

/// The shape's bounds from its hotspot, in logical units: its outline grown
/// by the border.
[[nodiscard]] RectF CursorBox(CursorShape shape);

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_CURSORS_H_
