// The shapes the core's cursor takes (R50, Cursors): the arrow, the I-beam,
// the four two-headed arrows of the resize areas and the pointing hand
// (toolkit-parts R74), as figures in logical units from the hotspot, and the
// box each takes. Pure.
#ifndef SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_CURSORS_H_
#define SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_CURSORS_H_

#include <cstdint>
#include <span>
#include <vector>

#include "drawing/geometry.h"

namespace solibre::display {

/// A cursor shape: the arrow (its hotspot is its tip), the I-beam and the
/// two-headed arrows (each centred on its hotspot): horizontal, vertical, and
/// the diagonals from top left to bottom right and from bottom left to top
/// right. The pointing hand is a hand with one finger out, its hotspot the top
/// of the fingertip.
enum class CursorShape : std::uint8_t {
  kArrow,
  kIBeam,
  kHorizontal,
  kVertical,
  kDiagonalDown,
  kDiagonalUp,
  kPointer,
};

/// The width of a cursor's border, in logical units.
inline constexpr double kCursorBorder = 1;

/// What a shape is drawn as, from its hotspot, in logical units: an outline
/// filled in `cursor.fill` and stroked in `cursor.border`, and marks, each a
/// polygon filled in `cursor.border` over it. The spans point into data that
/// lives as long as the program.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain value that the drawing reads.
struct Figure {
  std::span<const PointF> outline;
  std::span<const std::vector<PointF>> marks;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// The shape's figure.
[[nodiscard]] Figure CursorFigure(CursorShape shape);

/// The shape's bounds from its hotspot, in logical units: its outline grown
/// by the border.
[[nodiscard]] RectF CursorBox(CursorShape shape);

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_CURSORS_H_
