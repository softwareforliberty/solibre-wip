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
#include <vector>

#include <solibre/toolkit/error.h>
#include <solibre/toolkit/modifiers.h>
#include <solibre/toolkit/separator.h>
#include <solibre/toolkit/types.h>
#include <solibre/toolkit/widget.h>

#include "core/edits.h"
#include "core/events.h"
#include "core/looks.h"
#include "core/mark_values.h"
#include "core/node_state.h"
#include "core/slider_model.h"
#include "core/tick_layout.h"
#include "core/widget_node.h"
#include "parts.h"
#include "slider_ticks.h"

namespace solibre::toolkit {

namespace detail {

// What a slider keeps beside its boxes: one pointer of it is in the class, so
// that the class's layout never changes (slider-follow-ups Q21).
struct SliderState {
  SliderModel model;
  Axis axis = Axis::kRow;
  // The tick marks' choices, the slider's length along itself as the worker
  // last reported it, in units, and the marks' line while they are on.
  TickLook look = {};
  std::int32_t length = 0;
  std::unique_ptr<TickLine> ticks = nullptr;
};

namespace {

// The marks a slider's line should show, and how they look.
struct Wanted {
  TickLook look;
  std::vector<ShownMark> marks;
};

// What `state` calls for, or none while the marks are off.
std::optional<Wanted> WantedBy(const SliderState &state) {
  const auto values = state.model.Marks();
  if (!values) {
    return std::nullopt;
  }
  return Wanted{
      .look = state.look,
      .marks = ShownMarks(*values, state.length - SliderModel::kKnobLength,
                          state.look.distance)};
}

// Swaps the line of marks under the slider's node `slider` for the one `state`
// calls for, if it shows anything else; the error for the rule broken, and
// the old line stays.
std::expected<void, Error> Swap(NodeState &slider, SliderState &state) {
  const auto wanted = WantedBy(state);
  if (!wanted) {
    if (state.ticks) {
      slider.Release(state.ticks->Box().Node().State());
      state.ticks.reset();
    }
    return {};
  }
  if (state.ticks && state.ticks->Shows(wanted->look, wanted->marks)) {
    return {};
  }
  auto next = std::make_unique<TickLine>(
      state.axis, wanted->look, SliderModel::kKnobLength, wanted->marks);
  NodeState *old = state.ticks ? &state.ticks->Box().Node().State() : nullptr;
  const auto swapped =
      edit::ReplaceChild(slider, old, next->Box().Node().State());
  if (swapped) {
    state.ticks = std::move(next);
  }
  return swapped;
}

}  // namespace

}  // namespace detail

Slider::Slider(const detail::SliderModel &model, Orientation orientation)
    : Widget(std::make_unique<detail::WidgetNode>(detail::Kind::kBox,
                                                  detail::SliderLook())),
      state_(std::make_unique<detail::SliderState>(
          detail::SliderState{.model = model})) {
  NameClass("Slider");
  const detail::Axis axis = orientation == Orientation::kVertical
                                ? detail::Axis::kColumn
                                : detail::Axis::kRow;
  state_->axis = axis;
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
  [[maybe_unused]] const auto shown = Show(state_->model);
  Node().OnPointer([this, vertical](const detail::PointerInput &input) {
    Point(input, vertical);
  });
  Node().OnBoxKey([this](const Key &key) { return TakeKey(key); });
  Node().OnBoxSized([this, vertical](std::int32_t width, std::int32_t height) {
    state_->length = vertical ? height : width;
    // A refusal leaves the old marks, which the next length replaces.
    [[maybe_unused]] const auto drawn = Redraw();
  });
}

std::expected<void, Error> Slider::Redraw() {
  return detail::Swap(Node().State(), *state_);
}

std::expected<void, Error> Slider::Update(const detail::SliderModel &model) {
  const bool on = model.Marks().has_value();
  if (on != state_->model.Marks().has_value()) {
    // The slider's length is heard only while its marks are on.
    if (const auto asked = detail::edit::SetReportSize(Node().State(), on);
        !asked) {
      return asked;
    }
  }
  if (model.Share() != state_->model.Share()) {
    if (const auto shown = Show(model); !shown) {
      return shown;
    }
  }
  state_->model = model;
  return Redraw();
}

std::expected<void, Error> Slider::SetTickMarks() {
  // Every 10 percent of the range (slider-follow-ups R1).
  constexpr double kPercentage = 10;
  return SetTickMarkPercentage(kPercentage);
}

std::expected<void, Error> Slider::ChangeMarks(
    const std::function<std::expected<void, Error>(detail::SliderModel &)>
        &change) {
  detail::SliderModel next = state_->model;
  return change(next).and_then([&] { return Update(next); });
}

std::expected<void, Error> Slider::SetTickMarkInterval(double interval) {
  return ChangeMarks([interval](detail::SliderModel &model) {
    return model.SetMarks(detail::MarkInterval{interval});
  });
}

std::expected<void, Error> Slider::SetTickMarkPercentage(double percentage) {
  return ChangeMarks([percentage](detail::SliderModel &model) {
    return model.SetMarks(detail::MarkPercentage{percentage});
  });
}

std::expected<void, Error> Slider::SetTickMarkCount(int count) {
  return ChangeMarks([count](detail::SliderModel &model) {
    return model.SetMarks(detail::MarkCount{count});
  });
}

std::expected<void, Error> Slider::SetTickMarkValues(
    const std::vector<double> &values) {
  return ChangeMarks([&values](detail::SliderModel &model) {
    return model.SetMarks(detail::MarkList{values});
  });
}

std::expected<void, Error> Slider::RemoveTickMarks() {
  return ChangeMarks(
      [](detail::SliderModel &model) { return model.SetMarks(std::nullopt); });
}

void Slider::Point(const detail::PointerInput &input, bool vertical) {
  const double place = vertical ? input.y : input.x;
  const double length = vertical ? input.height : input.width;
  const double off_center =
      vertical ? input.x - (input.width / 2) : input.y - (input.height / 2);
  bool changed = false;
  switch (input.kind) {
    case detail::BoxPointerKind::kPress:
      changed = state_->model.Press(place, length, off_center);
      break;
    case detail::BoxPointerKind::kDrag:
      changed = state_->model.Drag(place, length);
      break;
    case detail::BoxPointerKind::kRelease:
      changed = state_->model.Release(place, length);
      break;
    case detail::BoxPointerKind::kCancel:
      state_->model.Cancel();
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
  const std::optional<bool> changed = state_->model.Key(key.keysym);
  if (changed.value_or(false)) {
    Changed();
  }
  return changed.has_value();
}

void Slider::Changed() {
  // A refusal leaves the old value drawn, which the next change replaces.
  [[maybe_unused]] const auto shown = Show(state_->model);
  const auto handler = on_changed_;
  if (handler) {
    handler(state_->model.Value());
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
  state_->model = model;
  return {};
}

// Each setter changes a copy of the model, so that a refusal changes nothing.
std::expected<void, Error> Slider::SetRange(double minimum, double maximum) {
  detail::SliderModel next = state_->model;
  return next.SetRange(minimum, maximum)
      .and_then([&] { return Keep(next); })
      .and_then([&] { return Redraw(); });
}

std::expected<void, Error> Slider::SetStep(std::optional<double> step) {
  detail::SliderModel next = state_->model;
  return next.SetStep(step).and_then([&] { return Keep(next); });
}

std::expected<void, Error> Slider::SetValue(double value) {
  detail::SliderModel next = state_->model;
  return next.SetValue(value).and_then([&] { return Keep(next); });
}

double Slider::Value() const { return state_->model.Value(); }

void Slider::OnChanged(std::function<void(double value)> handler) {
  on_changed_ = std::move(handler);
}

}  // namespace solibre::toolkit
