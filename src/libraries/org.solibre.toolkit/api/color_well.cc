#include <solibre/toolkit/color_well.h>

#include <expected>
#include <functional>
#include <memory>
#include <utility>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/box.h>
#include <solibre/toolkit/color.h>
#include <solibre/toolkit/color_picker.h>
#include <solibre/toolkit/error.h>

#include "core/edits.h"
#include "core/looks.h"
#include "core/node_state.h"
#include "core/widget_node.h"
#include "core_access.h"

namespace solibre::toolkit {

// The well holds the box that shows its color as its one child; built outside
// a window, nothing can break a rule.
ColorWell::ColorWell(Application &application)
    : Widget(std::make_unique<detail::WidgetNode>(
          detail::Kind::kButton, detail::ColorWellLook(Color{}.Hex()))),
      application_(&application),
      link_(detail::CoreAccess::Link(application)),
      inner_(std::make_unique<Box>()) {
  [[maybe_unused]] const auto styled = detail::edit::Restyle(
      inner_->Node().State(), detail::ColorWellInnerLook(color_.Hex()));
  [[maybe_unused]] const auto joined =
      Node().State().Adopt(inner_->Node().State());
  Node().OnClicked([this]() { Activate(); });
}

ColorWell::~ColorWell() {
  if (link_->active == this) {
    link_->active = nullptr;
  }
  LeaveParent();
}

std::expected<void, Error> ColorWell::SetColor(const Color &color) {
  if (const auto filled = detail::edit::SetFill(inner_->Node().State(),
                                                color.Hex());
      !filled) {
    return filled;
  }
  color_ = color;
  [[maybe_unused]] const auto labelled =
      detail::edit::SetButtonLabel(Node().State(), color.Hex());
  if (link_->active == this && link_->picker != nullptr) {
    link_->picker->ActiveSet(*this);
  }
  return {};
}

Color ColorWell::GetColor() const { return color_; }

std::expected<void, Error> ColorWell::SetEnabled(bool enabled) {
  return detail::edit::SetEnabled(Node().State(), enabled);
}

void ColorWell::OnChanged(std::function<void(Color)> handler) {
  on_changed_ = std::move(handler);
}

void ColorWell::PickerChanged(const Color &color) {
  [[maybe_unused]] const auto shown = SetColor(color);
  if (on_changed_) {
    const auto handler = on_changed_;
    handler(color_);
  }
}

void ColorWell::SetActive(bool active) {
  [[maybe_unused]] const auto ringed = detail::edit::SetBorder(
      Node().State(), detail::ColorWellBorder(active),
      detail::ColorWellBorderWidth(active));
}

void ColorWell::Activate() { ColorPicker::Of(*application_).Activate(*this); }

}  // namespace solibre::toolkit
