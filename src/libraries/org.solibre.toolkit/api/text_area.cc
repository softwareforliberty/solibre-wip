#include <solibre/toolkit/text_area.h>

#include <cstddef>
#include <expected>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <utility>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/area_text.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/types.h>
#include <solibre/toolkit/widget.h>

#include "area_text_access.h"
#include "core/area_copy.h"
#include "core/edits.h"
#include "core/looks.h"
#include "core/node_state.h"
#include "core/ports.h"
#include "core/widget_node.h"
#include "core_access.h"

namespace solibre::toolkit {

TextArea::TextArea(Application &application)
    : Widget(std::make_unique<detail::WidgetNode>(detail::Kind::kTextArea,
                                                  detail::TextAreaLook())),
      application_(&application) {
  NameClass("TextArea");
}

TextArea::~TextArea() = default;

std::expected<AreaText, Error> TextArea::SetText(std::string_view text) {
  detail::TextMemory *memory = detail::CoreAccess::Memory(*application_);
  if (memory == nullptr) {
    return std::unexpected(Error::kNotConnected);
  }
  auto body = detail::edit::SetAreaText(Node().State(), text, *memory);
  if (!body) {
    return std::unexpected(body.error());
  }
  return detail::AreaTextAccess::Make(*std::move(body));
}

const AreaText &TextArea::Text() const {
  const auto &body = Node().State().Area()->Body();
  if (detail::AreaTextAccess::Body(text_) != body) {
    text_ = detail::AreaTextAccess::Make(body);
  }
  return text_;
}

std::expected<void, Error> TextArea::SetFont(const std::string &font) {
  return detail::edit::SetFont(Node().State(), font);
}

std::expected<void, Error> TextArea::SetColour(const std::string &colour) {
  return detail::edit::SetColour(Node().State(), colour);
}

void TextArea::SetJoinsUndo(bool joins) {
  // A change the transaction has no room for is not made, as with any other.
  [[maybe_unused]] const auto set = Node().State().Edit(
      [joins](detail::Properties &record) { record.joins_undo = joins; });
}

std::expected<void, Error> TextArea::SetPadding(const Metric &all) {
  return detail::edit::SetPadding(Node().State(), all, all, all, all);
}

void TextArea::OnEdited(
    std::function<void(std::size_t, std::size_t, const AreaText &)> handler) {
  Node().OnAreaEdited([handler = std::move(handler)](
                          const detail::AppliedEdit &edit) {
    handler(edit.start, edit.end, detail::AreaTextAccess::Make(edit.inserted));
  });
}

TextAreaCaret TextArea::Caret() const {
  if (const auto &last = Node().LastCaret()) {
    return *last;
  }
  TextAreaCaret caret;
  if (const auto &body = Node().State().Area()->Body()) {
    caret.lines = body->Rope().Lines();
  }
  return caret;
}

void TextArea::OnCaretChanged(
    std::function<void(const TextAreaCaret &)> handler) {
  Node().OnAreaCaret(std::move(handler));
}

void TextArea::OnRefused(std::function<void(AreaRefusal)> handler) {
  Node().OnAreaRefused(std::move(handler));
}

void TextArea::OnHeld(std::function<void()> handler) {
  Node().OnAreaHeld(std::move(handler));
}

}  // namespace solibre::toolkit
