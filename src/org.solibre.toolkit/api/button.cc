#include <solibre/toolkit/button.h>

#include <expected>
#include <functional>
#include <memory>
#include <string>
#include <utility>

#include <solibre/toolkit/error.h>
#include <solibre/toolkit/label.h>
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
  return {};
}

std::expected<void, Error> Button::SetEnabled(bool enabled) {
  return detail::edit::SetEnabled(Node().State(), enabled);
}

void Button::OnClicked(std::function<void()> handler) {
  Node().OnClicked(std::move(handler));
}

}  // namespace solibre::toolkit
