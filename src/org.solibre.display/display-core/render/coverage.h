// Coverage masks: a byte of coverage for each pixel of a rectangle, which a
// polygon's scanlines or a glyph's rasteriser make once and a draw blends
// wherever it is placed. Pure.
#ifndef SOLIBRE_DISPLAY_DISPLAY_CORE_RENDER_COVERAGE_H_
#define SOLIBRE_DISPLAY_DISPLAY_CORE_RENDER_COVERAGE_H_

#include <cstdint>
#include <span>
#include <vector>

#include "core/colour.h"
#include "core/draw_list.h"
#include "core/geometry.h"

namespace solibre::display {

/// The coverage of a polygon over the whole-pixel rectangle that holds it,
/// row by row from the top. `x` and `y` are where its top left pixel is from
/// the point the polygon was measured from.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain value.
struct CoverageMask {
  int x = 0;
  int y = 0;
  int width = 0;
  int height = 0;
  std::vector<std::uint8_t> coverage;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// The coverage of the polygon of `points` (at least three, which are
/// implicitly closed), by the area of each pixel that it covers. Where the
/// polygon is too large to hold a mask, none.
[[nodiscard]] CoverageMask FillMask(std::span<const PointF> points);

/// The coverage of the outline of `points`, closed, `width` wide and centred
/// on its edges, with round joins: the distance of each pixel's centre from
/// the nearest edge.
[[nodiscard]] CoverageMask StrokeMask(std::span<const PointF> points,
                                      double width);

/// A coverage mask, `width` by `height`, placed so that its top left pixel is
/// the target's (`x`, `y`).
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain value.
struct PlacedCoverage {
  std::span<const std::uint8_t> coverage;
  int width = 0;
  int height = 0;
  int x = 0;
  int y = 0;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// Blends `colour` over the pixels of `area`, which lies in the target, by
/// the coverage of the pixels of `mask` there. Runs of full coverage of an
/// opaque colour are solid rows.
void DrawCoverage(PixelTarget &target, const PixelRect &area,
                  const PlacedCoverage &mask, const Colour &colour);

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_CORE_RENDER_COVERAGE_H_
