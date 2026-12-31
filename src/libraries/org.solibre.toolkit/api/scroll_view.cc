#include <solibre/toolkit/scroll_view.h>

#include <expected>
#include <functional>
#include <memory>
#include <utility>

#include <solibre/toolkit/error.h>
#include <solibre/toolkit/widget.h>

#include "core/edits.h"
#include "core/looks.h"
#include "core/node_state.h"
#include "core/widget_node.h"

namespace solibre::toolkit {

ScrollView::ScrollView()
    : Widget(std::make_unique<detail::WidgetNode>(detail::Kind::kScroll,
                                                  detail::ScrollLook())) {}

ScrollView::~ScrollView() { LeaveParent(); }

std::expected<void, Error> ScrollView::SetKeepsCenter(bool keeps) {
  return detail::edit::SetKeepCenter(Node().State(), keeps);
}

std::expected<std::reference_wrapper<Widget>, Error> ScrollView::Place(
    std::unique_ptr<Widget> content) {
  detail::NodeState *old_state = content_ ? &content_->Node().State() : nullptr;
  return ReplaceContent(content_, old_state, std::move(content));
}

}  // namespace solibre::toolkit
