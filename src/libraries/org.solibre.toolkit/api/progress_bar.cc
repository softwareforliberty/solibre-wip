#include <solibre/toolkit/progress_bar.h>

#include <expected>
#include <memory>
#include <optional>

#include <solibre/toolkit/box.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/label.h>
#include <solibre/toolkit/types.h>
#include <solibre/toolkit/widget.h>

#include "core/edits.h"
#include "core/looks.h"
#include "core/node_state.h"
#include "core/progress_share.h"
#include "core/widget_node.h"
#include "parts.h"

namespace solibre::toolkit {
namespace {

// How far the bar moves, as a share of the track: the bar is 30% of it, so it
// ends with its right edge on the track's.
constexpr double kBarTravel = 70;

// With the percentage shown: the track's height and the gap before the cell,
// in units.
constexpr int kLabeledTrackHeight = 6;
constexpr int kLabelGap = 8;
// The most decimal places a percentage shows.
constexpr int kMostPlaces = 3;

// The bar runs from the start of the track to its end and back, each way over
// the theme's progress duration, for ever.
Animation BarAnimation() {
  Animation animation;
  animation.from = Keyframe::At(Offset::Percent(0), Offset::Units(0));
  animation.to = Keyframe::At(Offset::Percent(kBarTravel), Offset::Units(0));
  animation.duration = Duration::Role("motion.progress");
  animation.easing = Easing::kEaseInOut;
  animation.repeat = 0;
  animation.alternate = true;
  return animation;
}

}  // namespace

// The parts beside the bar. Plain values: their members are their interface.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
struct ProgressBar::State {
  Box track;
  Box rest;
  // The percentage's cell, in the root only while the label is shown.
  Box cell;
  Label widest{""};
  Label percentage{""};
  std::optional<double> value;
  bool shown = false;
  int places = 0;

  // Gives the label's texts what the value and places say.
  [[nodiscard]] std::expected<void, Error> Write() {
    return All({widest.SetText(detail::WidestPercentage(places)),
                percentage.SetText(
                    value ? detail::PercentageText(*value, places) : "")});
  }
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

// Apps hold progress bars built with this layout, so it keeps its size: the
// widget and two pointers (ADR 0016).
static_assert(sizeof(ProgressBar) == sizeof(Widget) + (2 * sizeof(void *)));

// The root holds the track, which holds the bar and the rest, all parts no
// app reaches. Built outside a window, none of this can break a rule.
ProgressBar::ProgressBar()
    : Widget(std::make_unique<detail::WidgetNode>(detail::Kind::kBox,
                                                  detail::ProgressLook())),
      bar_(std::make_unique<Box>()),
      state_(std::make_unique<State>()) {
  NameClass("ProgressBar");
  Ignore(detail::Parts::Style(state_->track, detail::ProgressTrackLook()));
  Ignore(detail::Parts::Style(*bar_, detail::ProgressBarLook()));
  Ignore(detail::Parts::Style(state_->rest, detail::ProgressRestLook()));
  Ignore(detail::Parts::Style(state_->cell, detail::ProgressCellLook()));
  Ignore(detail::Parts::Style(state_->widest, detail::ProgressWidestLook()));
  Ignore(detail::Parts::Style(state_->percentage,
                              detail::ProgressPercentageLook()));
  // The texts stay current from here on, in the root or out of it.
  Ignore(state_->Write());
  Ignore(detail::Parts::Join(state_->cell, state_->widest));
  Ignore(detail::Parts::Join(state_->cell, state_->percentage));
  Ignore(detail::Parts::Join(*this, state_->track));
  Ignore(detail::Parts::Join(state_->track, *bar_));
  Ignore(detail::Parts::Join(state_->track, state_->rest));
  Ignore(bar_->Animate(Property::kOffset, BarAnimation()));
}

ProgressBar::~ProgressBar() { LeaveParent(); }

std::expected<void, Error> ProgressBar::SetValue(std::optional<double> value) {
  if (value && !detail::IsShare(*value)) {
    return std::unexpected(Error::kOutOfRange);
  }
  // A bar already running is not started over.
  if (!value && !state_->value) {
    return {};
  }
  // With no value the track is shared as the looks share it.
  int bar = detail::ProgressBarLook().item.grow;
  int rest = detail::ProgressRestLook().item.grow;
  if (value) {
    bar = detail::Thousandths(*value);
    rest = detail::kWholeTrack - bar;
  }
  const auto shown =
      All({bar_->SetGrow(bar), state_->rest.SetGrow(rest),
           value ? bar_->StopAnimation(Property::kOffset)
                 : bar_->Animate(Property::kOffset, BarAnimation())});
  if (!shown) {
    return shown;
  }
  state_->value = value;
  return state_->Write();
}

std::optional<double> ProgressBar::Value() const { return state_->value; }

std::expected<void, Error> ProgressBar::SetPercentageShown(bool shown) {
  if (shown == state_->shown) {
    return {};
  }
  detail::NodeState &root = Node().State();
  if (shown) {
    if (const auto joined = detail::Parts::Join(*this, state_->cell); !joined) {
      return joined;
    }
  } else {
    detail::Parts::Leave(*this, state_->cell);
  }
  state_->shown = shown;
  return All(
      {detail::edit::SetGap(root, Metric::Units(shown ? kLabelGap : 0)),
       detail::edit::SetAlign(root, shown ? Align::kCentre : Align::kStretch),
       state_->track.SetHeight(shown ? Length::Units(kLabeledTrackHeight)
                                     : Length::Auto())});
}

std::expected<void, Error> ProgressBar::SetPercentagePlaces(int places) {
  if (places < 0 || places > kMostPlaces) {
    return std::unexpected(Error::kOutOfRange);
  }
  state_->places = places;
  return state_->Write();
}

}  // namespace solibre::toolkit
