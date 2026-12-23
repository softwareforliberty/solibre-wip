#include <solibre/toolkit/box.h>

#include <memory>

#include <solibre/toolkit/container.h>

#include "core/looks.h"
#include "core/node_state.h"
#include "core/widget_node.h"

namespace solibre::toolkit {

Box::Box()
    : Container(std::make_unique<detail::WidgetNode>(
          detail::Kind::kBox, detail::BoxLook(detail::Axis::kNone))) {
  NameClass("Box");
}

Box::~Box() = default;

}  // namespace solibre::toolkit
