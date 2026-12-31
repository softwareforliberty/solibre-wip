// What a grid draws as parts (spreadsheet R13, R14, R16): its fill, the cells'
// texts, the lines between them, the selection and the headers, each a
// rectangle or a laid-out text cut to where it may show, from what `GridView`
// says is shown. Pure.
#ifndef SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_GRID_PICTURE_H_
#define SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_GRID_PICTURE_H_

#include <vector>

#include "drawing/colour.h"
#include "drawing/geometry.h"
#include "frame.h"
#include "grid_view.h"
#include "scene/text_layout.h"

namespace solibre::display {

/// The colours a grid draws in: the roles `grid.*` and the body text.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain value that one picture reads.
struct GridColours {
  Colour fill;
  Colour line;
  Colour header_fill;
  Colour header_text;
  Colour header_selected;
  Colour selection;
  Colour text;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// Where and how the parts are drawn: the grid's top left in units from the
/// window's, the device pixels in a unit, the grid's box and what clips it in
/// device pixels, and the font the texts are laid out in.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain value that one picture reads.
struct GridCanvas {
  PointF origin;
  double scale = 1;
  PixelRect box;
  PixelRect clip;
  FontId font = 0;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// A box of the grid's units in device pixels, given the grid's top left in
/// units from the window's and the pixels in a unit, each edge rounded to the
/// nearest: where the grid draws a cell, and so where its cell editor lies.
[[nodiscard]] PixelRect CellDeviceBox(const scene::GridBox &box,
                                      const PointF &origin, double scale);

/// Where a text `text_width` wide starts, in device pixels, when it ends at
/// the end text place of `box`: the cell's right padding in from its right
/// edge. The grid draws a right-aligned cell's text there, and the cell
/// editor starts its own text at the same pixel (R19).
[[nodiscard]] double EndTextX(const PixelRect &box, double text_width,
                              double scale);

/// What a grid draws: its parts, and the selection's outline apart, as it is
/// drawn over the cell editor when one lies on the selected cell (R7).
struct GridPicture {
  std::vector<GridPart> parts;
  std::vector<GridPart> outline;
};

/// The parts of the grid, back to front: its fill, the cells' texts cut to
/// the cell area and to their cells, the lines between cells, then the
/// headers over them, with the corner (R14); and the four strips of the
/// selection's outline, to draw after them and the cell editor.
[[nodiscard]] GridPicture PictureOf(const GridShown &shown,
                                    const GridColours &colours,
                                    const GridCanvas &canvas,
                                    TextLayouter &text);

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_GRID_PICTURE_H_
