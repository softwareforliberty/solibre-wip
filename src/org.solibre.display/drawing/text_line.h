// One line of shaped text placed in a box: the one-line rule of the scene's
// text (display-core R19, scene-workers Scene nodes), which the card, the
// window titles and the text nodes all draw by. Pure.
#ifndef SOLIBRE_DISPLAY_DRAWING_TEXT_LINE_H_
#define SOLIBRE_DISPLAY_DRAWING_TEXT_LINE_H_

#include <optional>

#include "colour.h"
#include "draw_list.h"
#include "geometry.h"
#include "glyphs.h"

namespace solibre::display {

/// Where a line sits in its box, across.
enum class Align { kStart, kCentre };

/// Adds `run` to the list: its line, as high as the font's ascender less its
/// descender, is centred on the box's height with its baseline an ascender
/// below the line's top. `kStart` begins it at the box's left, `kCentre`
/// centres its advance width on the box's width. `clip`, in whole pixels, is
/// the command's own.
void DrawTextLine(DrawList &list, const GlyphRun &run, const RectF &box,
                  Align align, const Colour &colour,
                  const std::optional<PixelRect> &clip);

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DRAWING_TEXT_LINE_H_
