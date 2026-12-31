#include <solibre/toolkit/widget.h>
// jscpd:ignore-start (each file names the headers it uses)
#include <cstdint>
#include <expected>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
// jscpd:ignore-end
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/types.h>

#include "core/edits.h"
#include "core/node_state.h"
#include "core/widget_node.h"
#include "core/window_model.h"
#include "core_access.h"

namespace solibre::toolkit {

const detail::WindowModel *detail::CoreAccess::WindowOf(const Widget &widget) {
  return widget.node_->State().Window();
}

std::uint32_t detail::CoreAccess::NodeId(const Widget &widget) {
  return widget.node_->State().Id();
}

detail::NodeState &detail::CoreAccess::StateOf(const Widget &widget) {
  return widget.node_->State();
}

Widget::Widget(std::unique_ptr<detail::WidgetNode> node)
    : node_(std::move(node)) {}

Widget::~Widget() = default;

void Widget::NameClass(std::string name) {
  node_->State().SetClassName(std::move(name));
}

std::expected<void, Error> Widget::SetTooltip(
    const std::optional<std::string> &text) {
  if (text && text->empty()) {
    return std::unexpected(Error::kOutOfRange);
  }
  if (!text && !tooltip_) {
    return {};
  }
  if (const auto set = detail::edit::SetTooltip(node_->State(),
                                                text.value_or(std::string()));
      !set) {
    return set;
  }
  tooltip_ = text;
  return {};
}

const std::optional<std::string> &Widget::Tooltip() const { return tooltip_; }

std::expected<void, Error> Widget::SetFocusRing(bool on) {
  return node_->SetFocusRing(on);
}

bool Widget::HasFocusRing() const { return node_->HasFocusRing(); }

void Widget::LeaveParent() {
  detail::NodeState &state = node_->State();
  if (detail::NodeState *parent = state.Parent()) {
    parent->Release(state);
  }
}

std::expected<std::reference_wrapper<Widget>, Error> Widget::ReplaceContent(
    std::unique_ptr<Widget> &slot, detail::NodeState *old_child,
    std::unique_ptr<Widget> content) {
  if (const auto replaced = detail::edit::ReplaceChild(
          Node().State(), old_child, content->Node().State());
      !replaced) {
    return std::unexpected(replaced.error());
  }
  slot = std::move(content);
  return std::ref(*slot);
}

std::expected<void, Error> Widget::SetPosition(int x, int y) {
  return detail::edit::SetPosition(node_->State(), x, y);
}

std::expected<void, Error> Widget::SetWidth(Length width) {
  return detail::edit::SetWidth(node_->State(), width);
}

std::expected<void, Error> Widget::SetHeight(Length height) {
  return detail::edit::SetHeight(node_->State(), height);
}

std::expected<void, Error> Widget::SetMinSize(Size size) {
  return detail::edit::SetMinSize(node_->State(), size);
}

std::expected<void, Error> Widget::SetMaxSize(Length width, Length height) {
  return detail::edit::SetMaxSize(node_->State(), width, height);
}

std::expected<void, Error> Widget::SetGrow(int grow) {
  return detail::edit::SetGrow(node_->State(), grow);
}

std::expected<void, Error> Widget::SetShrink(int shrink) {
  return detail::edit::SetShrink(node_->State(), shrink);
}

std::expected<void, Error> Widget::SetAlignSelf(AlignSelf align) {
  return detail::edit::SetAlignSelf(node_->State(), align);
}

std::expected<void, Error> Widget::SetOpacity(int opacity) {
  return detail::edit::SetOpacity(node_->State(), opacity);
}

std::expected<void, Error> Widget::SetOffset(Offset x, Offset y) {
  return detail::edit::SetOffset(node_->State(), x, y);
}

std::expected<void, Error> Widget::SetTransition(Property property,
                                                 const Duration &duration,
                                                 Easing easing) {
  return detail::edit::SetTransition(node_->State(), property, duration,
                                     easing);
}

std::expected<void, Error> Widget::Animate(Property property,
                                           const Animation &animation) {
  return detail::edit::Animate(node_->State(), property, animation);
}

std::expected<void, Error> Widget::StopAnimation(Property property) {
  return detail::edit::StopAnimation(node_->State(), property);
}

std::expected<void, Error> Widget::SetEnabled(bool enabled) {
  return detail::edit::SetEnabled(node_->State(), enabled);
}

bool Widget::IsEnabled() const { return node_->State().OwnEnabled(); }

bool Widget::IsEnabledInWindow() const {
  return node_->State().EnabledInWindow();
}

std::expected<void, Error> Widget::SetLabel(std::string label) {
  return detail::edit::SetLabel(node_->NameNode(), std::move(label));
}

}  // namespace solibre::toolkit
