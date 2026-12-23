#include <solibre/toolkit/progress_bar.h>

#include <memory>

#include <solibre/toolkit/box.h>
#include <solibre/toolkit/types.h>
#include <solibre/toolkit/widget.h>

#include "core/edits.h"
#include "core/looks.h"
#include "core/node_state.h"
#include "core/widget_node.h"

namespace solibre::toolkit {
namespace {

// How far the bar moves, as a share of the track: the bar is 30% of it, so it
// ends with its right edge on the track's.
constexpr double kBarTravel = 70;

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

// The track holds its two boxes as children of its own, which no app reaches.
// Built outside a window, none of this can break a rule.
ProgressBar::ProgressBar()
    : Widget(std::make_unique<detail::WidgetNode>(detail::Kind::kBox,
                                                  detail::ProgressLook())),
      bar_(std::make_unique<Box>()),
      rest_(std::make_unique<Box>()) {
  NameClass("ProgressBar");
  [[maybe_unused]] const auto bar_styled =
      detail::edit::Restyle(bar_->Node().State(), detail::ProgressBarLook());
  [[maybe_unused]] const auto rest_styled =
      detail::edit::Restyle(rest_->Node().State(), detail::ProgressRestLook());
  [[maybe_unused]] const auto bar_joined =
      Node().State().Adopt(bar_->Node().State());
  [[maybe_unused]] const auto rest_joined =
      Node().State().Adopt(rest_->Node().State());
  [[maybe_unused]] const auto animated =
      bar_->Animate(Property::kOffset, BarAnimation());
}

ProgressBar::~ProgressBar() { LeaveParent(); }

}  // namespace solibre::toolkit
