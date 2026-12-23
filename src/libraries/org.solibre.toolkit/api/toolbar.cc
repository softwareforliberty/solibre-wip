// jscpd:ignore-start (each file names the headers it uses, as the include check
// asks)
#include <solibre/toolkit/toolbar.h>

#include <expected>
#include <memory>

#include <solibre/toolkit/error.h>
#include <solibre/toolkit/row.h>
#include <solibre/toolkit/widget.h>
// jscpd:ignore-end

#include "core/looks.h"
#include "core/node_state.h"
#include "core/widget_node.h"
#include "edge_line.h"
#include "parts.h"

namespace solibre::toolkit {

Toolbar::Toolbar()
    : Widget(std::make_unique<detail::WidgetNode>(detail::Kind::kBox,
                                                  detail::ToolbarLook())),
      row_(std::make_unique<Row>()),
      edge_(std::make_unique<detail::EdgeLine>()) {
  NameClass("Toolbar");
  [[maybe_unused]] const auto styled =
      detail::Parts::Style(*row_, detail::ToolbarRowLook());
  [[maybe_unused]] const auto joined = detail::Parts::Join(*this, *row_);
}

Toolbar::~Toolbar() { LeaveParent(); }

void Toolbar::Clear() { row_->Clear(); }

std::expected<void, Error> Toolbar::SetEdgeLine(bool on) {
  return edge_->Set(*this, on, nullptr);
}

}  // namespace solibre::toolkit
