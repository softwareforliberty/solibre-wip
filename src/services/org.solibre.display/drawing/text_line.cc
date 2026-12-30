#include "text_line.h"

#include <memory>
#include <optional>

#include "colour.h"
#include "draw_list.h"
#include "geometry.h"
#include "glyphs.h"

namespace solibre::display {
namespace {

constexpr double kHalf = 0.5;

}  // namespace

void DrawTextLine(DrawList &list, const GlyphRun &run, const RectF &box,
                  Align align, const Colour &colour,
                  const std::optional<PixelRect> &clip) {
  const double indent =
      align == Align::kCentre ? (box.width - run.advance) * kHalf : 0;
  const double top =
      box.y + (box.height - (run.ascender - run.descender)) * kHalf;
  list.emplace_back(
      DrawGlyphs{.run = std::make_shared<const GlyphRun>(run),
                 .origin = {.x = box.x + indent, .y = top + run.ascender},
                 .colour = colour,
                 .clip = clip});
}

}  // namespace solibre::display
