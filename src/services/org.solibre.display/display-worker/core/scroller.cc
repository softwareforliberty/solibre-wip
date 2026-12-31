#include "scroller.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>
#include <vector>

#include "motion.h"
#include "protocol/app.h"
#include "protocol/worker.h"

namespace solibre::display {
namespace {

using protocol::worker::ScrollSource;

/// A thumb is never shorter than this many units, unless the node is.
constexpr double kMinThumb = 24;
/// The points in a unit, a finger's and a continuous source's `dy`.
constexpr double kPoints = 256;
/// The glide: the share of its speed that each millisecond keeps, and the
/// speeds at or above which one starts and below which it ends, in units per
/// second (R39).
constexpr double kGlideKeep = 0.998;
constexpr double kGlideStartSpeed = 100;
constexpr double kGlideEndSpeed = 20;
/// The time a finger's speed is measured over, in microseconds.
constexpr std::int64_t kMeasured = 100'000;
constexpr double kMicrosPerMs = 1000;
constexpr double kMsPerSecond = 1000;

double Clamped(double value, double high) {
  return std::clamp(value, 0.0, high);
}

/// A glide's speed, in units per second, `ms` milliseconds on from the speed
/// it began at.
double SpeedAfter(double speed, double ms) {
  return speed * std::pow(kGlideKeep, ms);
}

/// The units that a glide of `speed` units per second goes in `ms`.
double GlideDistance(double speed, double ms) {
  return speed / kMsPerSecond * (std::pow(kGlideKeep, ms) - 1) /
         std::log(kGlideKeep);
}

}  // namespace

ThumbBox Thumb(double node_height, double content_height, double offset) {
  return ThumbIn(node_height, node_height, content_height, offset);
}

ThumbBox ThumbIn(double track, double node_height, double content_height,
                 double offset) {
  if (track <= 0) {
    return {};
  }
  if (content_height <= node_height) {
    return {.top = 0, .length = track};
  }
  const double length = std::min(
      track, std::max(kMinThumb, track * node_height / content_height));
  const double room = content_height - node_height;
  return {.top = (track - length) * Clamped(offset, room) / room,
          .length = length};
}

double Scroller::MaxOffset() const { return std::max(0.0, content_ - node_); }

double Scroller::Track() const { return std::max(0.0, node_ - corner_); }

double Scroller::Offset(std::int64_t now) const {
  double offset = offset_;
  if (ease_) {
    // An ease that exists lasts a while: it is made only when it ends later.
    const double progress =
        std::clamp(static_cast<double>(now - ease_->start) /
                       static_cast<double>(ease_->end - ease_->start),
                   0.0, 1.0);
    offset = ease_->from + (ease_->target - ease_->from) *
                               Ease(protocol::app::Easing::kEaseOut, progress);
  } else if (glide_) {
    const double ms =
        static_cast<double>(std::min(now, glide_->end) - glide_->start) /
        kMicrosPerMs;
    const double distance =
        now >= glide_->end
            ? glide_->distance
            : std::min(glide_->distance,
                       std::abs(GlideDistance(glide_->speed, ms)));
    offset = glide_->from + std::copysign(distance, glide_->speed);
  }
  return Clamped(offset, MaxOffset());
}

bool Scroller::Moving(std::int64_t now) const {
  return (ease_ && now < ease_->end) || (glide_ && now < glide_->end);
}

bool Scroller::CanMove(std::int32_t dy, std::int64_t now) const {
  if (dy == 0) {
    return false;
  }
  const double at = ease_ && now < ease_->end ? ease_->target : Offset(now);
  return dy > 0 ? at < MaxOffset() : at > 0;
}

void Scroller::SetTiming(const ScrollTiming &timing) { timing_ = timing; }

void Scroller::Settle(std::int64_t now) {
  const bool moving = Moving(now);
  offset_ = Offset(now);
  ease_.reset();
  glide_.reset();
  if (moving) {
    activity_end_ = now;
  }
}

void Scroller::SetExtent(double node_height, double content_height,
                         std::int64_t now) {
  if (node_height == node_ && content_height == content_) {
    return;
  }
  const bool easing = ease_ && now < ease_->end;
  const bool gliding = glide_ && now < glide_->end;
  const double speed = gliding ? GlideSpeed(*glide_, now) : 0;
  const double at = Offset(now);
  const WheelEase carried = ease_.value_or(WheelEase{});
  node_ = node_height;
  content_ = content_height;
  const double high = MaxOffset();
  offset_ = Clamped(at, high);
  ease_.reset();
  glide_.reset();
  if (easing && Clamped(carried.target, high) != offset_) {
    ease_ = WheelEase{.from = offset_,
                      .target = Clamped(carried.target, high),
                      .start = now,
                      .end = carried.end};
  } else if (gliding) {
    activity_end_ = now;
    StartGlide(offset_, speed, now);
  }
}

void Scroller::KeepCenter(double node_height, double content_height,
                          std::int64_t now) {
  if (content_ == 0) {
    SetExtent(node_height, content_height, now);
    return;
  }
  Settle(now);
  dragging_ = false;
  paging_ = false;
  if (bar_held_) {
    ReleaseBar(now);
  }
  const double was = offset_;
  const double share = (was + node_ / 2) / content_;
  node_ = node_height;
  content_ = content_height;
  offset_ = Clamped(share * content_ - node_ / 2, MaxOffset());
  if (offset_ != was) {
    activity_end_ = now;
  }
}

// How fast the glide in progress moves at `now`, in units a millisecond.
double Scroller::GlideSpeed(const Glide &glide, std::int64_t now) {
  return SpeedAfter(glide.speed,
                    static_cast<double>(now - glide.start) / kMicrosPerMs);
}

void Scroller::StartGlide(double from, double speed, std::int64_t now) {
  const double fast = std::abs(speed);
  const double room = speed > 0 ? MaxOffset() - from : from;
  if (fast < kGlideEndSpeed || room <= 0) {
    return;
  }
  const double rate = std::log(kGlideKeep);
  // Until its speed falls to the end speed, which goes `total` units.
  const double ms_to_slow = std::log(kGlideEndSpeed / fast) / rate;
  const double total = std::abs(GlideDistance(fast, ms_to_slow));
  double ms = ms_to_slow;
  double distance = total;
  if (room < total) {
    // The content ends first: the time its distance is `room`.
    ms = std::log(1 + room * kMsPerSecond * rate / fast) / rate;
    distance = room;
  }
  const auto end = now + static_cast<std::int64_t>(ms * kMicrosPerMs);
  glide_ = Glide{.from = from,
                 .speed = speed,
                 .distance = distance,
                 .start = now,
                 .end = end};
  activity_end_ = end;
}

void Scroller::ScrollBy(double units, std::int64_t now) {
  Settle(now);
  MoveBy(units, now);
}

void Scroller::Shift(double units, std::int64_t now) {
  offset_ = std::max(0.0, offset_ + units);
  if (ease_) {
    ease_->from = std::max(0.0, ease_->from + units);
    ease_->target = std::max(0.0, ease_->target + units);
  }
  if (glide_) {
    glide_->from = std::max(0.0, glide_->from + units);
  }
  if (units != 0) {
    activity_end_ = now;
  }
}

void Scroller::MoveBy(double units, std::int64_t now) {
  const double moved = Clamped(offset_ + units, MaxOffset());
  if (moved != offset_) {
    offset_ = moved;
    activity_end_ = now;
  }
}

void Scroller::Lift(std::int64_t now) {
  double units = 0;
  for (const Sample &sample : samples_) {
    if (sample.time >= now - kMeasured) {
      units += sample.units;
    }
  }
  samples_.clear();
  const double speed = units / (static_cast<double>(kMeasured) / 1e6);
  if (std::abs(speed) >= kGlideStartSpeed) {
    StartGlide(offset_, speed, now);
  }
}

void Scroller::OnScroll(protocol::worker::ScrollSource source, std::int32_t dy,
                        bool stop, std::int64_t now) {
  if (source == ScrollSource::kWheel) {
    // A further notch adds to where the content is going.
    EaseBy(dy / kWheelNotch * kWheelNotchUnits, now);
    return;
  }
  Settle(now);
  if (stop && source == ScrollSource::kFinger) {
    Lift(now);
  } else if (!stop) {
    const double units = dy / kPoints;
    if (source == ScrollSource::kFinger) {
      std::erase_if(samples_, [now](const Sample &sample) {
        return sample.time < now - kMeasured;
      });
      samples_.push_back({.time = now, .units = units});
    }
    MoveBy(units, now);
  }
}

void Scroller::StopGlide(std::int64_t now) {
  if (glide_) {
    Settle(now);
  }
}

void Scroller::Reveal(double top, double bottom, std::int64_t now) {
  Settle(now);
  if (top < offset_ || bottom - top > node_) {
    MoveBy(top - offset_, now);
  } else if (bottom > offset_ + node_) {
    MoveBy(bottom - node_ - offset_, now);
  }
}

void Scroller::SetBarOver(bool over, std::int64_t now) {
  if (over == bar_over_) {
    return;
  }
  bar_over_ = over;
  if (!over && !bar_held_) {
    bar_end_ = now;
  }
}

// A press ended: the bar is held 800 ms from now unless the pointer is over it.
void Scroller::ReleaseBar(std::int64_t now) {
  bar_held_ = false;
  if (!bar_over_) {
    bar_end_ = now;
  }
}

void Scroller::BeginDrag(double y, std::int64_t now) {
  Settle(now);
  dragging_ = true;
  bar_held_ = true;
  grab_ = y - ThumbAt(offset_).top;
}

void Scroller::DragTo(double y, std::int64_t now) {
  if (!dragging_) {
    return;
  }
  // The thumb's room is never less than none, so a thumb as long as its node
  // holds the offset at the top.
  const double room = std::max(0.0, Track() - ThumbAt(offset_).length);
  const double top = Clamped(y - grab_, room);
  const double moved = room > 0 ? top / room * MaxOffset() : 0;
  if (moved != offset_) {
    offset_ = moved;
    activity_end_ = now;
  }
}

void Scroller::EndDrag(std::int64_t now) {
  if (dragging_) {
    dragging_ = false;
    ReleaseBar(now);
  }
}

double Scroller::Target(std::int64_t now) const {
  return ease_ && now < ease_->end ? ease_->target : Offset(now);
}

void Scroller::EaseBy(double units, std::int64_t now) {
  const double target = Clamped(Target(now) + units, MaxOffset());
  Settle(now);
  if (target == offset_) {
    return;
  }
  const auto end =
      now + static_cast<std::int64_t>(timing_.ease_ms * kMicrosPerMs);
  ease_ =
      WheelEase{.from = offset_, .target = target, .start = now, .end = end};
  activity_end_ = end;
  if (end <= now) {
    offset_ = target;
    ease_.reset();
  }
}

// Whether the pointer in the track is not yet covered by the thumb where the
// content is going, and a page is something.
bool Scroller::WantsPage(std::int64_t now) const {
  const ThumbBox thumb = ThumbAt(Target(now));
  return node_ - kPageLess > 0 &&
         (page_y_ < thumb.top || page_y_ >= thumb.top + thumb.length);
}

void Scroller::PageOnce(std::int64_t now) {
  const double page = node_ - kPageLess;
  const ThumbBox thumb = ThumbAt(Target(now));
  EaseBy(page_y_ < thumb.top ? -page : page, now);
}

void Scroller::BeginPage(double y, std::int64_t now) {
  StopGlide(now);
  bar_held_ = true;
  page_y_ = y;
  if (WantsPage(now)) {
    PageOnce(now);
  }
  paging_ = WantsPage(now);
  page_due_ = now + kRepeatDelay;
}

void Scroller::PageTo(double y) { page_y_ = y; }

void Scroller::EndPage(std::int64_t now) {
  paging_ = false;
  if (bar_held_ && !dragging_) {
    ReleaseBar(now);
  }
}

void Scroller::OnTime(std::int64_t now) {
  if (!paging_ || now < page_due_) {
    return;
  }
  PageOnce(now);
  paging_ = WantsPage(now);
  page_due_ += kRepeatEvery;
}

double Scroller::BarOpacity(std::int64_t now) const {
  if (bar_over_ || bar_held_) {
    return 1;
  }
  return Fade(bar_end_, now);
}

// How much of what was last shown until `end` still shows at `now`: all of it
// for 800 ms, then fading out linearly over the fade duration.
double Scroller::Fade(const std::optional<std::int64_t> &end,
                      std::int64_t now) const {
  if (!end) {
    return 0;
  }
  const std::int64_t held = now - *end;
  if (held <= kHold) {
    return 1;
  }
  const double fade = timing_.fade_ms * kMicrosPerMs;
  const double faded = static_cast<double>(held - kHold) / fade;
  return fade > 0 && faded < 1 ? 1 - faded : 0;
}

double Scroller::IndicatorOpacity(std::int64_t now) const {
  return Moving(now) ? 1 : Fade(activity_end_, now);
}

bool Scroller::Animating(std::int64_t now) const {
  if (Moving(now)) {
    return true;
  }
  const bool bar = !bar_over_ && !bar_held_ && bar_end_ &&
                   now - *bar_end_ >= kHold && BarOpacity(now) > 0;
  const bool indicator = activity_end_ && now - *activity_end_ >= kHold &&
                         IndicatorOpacity(now) > 0;
  return bar || indicator;
}

std::optional<std::int64_t> Scroller::NextDeadline(std::int64_t now) const {
  std::optional<std::int64_t> next;
  const auto consider = [&next](std::int64_t when) {
    next = next ? std::min(*next, when) : when;
  };
  if (activity_end_ && now < *activity_end_ + kHold) {
    consider(*activity_end_ + kHold);
  }
  if (!bar_over_ && !bar_held_ && bar_end_ && now < *bar_end_ + kHold) {
    consider(*bar_end_ + kHold);
  }
  if (paging_) {
    consider(page_due_);
  }
  return next;
}

void ScrollBothWays(Scroller *across, Scroller &down,
                    protocol::worker::ScrollSource source, std::int32_t dx,
                    std::int32_t dy, bool stop, std::int64_t now) {
  if (across != nullptr && (dx != 0 || stop)) {
    across->OnScroll(source, dx, stop, now);
  }
  if (dy != 0 || stop) {
    down.OnScroll(source, dy, stop, now);
  }
}

}  // namespace solibre::display
