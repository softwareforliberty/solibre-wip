#include <solibre/toolkit/text_field.h>

#include <expected>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>

#include <solibre/toolkit/error.h>
#include <solibre/toolkit/widget.h>

#include "core/edits.h"
#include "core/looks.h"
#include "core/node_state.h"
#include "core/widget_node.h"

namespace solibre::toolkit {

TextField::TextField()
    : Widget(std::make_unique<detail::WidgetNode>(detail::Kind::kField,
                                                  detail::FieldLook())) {
  NameClass("TextField");
}

TextField::~TextField() = default;

const std::string &TextField::Text() const {
  return Node().State().Props().text;
}

std::expected<void, Error> TextField::SetText(std::string text) {
  return detail::edit::SetFieldText(Node().State(), std::move(text));
}

std::expected<void, Error> TextField::SetPlaceholder(std::string text) {
  return detail::edit::SetPlaceholder(Node().State(), std::move(text));
}

std::expected<void, Error> TextField::SetMaxLength(int length) {
  return detail::edit::SetMaxLength(Node().State(), length);
}

std::expected<void, Error> TextField::SetEnabled(bool enabled) {
  return detail::edit::SetEnabled(Node().State(), enabled);
}

void TextField::OnEdited(
    std::function<std::optional<std::string>(const std::string &)> handler) {
  Node().OnEdited(std::move(handler));
}

void TextField::OnSubmitted(std::function<void()> handler) {
  Node().OnSubmitted(std::move(handler));
}

void TextField::Focus() { Node().State().RequestFocus(); }

void TextField::SetFirstFocus(bool first) {
  // A change the transaction has no room for is not made, as with any other.
  [[maybe_unused]] const auto set = Node().State().Edit(
      [first](detail::Properties &record) { record.first_focus = first; });
}

void TextField::SetJoinsUndo(bool joins) {
  // A change the transaction has no room for is not made, as with any other.
  [[maybe_unused]] const auto set = Node().State().Edit(
      [joins](detail::Properties &record) { record.joins_undo = joins; });
}

void TextField::OnFocusChanged(std::function<void(bool)> handler) {
  Node().OnFocusChanged(std::move(handler));
}

bool TextField::HasFocus() const { return Node().State().Focused(); }

}  // namespace solibre::toolkit
