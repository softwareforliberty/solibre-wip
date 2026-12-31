#include <solibre/toolkit/pointer_area.h>

#include <functional>
#include <memory>
#include <utility>

#include <solibre/toolkit/types.h>
#include <solibre/toolkit/widget.h>

#include "core/looks.h"
#include "core/node_state.h"
#include "core/widget_node.h"

namespace solibre::toolkit {

PointerArea::PointerArea()
    : Widget(std::make_unique<detail::WidgetNode>(detail::Kind::kRegion,
                                                  detail::PointerAreaLook())) {}

PointerArea::~PointerArea() { LeaveParent(); }

void PointerArea::OnPointer(std::function<void(const PointerEvent &)> handler) {
  Node().OnPointer(std::move(handler));
}

}  // namespace solibre::toolkit
