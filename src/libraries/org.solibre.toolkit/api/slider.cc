// `Slider`: the boxes that draw it, and the input its model reads.
#include <solibre/toolkit/slider.h>

#include <array>
#include <cmath>
#include <cstdint>
#include <expected>
#include <functional>
#include <limits>
#include <memory>
#include <optional>
#include <utility>

#include <solibre/toolkit/error.h>
#include <solibre/toolkit/modifiers.h>
#include <solibre/toolkit/separator.h>
#include <solibre/toolkit/types.h>
#include <solibre/toolkit/widget.h>

#include "core/edits.h"
#include "core/events.h"
#include "core/looks.h"
#include "core/node_state.h"
#include "core/slider_model.h"
#include "core/widget_node.h"
#include "parts.h"

namespace solibre::toolkit {

namespace detail {

// A box of a slider's, which the slider alone reaches.
class SliderPart final : public Widget {
 public:
  explicit SliderPart(Properties look)
      : Widget(std::make_unique<WidgetNode>(Kind::kBox, std::move(look))) {}
  SliderPart(const SliderPart &) = delete;
  SliderPart &operator=(const SliderPart &) = delete;
  SliderPart(SliderPart &&) = delete;
  SliderPart &operator=(SliderPart &&) = delete;
  ~SliderPart() override = default;

  using Widget::Node;
};

}  // namespace detail

Slider::Slider(const detail::SliderModel &model, Orientation orientation)
    : Widget(std::make_unique<detail::WidgetNode>(detail::Kind::kBox,
                                                  detail::SliderLook())),
      model_(std::make_unique<detail::SliderModel>(model)) {
  NameClass("Slider");
  const detail::Axis axis = orientation == Orientation::kVertical
                                ? detail::Axis::kColumn
                                : detail::Axis::kRow;
  constexpr auto kKnobSize =
      static_cast<std::int32_t>(detail::SliderModel::kKnobLength);
  track_line_ = std::make_unique<detail::SliderPart>(
      detail::SliderLineLook(axis, false, kKnobSize));
  knob_line_ = std::make_unique<detail::SliderPart>(
      detail::SliderLineLook(axis, true, kKnobSize));
  filled_ = std::make_unique<detail::SliderPart>(
      detail::SliderBarLook(axis, "slider.fill"));
  unfilled_ = std::make_unique<detail::SliderPart>(
      detail::SliderBarLook(axis, "slider.track"));
  space_below_ =
      std::make_unique<detail::SliderPart>(detail::SliderSpaceLook(axis));
  knob_ =
      std::make_unique<detail::SliderPart>(detail::SliderKnobLook(kKnobSize));
  space_above_ =
      std::make_unique<detail::SliderPart>(detail::SliderSpaceLook(axis));
  const auto join = [](const Widget &parent, const Widget &child) {
    [[maybe_unused]] const auto joined = detail::Parts::Join(parent, child);
  };
  join(*this, *track_line_);
  join(*this, *knob_line_);
  // A column runs from the top, where a vertical slider's maximum is.
  const bool vertical = axis == detail::Axis::kColumn;
  join(*track_line_, vertical ? *unfilled_ : *filled_);
  join(*track_line_, vertical ? *filled_ : *unfilled_);
  join(*knob_line_, vertical ? *space_above_ : *space_below_);
  join(*knob_line_, *knob_);
  join(*knob_line_, vertical ? *space_below_ : *space_above_);
  [[maybe_unused]] const auto shown = Show(*model_);
  Node().OnPointer([this, vertical](const detail::PointerInput &input) {
    Point(input, vertical);
  });
  Node().OnBoxKey([this](const Key &key) { return TakeKey(key); });
}

void Slider::Point(const detail::PointerInput &input, bool vertical) {
  const double place = vertical ? input.y : input.x;
  const double length = vertical ? input.height : input.width;
  const double off_center =
      vertical ? input.x - (input.width / 2) : input.y - (input.height / 2);
  bool changed = false;
  switch (input.kind) {
    case detail::BoxPointerKind::kPress:
      changed = model_->Press(place, length, off_center);
      break;
    case detail::BoxPointerKind::kDrag:
      changed = model_->Drag(place, length);
      break;
    case detail::BoxPointerKind::kRelease:
      changed = model_->Release(place, length);
      break;
    case detail::BoxPointerKind::kCancel:
      model_->Cancel();
      break;
  }
  if (changed) {
    Changed();
  }
}

bool Slider::TakeKey(const Key &key) {
  if (!key.modifiers.IsNone()) {
    return false;
  }
  const std::optional<bool> changed = model_->Key(key.keysym);
  if (changed.value_or(false)) {
    Changed();
  }
  return changed.has_value();
}

void Slider::Changed() {
  // A refusal leaves the old value drawn, which the next change replaces.
  [[maybe_unused]] const auto shown = Show(*model_);
  const auto handler = on_changed_;
  if (handler) {
    handler(model_->Value());
  }
}

std::expected<void, Error> Slider::Show(const detail::SliderModel &model) {
  constexpr std::uint16_t kWhole = std::numeric_limits<std::uint16_t>::max();
  const auto filled =
      static_cast<std::uint16_t>(std::lround(model.Share() * kWhole));
  const auto unfilled = static_cast<std::uint16_t>(kWhole - filled);
  const auto share = [](detail::SliderPart &part, std::uint16_t grow) {
    return detail::edit::GrowShare{.node = &part.Node().State(), .grow = grow};
  };
  return detail::edit::SetGrowShares(
      std::array{share(*filled_, filled), share(*space_below_, filled),
                 share(*unfilled_, unfilled), share(*space_above_, unfilled)});
}

Slider::~Slider() { LeaveParent(); }

std::expected<std::unique_ptr<Slider>, Error> Slider::Make(
    double minimum, double maximum, double value, Orientation orientation) {
  const auto model = detail::SliderModel::Make(
      minimum, maximum, value,
      orientation == Orientation::kVertical ? detail::SliderAxis::kVertical
                                            : detail::SliderAxis::kHorizontal);
  if (!model) {
    return std::unexpected(model.error());
  }
  return std::unique_ptr<Slider>(new Slider(*model, orientation));
}

std::expected<void, Error> Slider::Keep(const detail::SliderModel &model) {
  if (const auto shown = Show(model); !shown) {
    return shown;
  }
  *model_ = model;
  return {};
}

// Each setter changes a copy of the model, so that a refusal changes nothing.
std::expected<void, Error> Slider::SetRange(double minimum, double maximum) {
  detail::SliderModel next = *model_;
  return next.SetRange(minimum, maximum).and_then([&] { return Keep(next); });
}

std::expected<void, Error> Slider::SetStep(std::optional<double> step) {
  detail::SliderModel next = *model_;
  return next.SetStep(step).and_then([&] { return Keep(next); });
}

std::expected<void, Error> Slider::SetValue(double value) {
  detail::SliderModel next = *model_;
  return next.SetValue(value).and_then([&] { return Keep(next); });
}

double Slider::Value() const { return model_->Value(); }

void Slider::OnChanged(std::function<void(double value)> handler) {
  on_changed_ = std::move(handler);
}

}  // namespace solibre::toolkit
