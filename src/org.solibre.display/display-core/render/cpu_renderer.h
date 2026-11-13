// The CPU renderer: the one implementation of the renderer interface.
#ifndef SOLIBRE_DISPLAY_DISPLAY_CORE_RENDER_CPU_RENDERER_H_
#define SOLIBRE_DISPLAY_DISPLAY_CORE_RENDER_CPU_RENDERER_H_

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "core/draw_list.h"
#include "core/geometry.h"
#include "coverage.h"

namespace solibre::display {

/// What the last `Render` did, so tests can see its fast paths.
struct RenderCounts {
  /// The commands drawn, one for each rectangle of the clip they reached.
  std::size_t commands = 0;
  /// The coverage masks built for polygons.
  std::size_t masks_built = 0;
};

/// Draws a list with coverage anti-aliasing and source-over blending of
/// straight colours in sRGB values, in integers (R26, R28). For each
/// rectangle of the clip, it draws only the commands whose bounds reach it,
/// and only inside their bounds.
class CpuRenderer final : public Renderer {
 public:
  void Render(const DrawList &list, const Region &clip,
              PixelTarget &target) override;

  [[nodiscard]] RenderCounts Counts() const { return counts_; }

 private:
  /// A polygon's coverage mask, made from its points as measured from the
  /// whole pixel that holds the first.
  // NOLINTBEGIN(misc-non-private-member-variables-in-classes)
  struct CachedMask {
    std::vector<PointF> relative;
    double width = 0;
    CoverageMask mask;
    bool built = false;
  };
  // NOLINTEND(misc-non-private-member-variables-in-classes)

  void Draw(const Command &command, const PixelRect &area, PixelTarget &target);
  void DrawPolygon(std::span<const PointF> points, double width, bool outline,
                   const Colour &colour, const PixelRect &area,
                   PixelTarget &target);

  RenderCounts counts_;
  // The bounds of the list's commands, kept to reuse their storage.
  std::vector<PixelRect> bounds_;
  // The coverage of a run of edge pixels, kept to reuse its storage.
  std::vector<std::uint8_t> scratch_;
  // The masks of the last polygon filled and the last outlined, built over
  // the whole polygon, which another at a whole-pixel offset reuses.
  CachedMask fill_mask_;
  CachedMask outline_mask_;
  std::vector<PointF> relative_;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_CORE_RENDER_CPU_RENDERER_H_
