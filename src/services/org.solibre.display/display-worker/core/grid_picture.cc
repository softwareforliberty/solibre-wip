#include "grid_picture.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "drawing/colour.h"
#include "drawing/geometry.h"
#include "frame.h"
#include "grid_view.h"
#include "scene/grid_geometry.h"
#include "scene/text_layout.h"

namespace solibre::display {
namespace {

using scene::GridBox;
using scene::kGridCellPadding;

// The selection's outline is 2 units wide, inside the cell's box.
constexpr double kSelectionUnits = 2;
// Half a device pixel, to round to the nearest.
constexpr double kHalf = 0.5;

[[nodiscard]] int Round(double value) {
  return static_cast<int>(std::floor(value + kHalf));
}

// Draws the parts of one grid.
class Painter {
 public:
  Painter(const GridColours &colours, const GridCanvas &canvas,
          TextLayouter &text)
      : colours_(&colours), canvas_(&canvas), text_(&text) {}

  [[nodiscard]] GridPicture Paint(const GridShown &shown) {
    Fill(canvas_->box, colours_->fill, canvas_->clip);
    const PixelRect area = Device(shown.area);
    const PixelRect clip = Intersect(canvas_->clip, area);
    for (const GridCellShown &cell : shown.cells) {
      Cell(cell, clip);
    }
    Lines(shown, clip);
    Headers(shown);
    Outline(shown.selection, clip);
    return {.parts = std::move(parts_), .outline = std::move(outline_)};
  }

 private:
  // A box of the grid's units in device pixels.
  [[nodiscard]] PixelRect Device(const GridBox &box) const {
    return CellDeviceBox(box, canvas_->origin, canvas_->scale);
  }

  // A filled rectangle, unless it shows nothing.
  [[nodiscard]] static std::optional<GridPart> Strip(const PixelRect &rect,
                                                     Colour colour,
                                                     const PixelRect &clip) {
    if (rect.Empty() || colour.alpha == 0) {
      return std::nullopt;
    }
    GridPart part;
    part.rect = rect;
    part.fill = colour;
    part.clip = clip;
    return part;
  }

  void Fill(const PixelRect &rect, Colour colour, const PixelRect &clip) {
    if (auto part = Strip(rect, colour, clip)) {
      parts_.push_back(*std::move(part));
    }
  }

  // A text laid out on one line, placed in `box`: from its left padding, from
  // its right padding when `at_end`, or in the middle when `centred`, and in
  // the middle of the box's height.
  void Text(const std::string &text, const PixelRect &box, bool at_end,
            bool centred, Colour colour, const PixelRect &clip) {
    if (text.empty() || colour.alpha == 0 || clip.Empty()) {
      return;
    }
    TextSpec spec;
    spec.text = text;
    spec.font = canvas_->font;
    GridPart part;
    part.text = text_->Lay(spec, std::numeric_limits<double>::infinity());
    part.colour = colour;
    part.clip = clip;
    const double pad = kGridCellPadding * canvas_->scale;
    const double width = part.text->width;
    double left = box.x + pad;
    if (centred) {
      left = box.x + (box.width - width) / 2;
    } else if (at_end) {
      left = EndTextX(box, width, canvas_->scale);
    }
    part.origin = {.x = left,
                   .y = box.y + (box.height - part.text->height) / 2};
    parts_.push_back(std::move(part));
  }

  void Cell(const GridCellShown &cell, const PixelRect &area) {
    const PixelRect box = Device(cell.box);
    Text(cell.text, box, cell.at_end, false, colours_->text,
         Intersect(box, area));
  }

  // One line a device pixel wide at each column's and each row's far edge.
  void Lines(const GridShown &shown, const PixelRect &area) {
    const int thick = std::max(1, Round(canvas_->scale));
    for (const GridHeaderShown &column : shown.columns) {
      const PixelRect box = Device(column.box);
      Fill({.x = box.Right() - thick,
            .y = area.y,
            .width = thick,
            .height = area.height},
           colours_->line, area);
    }
    for (const GridHeaderShown &row : shown.rows) {
      const PixelRect box = Device(row.box);
      Fill({.x = area.x,
            .y = box.Bottom() - thick,
            .width = area.width,
            .height = thick},
           colours_->line, area);
    }
  }

  // The selected cell's outline, in four strips of their own: the picture's
  // outline, which is drawn over whatever lies on the cell.
  void Outline(const GridBox &selection, const PixelRect &area) {
    const PixelRect box = Device(selection);
    const int thick = std::max(1, Round(kSelectionUnits * canvas_->scale));
    const Colour colour = colours_->selection;
    const std::array<PixelRect, 4> strips{
        PixelRect{.x = box.x, .y = box.y, .width = box.width, .height = thick},
        PixelRect{.x = box.x,
                  .y = box.Bottom() - thick,
                  .width = box.width,
                  .height = thick},
        PixelRect{.x = box.x, .y = box.y, .width = thick, .height = box.height},
        PixelRect{.x = box.Right() - thick,
                  .y = box.y,
                  .width = thick,
                  .height = box.height}};
    for (const PixelRect &strip : strips) {
      if (auto part = Strip(strip, colour, area)) {
        outline_.push_back(*std::move(part));
      }
    }
  }

  // The headers over the cells, which scroll under them, and the corner.
  void Headers(const GridShown &shown) {
    const GridBox corner{.x = 0,
                         .y = 0,
                         .width = scene::kGridRowHeaderWidth,
                         .height = scene::kGridColumnHeaderHeight};
    const PixelRect top = Device({.x = shown.area.x,
                                  .y = 0,
                                  .width = shown.area.width,
                                  .height = scene::kGridColumnHeaderHeight});
    const PixelRect left = Device({.x = 0,
                                   .y = shown.area.y,
                                   .width = scene::kGridRowHeaderWidth,
                                   .height = shown.area.height});
    for (const GridHeaderShown &column : shown.columns) {
      Header(column, top);
    }
    for (const GridHeaderShown &row : shown.rows) {
      Header(row, left);
    }
    Fill(Device(corner), colours_->header_fill, canvas_->clip);
  }

  void Header(const GridHeaderShown &header, const PixelRect &strip) {
    const PixelRect box = Device(header.box);
    const PixelRect clip = Intersect(Intersect(box, strip), canvas_->clip);
    Fill(clip,
         header.selected ? colours_->header_selected : colours_->header_fill,
         clip);
    const int thick = std::max(1, Round(canvas_->scale));
    Fill(Intersect({.x = box.Right() - thick,
                    .y = box.y,
                    .width = thick,
                    .height = box.height},
                   clip),
         colours_->line, clip);
    Fill(Intersect({.x = box.x,
                    .y = box.Bottom() - thick,
                    .width = box.width,
                    .height = thick},
                   clip),
         colours_->line, clip);
    Text(header.text, box, false, true, colours_->header_text, clip);
  }

  const GridColours *colours_;
  const GridCanvas *canvas_;
  TextLayouter *text_;
  std::vector<GridPart> parts_;
  std::vector<GridPart> outline_;
};

}  // namespace

PixelRect CellDeviceBox(const GridBox &box, const PointF &origin,
                        double scale) {
  const int left = Round((origin.x + box.x) * scale);
  const int top = Round((origin.y + box.y) * scale);
  const int right = Round((origin.x + box.x + box.width) * scale);
  const int bottom = Round((origin.y + box.y + box.height) * scale);
  return FromEdges(left, top, right, bottom);
}

double EndTextX(const PixelRect &box, double text_width, double scale) {
  return box.x + box.width - kGridCellPadding * scale - text_width;
}

GridPicture PictureOf(const GridShown &shown, const GridColours &colours,
                      const GridCanvas &canvas, TextLayouter &text) {
  return Painter(colours, canvas, text).Paint(shown);
}

}  // namespace solibre::display
