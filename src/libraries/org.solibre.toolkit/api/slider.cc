#include <solibre/toolkit/slider.h>

// jscpd:ignore-start (the includes a file names, as the include check asks)
#include <algorithm>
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
// jscpd:ignore-end

namespace solibre::toolkit {

Slider::Slider(std::unique_ptr<detail::WidgetNode> node)
    : Widget(std::move(node)) {}

Slider::~Slider() { LeaveParent(); }

std::expected<std::unique_ptr<Slider>, Error> Slider::Make(int min, int max,
                                                           int value) {
  detail::Properties look = detail::SliderLook(min, max, min);
  if (const auto fits = detail::CheckRecord(detail::Kind::kSlider, look);
      !fits) {
    return std::unexpected(fits.error());
  }
  look.slider_value = std::clamp(value, min, max);
  return std::unique_ptr<Slider>(
      new Slider(std::make_unique<detail::WidgetNode>(detail::Kind::kSlider,
                                                      std::move(look))));
}

std::expected<void, Error> Slider::SetRange(int min, int max) {
  return detail::edit::SetSliderRange(Node().State(), min, max);
}

std::expected<void, Error> Slider::SetValue(int value) {
  return detail::edit::SetSliderValue(Node().State(), value);
}

int Slider::Value() const { return Node().State().Props().slider_value; }

std::expected<void, Error> Slider::SetEnabled(bool enabled) {
  return detail::edit::SetEnabled(Node().State(), enabled);
}

void Slider::OnChanged(std::function<void(int)> handler) {
  Node().OnSlid(std::move(handler));
}

}  // namespace solibre::toolkit
