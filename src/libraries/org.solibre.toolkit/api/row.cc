#include <solibre/toolkit/row.h>

#include <memory>

#include <solibre/toolkit/container.h>

#include "core/looks.h"
#include "core/node_state.h"
#include "core/widget_node.h"

namespace solibre::toolkit {

Row::Row()
    : Container(std::make_unique<detail::WidgetNode>(
          detail::Kind::kBox, detail::BoxLook(detail::Axis::kRow))) {
  NameClass("Row");
}

Row::~Row() = default;

}  // namespace solibre::toolkit
