// `Slider`: the boxes that draw it, and the input its model reads.
#include <solibre/toolkit/slider.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
#include <memory>
#include <optional>
#include <string_view>
#include <tuple>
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

// Plain values: their members are their interface.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)

// A slider's model and its marks' choices, before or after a call.
struct SliderSettings {
  SliderModel model;
  TickLook look;
};

// Whether an update sends the shares of the value only when it moved, or also
// when the range may have changed what they are for the same value.
enum class Shares : std::uint8_t { kIfMoved, kAlways };

namespace {

// The marks a slider's line should show, and how they look.
struct Wanted {
  TickLook look;
  std::vector<ShownMark> marks;

  bool operator==(const Wanted &other) const = default;
};

// NOLINTEND(misc-non-private-member-variables-in-classes)

// What `model` and `look` call for on a slider `length` units long, or none
// while the marks are off.
std::optional<Wanted> WantedBy(const SliderModel &model, const TickLook &look,
                               std::int32_t length) {
  const auto values = model.Marks();
  if (!values) {
    return std::nullopt;
  }
  return Wanted{.look = look,
                .marks = ShownMarks(*values, length - SliderModel::kKnobLength,
                                    look.distance)};
}

// Swaps the line of marks under the slider's node `slider` for the one `state`
// calls for, if it shows anything else; the error for the rule broken, and
// the old line stays.
std::expected<void, Error> Swap(NodeState &slider, SliderState &state) {
  const auto wanted = WantedBy(state.model, state.look, state.length);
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

// The knob's center from the top or left edge, when marks move it from the
// middle.
std::optional<double> KnobCenter(const SliderModel &model,
                                 const TickLook &look) {
  if (!model.Marks()) {
    return std::nullopt;
  }
  return Across(look, SliderModel::kKnobLength).knob_center;
}

// Puts what the track's line and the knob's hold at `center`, across them.
std::expected<void, Error> PlaceLines(const SliderPart &track,
                                      const SliderPart &knob, Axis axis,
                                      std::optional<double> center) {
  const auto at = center.transform(
      [](double units) { return static_cast<std::int32_t>(units); });
  constexpr auto kKnobSize =
      static_cast<std::int32_t>(SliderModel::kKnobLength);
  return Parts::Style(track, SliderLineLook(axis, false, kKnobSize, at))
      .and_then([&] {
        return Parts::Style(knob, SliderLineLook(axis, true, kKnobSize, at));
      });
}

// What each choice of the marks' stands for, in the order of its enum (R27).
constexpr std::array<double, 4> kDistances = {TickLook::kDefaultDistance, 8, 12,
                                              0};
constexpr std::array<std::string_view, 3> kRoles = {
    TickLook::kStrongRole, "slider.tick.medium", "slider.tick.faint"};
// A plain mark's length and its gap from the knob.
constexpr std::array<std::pair<double, double>, 3> kSizes = {
    {{TickLook::kRegularLength, TickLook::kRegularGap}, {4, 2}, {8, 6}}};

template <typename Choice>
std::size_t At(Choice choice) {
  return static_cast<std::size_t>(choice);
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

std::expected<void, Error> Slider::Send(const detail::SliderSettings &from,
                                        const detail::SliderSettings &to,
                                        detail::Shares shares) {
  const auto center = detail::KnobCenter(to.model, to.look);
  if (center != detail::KnobCenter(from.model, from.look)) {
    if (const auto placed =
            detail::PlaceLines(*track_line_, *knob_line_, state_->axis, center);
        !placed) {
      return placed;
    }
  }
  const bool on = to.model.Marks().has_value();
  if (on != from.model.Marks().has_value()) {
    // The slider's length is heard only while its marks are on.
    if (const auto asked = detail::edit::SetReportSize(Node().State(), on);
        !asked) {
      return asked;
    }
  }
  if (shares == detail::Shares::kAlways ||
      to.model.Share() != from.model.Share()) {
    return Show(to.model);
  }
  return {};
}

std::expected<void, Error> Slider::Update(const detail::SliderModel &model,
                                          const detail::TickLook &look,
                                          detail::Shares shares) {
  const detail::SliderSettings before{.model = state_->model,
                                      .look = state_->look};
  const detail::SliderSettings next{.model = model, .look = look};
  auto taken = Send(before, next, shares);
  if (taken) {
    state_->model = next.model;
    state_->look = next.look;
    taken = Redraw();
    // A refused swap fails only a call that calls for other marks: one that
    // leaves them as they were only tries again what a length was refused.
    if (!taken && detail::WantedBy(before.model, before.look, state_->length) ==
                      detail::WantedBy(next.model, next.look, state_->length)) {
      return {};
    }
  }
  if (!taken) {
    state_->model = before.model;
    state_->look = before.look;
    // Putting back takes no room, as what was sent is already due.
    [[maybe_unused]] const auto back = Send(next, before, shares);
  }
  return taken;
}

std::expected<void, Error> Slider::Choose(
    const std::function<void(detail::TickLook &)> &choose) {
  detail::TickLook next = state_->look;
  choose(next);
  return Update(state_->model, next, detail::Shares::kIfMoved);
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
  return change(next).and_then(
      [&] { return Update(next, state_->look, detail::Shares::kIfMoved); });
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

std::expected<void, Error> Slider::SetTickMarkSides(TickMarkSides sides) {
  return Choose([sides](detail::TickLook &look) {
    look.both_sides = sides == TickMarkSides::kBoth;
  });
}

std::expected<void, Error> Slider::SetTickMarkLonger(TickMarkLonger longer) {
  return Choose([longer](detail::TickLook &look) {
    look.longer_middle = longer != TickMarkLonger::kNone;
    look.longer_ends = longer == TickMarkLonger::kMiddleAndEnds;
  });
}

std::expected<void, Error> Slider::SetTickMarkDistance(
    TickMarkDistance distance) {
  return Choose([distance](detail::TickLook &look) {
    look.distance = detail::kDistances.at(detail::At(distance));
  });
}

std::expected<void, Error> Slider::SetTickMarkBar(TickMarkBar bar) {
  return Choose([bar](detail::TickLook &look) {
    look.centered = bar == TickMarkBar::kCentered;
  });
}

std::expected<void, Error> Slider::SetTickMarkColor(TickMarkColor color) {
  return Choose([color](detail::TickLook &look) {
    look.role = detail::kRoles.at(detail::At(color));
  });
}

std::expected<void, Error> Slider::SetTickMarkSize(TickMarkSize size) {
  return Choose([size](detail::TickLook &look) {
    std::tie(look.length, look.gap) = detail::kSizes.at(detail::At(size));
  });
}

std::expected<void, Error> Slider::SetTickMarkThickness(
    TickMarkThickness thickness) {
  return Choose([thickness](detail::TickLook &look) {
    look.thickness = thickness == TickMarkThickness::k2
                         ? 2
                         : detail::TickLook::kPlainThickness;
  });
}

std::expected<void, Error> Slider::SetLocksToTickMarks(bool locks) {
  detail::SliderModel next = state_->model;
  next.SetLocked(locks);
  return Keep(next);
}

void Slider::Point(const detail::PointerInput &input, bool vertical) {
  const double place = vertical ? input.y : input.x;
  const double length = vertical ? input.height : input.width;
  const double middle = (vertical ? input.width : input.height) / 2;
  // From the knob's center, which marks on one side may move from the middle.
  const double off_center =
      (vertical ? input.x : input.y) -
      detail::KnobCenter(state_->model, state_->look).value_or(middle);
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
  const auto filled =
      static_cast<std::uint16_t>(detail::GrowBelow(model.Share()));
  const auto unfilled = static_cast<std::uint16_t>(detail::kWholeGrow - filled);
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
  return next.SetRange(minimum, maximum).and_then([&] {
    return Update(next, state_->look, detail::Shares::kAlways);
  });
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
