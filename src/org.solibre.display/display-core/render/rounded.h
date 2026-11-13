// A rounded rectangle's coverage, row by row, and drawing it: a border is the
// rectangle less the one inside it. Pure.
#ifndef SOLIBRE_DISPLAY_DISPLAY_CORE_RENDER_ROUNDED_H_
#define SOLIBRE_DISPLAY_DISPLAY_CORE_RENDER_ROUNDED_H_

#include <cstdint>
#include <optional>
#include <vector>

#include "core/colour.h"
#include "core/draw_list.h"
#include "core/geometry.h"

namespace solibre::display {

/// One pixel row of a rounded rectangle. The columns from `solid_begin` to
/// `solid_end` all have the coverage `middle`; the columns before them, from
/// `begin`, and after them, to `end`, are the edge, which has to be asked of
/// the rectangle one by one. Every other column has none.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain value that the rectangle that made it reads.
struct RoundedRow {
  int y = 0;
  int begin = 0;
  int solid_begin = 0;
  int solid_end = 0;
  int end = 0;
  int middle = 0;
  /// The pixel row's coverage by the rectangle's top and bottom, 0 to 1.
  double vertical = 0;
  /// Whether the row crosses a corner, whose arc the edge columns follow.
  bool corner = false;
  /// The pixel row's centre less the centre of the arc it crosses.
  double arc_dy = 0;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// A rectangle whose corners have one radius, which is cut to half the
/// shorter side.
class RoundedRect {
 public:
  RoundedRect(const RectF &rect, double radius);

  [[nodiscard]] double Radius() const { return radius_; }
  /// The coverage of pixel row `y`: spans, in which only the pixels that an
  /// edge or a corner's arc crosses are left to `At`.
  [[nodiscard]] RoundedRow Row(int y) const;
  /// The coverage, 0 to 255, of column `x` of `row`.
  [[nodiscard]] int At(const RoundedRow &row, int x) const;

 private:
  RectF rect_;
  double radius_;
};

/// Draws `outer` less `inner`, if there is one, in `colour` inside `area`,
/// which must lie in the target. `scratch` holds the coverage of a run of
/// edge pixels.
void DrawRounded(PixelTarget &target, const PixelRect &area,
                 const RoundedRect &outer,
                 const std::optional<RoundedRect> &inner, const Colour &colour,
                 std::vector<std::uint8_t> &scratch);

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_CORE_RENDER_ROUNDED_H_
