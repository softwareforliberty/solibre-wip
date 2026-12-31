// The field the worker's tests send for a grid's cell editor, with the look the
// toolkit gives it, so a case names only the node and the text.
#ifndef TESTS_ORG_SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_CELL_EDITOR_FIELD_H_
#define TESTS_ORG_SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_CELL_EDITOR_FIELD_H_

#include <cstdint>
#include <string>

#include "placed.h"
#include "protocol/app.h"
#include "scene/grid_geometry.h"

namespace solibre::display::testing {

/// The field of window 1 for the cell editor `node`, 100 by 24 units at the
/// origin, holding `text`: the grid's fill, no border, radius or ring, no
/// padding above or below and the cell's padding at the sides.
[[nodiscard]] inline protocol::app::SetField CellEditorField(
    std::uint32_t node, const std::string &text) {
  auto field = Placed<protocol::app::SetField>(node, 0, 0, 100, 24);
  const std::string side =
      std::to_string(static_cast<int>(scene::kGridCellPadding));
  field.container.fill = "grid.fill";
  field.container.border_width = 0;
  field.container.radius = "";
  field.container.padding_left = side;
  field.container.padding_right = side;
  field.container.padding_top = "0";
  field.container.padding_bottom = "0";
  field.item.focus_ring = false;
  field.font = "font.body";
  field.colour = "text.body";
  field.text = text;
  field.max_length = 1024;
  field.item.enabled = true;
  return field;
}

}  // namespace solibre::display::testing

#endif  // TESTS_ORG_SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_CELL_EDITOR_FIELD_H_
