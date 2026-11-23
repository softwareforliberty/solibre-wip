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

std::expected<std::reference_wrapper<Widget>, Error> ScrollView::Place(
    std::unique_ptr<Widget> content) {
  detail::NodeState *old_state = content_ ? &content_->Node().State() : nullptr;
  if (const auto replaced = detail::edit::ReplaceChild(
          Node().State(), old_state, content->Node().State());
      !replaced) {
    return std::unexpected(replaced.error());
  }
  content_ = std::move(content);
  return std::ref(*content_);
}

}  // namespace solibre::toolkit
