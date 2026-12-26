#include "grid_picture.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <memory>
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

// The selection's outline is 2 units wide, inside the cell's box.
constexpr double kSelectionUnits = 2;
// Half a device pixel, to round to the nearest.
constexpr double kHalf = 0.5;

// Draws the parts of one grid.
class Painter {
 public:
  Painter(const GridColours &colours, const GridCanvas &canvas,
          TextLayouter &text)
      : colours_(&colours), canvas_(&canvas), text_(&text) {}

  [[nodiscard]] std::vector<GridPart> Paint(const GridShown &shown) {
    parts_.clear();
    Fill(canvas_->box, colours_->fill, canvas_->clip);
    const PixelRect area = Device(shown.area);
    const PixelRect clip = Intersect(canvas_->clip, area);
    for (const GridCellShown &cell : shown.cells) {
      Cell(cell, clip);
    }
    Lines(shown, clip);
    Outline(shown.selection, clip);
    Headers(shown);
    return std::move(parts_);
  }

 private:
  [[nodiscard]] static int Round(double value) {
    return static_cast<int>(std::floor(value + kHalf));
  }

  // A box of the grid's units in device pixels, edges rounded to the nearest.
  [[nodiscard]] PixelRect Device(const GridBox &box) const {
    const double scale = canvas_->scale;
    const int left = Round((canvas_->origin.x + box.x) * scale);
    const int top = Round((canvas_->origin.y + box.y) * scale);
    const int right = Round((canvas_->origin.x + box.x + box.width) * scale);
    const int bottom = Round((canvas_->origin.y + box.y + box.height) * scale);
    return {left, top, std::max(0, right - left), std::max(0, bottom - top)};
  }

  void Fill(const PixelRect &rect, Colour colour, const PixelRect &clip) {
    if (rect.Empty() || colour.alpha == 0) {
      return;
    }
    GridPart part;
    part.rect = rect;
    part.fill = colour;
    part.clip = clip;
    parts_.push_back(std::move(part));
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
      left = box.x + box.width - pad - width;
    }
    part.origin = {left, box.y + (box.height - part.text->height) / 2};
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
      Fill({box.Right() - thick, area.y, thick, area.height}, colours_->line,
           area);
    }
    for (const GridHeaderShown &row : shown.rows) {
      const PixelRect box = Device(row.box);
      Fill({area.x, box.Bottom() - thick, area.width, thick}, colours_->line,
           area);
    }
  }

  // The selected cell's outline, in four strips, over the lines.
  void Outline(const GridBox &selection, const PixelRect &area) {
    const PixelRect box = Device(selection);
    const int thick = std::max(1, Round(kSelectionUnits * canvas_->scale));
    const Colour colour = colours_->selection;
    Fill({box.x, box.y, box.width, thick}, colour, area);
    Fill({box.x, box.Bottom() - thick, box.width, thick}, colour, area);
    Fill({box.x, box.y, thick, box.height}, colour, area);
    Fill({box.Right() - thick, box.y, thick, box.height}, colour, area);
  }

  // The headers over the cells, which scroll under them, and the corner.
  void Headers(const GridShown &shown) {
    const GridBox corner{0, 0, scene::kGridRowHeaderWidth,
                         scene::kGridColumnHeaderHeight};
    const PixelRect top = Device(
        {shown.area.x, 0, shown.area.width, scene::kGridColumnHeaderHeight});
    const PixelRect left = Device(
        {0, shown.area.y, scene::kGridRowHeaderWidth, shown.area.height});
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
    Fill(Intersect({box.Right() - thick, box.y, thick, box.height}, clip),
         colours_->line, clip);
    Fill(Intersect({box.x, box.Bottom() - thick, box.width, thick}, clip),
         colours_->line, clip);
    Text(header.text, box, false, true, colours_->header_text, clip);
  }

  const GridColours *colours_;
  const GridCanvas *canvas_;
  TextLayouter *text_;
  std::vector<GridPart> parts_;
};

}  // namespace

std::vector<GridPart> PictureOf(const GridShown &shown,
                                const GridColours &colours,
                                const GridCanvas &canvas, TextLayouter &text) {
  return Painter(colours, canvas, text).Paint(shown);
}

}  // namespace solibre::display
