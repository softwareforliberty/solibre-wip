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
#include "parts.h"

namespace solibre::toolkit {

ScrollView::ScrollView()
    : Widget(std::make_unique<detail::WidgetNode>(detail::Kind::kScroll,
                                                  detail::ScrollLook())) {
  NameClass("ScrollView");
}

ScrollView::~ScrollView() { LeaveParent(); }

std::expected<void, Error> ScrollView::ScrollTo(const Widget &target) {
  return Node().State().ScrollToNode(detail::Parts::Node(target).State());
}

std::expected<void, Error> ScrollView::SetAxes(ScrollAxes axes) {
  return detail::edit::SetScrollsBoth(Node().State(),
                                      axes == ScrollAxes::kBoth);
}

std::expected<void, Error> ScrollView::SetKeepsCenter(bool keeps) {
  return detail::edit::SetKeepsCenter(Node().State(), keeps);
}

std::expected<std::reference_wrapper<Widget>, Error> ScrollView::Place(
    std::unique_ptr<Widget> content) {
  detail::NodeState *old_state = content_ ? &content_->Node().State() : nullptr;
  return ReplaceContent(content_, old_state, std::move(content));
}

}  // namespace solibre::toolkit
