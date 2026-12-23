#include <solibre/toolkit/column.h>

#include <memory>

#include <solibre/toolkit/container.h>

#include "core/looks.h"
#include "core/node_state.h"
#include "core/widget_node.h"

namespace solibre::toolkit {

Column::Column()
    : Container(std::make_unique<detail::WidgetNode>(
          detail::Kind::kBox, detail::BoxLook(detail::Axis::kColumn))) {
  NameClass("Column");
}

Column::~Column() = default;

}  // namespace solibre::toolkit
