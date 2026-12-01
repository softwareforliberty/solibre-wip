#include <solibre/toolkit/button.h>

#include <algorithm>
#include <cstdint>
#include <expected>
#include <functional>
#include <memory>
#include <string>
#include <utility>

#include <solibre/toolkit/error.h>
#include <solibre/toolkit/label.h>
#include <solibre/toolkit/types.h>
#include <solibre/toolkit/widget.h>

#include "core/edits.h"
#include "core/looks.h"
#include "core/node_state.h"
#include "core/widget_node.h"

namespace solibre::toolkit {

// The button holds its text as a label of its own, which the library alone
// restyles; a node that is in no window takes the child without a rule to
// break.
Button::Button(const std::string &text)
    : Widget(std::make_unique<detail::WidgetNode>(detail::Kind::kButton,
                                                  detail::ButtonLook(text))),
      text_(std::make_unique<Label>(text)) {
  [[maybe_unused]] const auto styled = detail::edit::Restyle(
      text_->Node().State(), detail::ButtonTextLook(text));
  [[maybe_unused]] const auto joined =
      Node().State().Adopt(text_->Node().State());
}

Button::~Button() { LeaveParent(); }

std::expected<void, Error> Button::SetText(std::string text) {
  const std::string previous = text_->Text();
  // The button's label first: it cannot be refused for the text's length, so
  // when the text is, the label goes back.
  if (const auto labelled = detail::edit::SetButtonLabel(Node().State(), text);
      !labelled) {
    return labelled;
  }
  if (const auto set = text_->SetText(std::move(text)); !set) {
    [[maybe_unused]] const auto restored =
        detail::edit::SetButtonLabel(Node().State(), previous);
    return set;
  }
  if (!content_) {
    return {};
  }
  // The text takes the content's place again.
  if (const auto replaced = detail::edit::ReplaceChild(
          Node().State(), &content_->Node().State(), text_->Node().State());
      !replaced) {
    [[maybe_unused]] const auto restored = text_->SetText(previous);
    [[maybe_unused]] const auto relabelled =
        detail::edit::SetButtonLabel(Node().State(), previous);
    return replaced;
  }
  content_.reset();
  return {};
}

std::expected<void, Error> Button::SetEnabled(bool enabled) {
  return detail::edit::SetEnabled(Node().State(), enabled);
}

void Button::OnClicked(std::function<void()> handler) {
  Node().OnClicked(std::move(handler));
}

void Button::OnClicked(std::function<void(std::uint32_t)> handler) {
  Node().OnClicked(std::move(handler));
}

std::expected<void, Error> Button::OnHovered(
    std::function<void(bool)> handler) {
  const bool wanted = static_cast<bool>(handler);
  Node().OnHovered(std::move(handler));
  return detail::edit::SetHoverEvents(Node().State(), wanted);
}

std::expected<void, Error> Button::SetFill(const std::string &colour) {
  return detail::edit::SetFill(Node().State(), colour);
}

std::expected<void, Error> Button::SetRadius(const Metric &radius) {
  return detail::edit::SetRadius(Node().State(), radius);
}

std::expected<void, Error> Button::SetPadding(const Metric &top,
                                              const Metric &right,
                                              const Metric &bottom,
                                              const Metric &left) {
  return detail::edit::SetPadding(Node().State(), top, right, bottom, left);
}

std::expected<std::reference_wrapper<Widget>, Error> Button::Place(
    std::unique_ptr<Widget> content) {
  // A control anywhere in the content breaks the rule, however deep (desktop
  // R67); the scene's own rule is only for a control directly under a button.
  const auto is_control = [](const detail::NodeState *node) {
    const detail::Kind kind = node->NodeKind();
    return kind == detail::Kind::kButton || kind == detail::Kind::kField ||
           kind == detail::Kind::kList;
  };
  if (std::ranges::any_of(content->Node().State().Subtree(), is_control)) {
    return std::unexpected(Error::kControlUnderButton);
  }
  // The text, or the content that has taken its place, goes when the new
  // content joins; a refusal leaves it where it is.
  detail::NodeState *old_state =
      content_ ? &content_->Node().State() : &text_->Node().State();
  if (const auto replaced = detail::edit::ReplaceChild(
          Node().State(), old_state, content->Node().State());
      !replaced) {
    return std::unexpected(replaced.error());
  }
  content_ = std::move(content);
  return std::ref(*content_);
}

}  // namespace solibre::toolkit
