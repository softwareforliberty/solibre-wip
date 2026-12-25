#include <solibre/toolkit/label.h>

// jscpd:ignore-start (each file names the headers it uses, as the include check
// asks)
#include <expected>
#include <memory>
#include <string>
#include <utility>

#include <solibre/toolkit/error.h>
#include <solibre/toolkit/types.h>
#include <solibre/toolkit/widget.h>

#include "core/edits.h"
#include "core/looks.h"
#include "core/node_state.h"
#include "core/widget_node.h"
#include "parts.h"
// jscpd:ignore-end

namespace solibre::toolkit {

Label::Label(const std::string &text)
    : Widget(std::make_unique<detail::WidgetNode>(detail::Kind::kText,
                                                  detail::LabelLook(text))) {
  NameClass("Label");
}

Label::~Label() = default;

std::expected<std::unique_ptr<Label>, Error> Label::Body(
    const std::string &text, const std::string &color) {
  return Styled(text, "font.body", color);
}

std::expected<std::unique_ptr<Label>, Error> Label::Styled(
    const std::string &text, const std::string &font,
    const std::string &color) {
  auto label = std::make_unique<Label>(text);
  const auto styled = All({label->SetFont(font), label->SetColour(color)});
  if (!styled) {
    return std::unexpected(styled.error());
  }
  return label;
}

const std::string &Label::Text() const { return Node().State().Props().text; }

std::expected<void, Error> Label::SetText(std::string text) {
  return detail::edit::SetText(Node().State(), std::move(text));
}

std::expected<void, Error> Label::SetFor(Widget &control) {
  return Node().State().SetLabelFor(&detail::Parts::Node(control).InputNode());
}

void Label::ClearFor() {
  [[maybe_unused]] const auto ended = Node().State().SetLabelFor(nullptr);
}

std::expected<void, Error> Label::SetFont(const std::string &font) {
  return detail::edit::SetFont(Node().State(), font);
}

std::expected<void, Error> Label::SetColour(const std::string &colour) {
  return detail::edit::SetColour(Node().State(), colour);
}

std::expected<void, Error> Label::SetAlign(TextAlign align) {
  return detail::edit::SetTextAlign(Node().State(), align);
}

std::expected<void, Error> Label::SetWrap(Wrap wrap) {
  return detail::edit::SetWrap(Node().State(), wrap);
}

std::expected<void, Error> Label::SetMaxLines(int lines) {
  return detail::edit::SetMaxLines(Node().State(), lines);
}

std::expected<void, Error> Label::SetOverflow(Overflow overflow) {
  return detail::edit::SetOverflow(Node().State(), overflow);
}

}  // namespace solibre::toolkit
