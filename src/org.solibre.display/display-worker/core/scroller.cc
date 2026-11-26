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
  if (node_height <= 0) {
    return {};
  }
  if (content_height <= node_height) {
    return {0, node_height};
  }
  const double length =
      std::min(node_height,
               std::max(kMinThumb, node_height * node_height / content_height));
  const double room = content_height - node_height;
  return {(node_height - length) * Clamped(offset, room) / room, length};
}

double Scroller::MaxOffset() const { return std::max(0.0, content_ - node_); }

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
  const double speed =
      gliding
          ? SpeedAfter(glide_->speed,
                       static_cast<double>(now - glide_->start) / kMicrosPerMs)
          : 0;
  const double at = Offset(now);
  const std::int64_t end = ease_ ? ease_->end : 0;
  const double target = ease_ ? ease_->target : 0;
  node_ = node_height;
  content_ = content_height;
  const double high = MaxOffset();
  offset_ = Clamped(at, high);
  ease_.reset();
  glide_.reset();
  if (easing && Clamped(target, high) != offset_) {
    ease_ = WheelEase{offset_, Clamped(target, high), now, end};
  } else if (gliding) {
    activity_end_ = now;
    StartGlide(offset_, speed, now);
  }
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
  glide_ = Glide{from, speed, distance, now, end};
  activity_end_ = end;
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
    const double base = ease_ && now < ease_->end ? ease_->target : Offset(now);
    Settle(now);
    const double target =
        Clamped(base + dy / kWheelNotch * kWheelNotchUnits, MaxOffset());
    if (target == offset_) {
      return;
    }
    const auto end =
        now + static_cast<std::int64_t>(timing_.ease_ms * kMicrosPerMs);
    ease_ = WheelEase{offset_, target, now, end};
    activity_end_ = end;
    if (end <= now) {
      offset_ = target;
      ease_.reset();
    }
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
      samples_.push_back({now, units});
    }
    MoveBy(units, now);
  }
}

void Scroller::StopGlide(std::int64_t now) {
  if (glide_) {
    Settle(now);
  }
}

double Scroller::IndicatorOpacity(std::int64_t now) const {
  if (Moving(now)) {
    return 1;
  }
  if (!activity_end_) {
    return 0;
  }
  const std::int64_t held = now - *activity_end_;
  if (held <= kHold) {
    return 1;
  }
  const double fade = timing_.fade_ms * kMicrosPerMs;
  const double faded = static_cast<double>(held - kHold) / fade;
  return fade > 0 && faded < 1 ? 1 - faded : 0;
}

bool Scroller::Animating(std::int64_t now) const {
  if (Moving(now)) {
    return true;
  }
  return activity_end_ && now - *activity_end_ >= kHold &&
         IndicatorOpacity(now) > 0;
}

std::optional<std::int64_t> Scroller::NextDeadline(std::int64_t now) const {
  if (activity_end_ && now < *activity_end_ + kHold) {
    return *activity_end_ + kHold;
  }
  return std::nullopt;
}

}  // namespace solibre::display
