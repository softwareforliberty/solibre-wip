#include "motion.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iterator>
#include <map>
#include <optional>
#include <utility>
#include <variant>
#include <vector>

#include "drawing/colour.h"
#include "drawing/geometry.h"
#include "layout.h"
#include "protocol/app.h"
#include "scene/values.h"
#include "scene_tree.h"
#include "tokens.h"

namespace solibre::display {
namespace {

using protocol::app::Easing;
using protocol::app::Property;
using scene::AnimatedValue;
using scene::ColourValue;
using scene::OffsetPair;

constexpr double kHalf = 0.5;
constexpr double kMicrosecondsPerMillisecond = 1000.0;
constexpr int kBisections = 40;
// CSS's control points for the eased curves: the start and the end ones.
constexpr double kEaseStart = 0.42;
constexpr double kEaseEnd = 0.58;
constexpr double kMaxChannel = 255.0;

// A cubic Bézier's control points, from (0, 0) to (1, 1).
struct Bezier {
  double x1 = 0;
  double y1 = 0;
  double x2 = 1;
  double y2 = 1;
};

Bezier BezierOf(Easing easing) {
  switch (easing) {
    case Easing::kEaseIn:
      return {.x1 = kEaseStart, .y1 = 0, .x2 = 1, .y2 = 1};
    case Easing::kEaseOut:
      return {.x1 = 0, .y1 = 0, .x2 = kEaseEnd, .y2 = 1};
    case Easing::kEaseInOut:
      return {.x1 = kEaseStart, .y1 = 0, .x2 = kEaseEnd, .y2 = 1};
    case Easing::kLinear:
      break;
  }
  return {};
}

// One coordinate of the curve at `t`, from the control points `a` and `b`.
double Coordinate(double a, double b, double t) {
  const double s = 1 - t;
  return (3 * s * s * t * a) + (3 * s * t * t * b) + (t * t * t);
}

// A colour channel of the mix, rounded to the nearest, halves up.
std::uint8_t Channel(double from, double to, double amount) {
  const double mixed = std::floor(from + ((to - from) * amount) + kHalf);
  return static_cast<std::uint8_t>(std::clamp(mixed, 0.0, kMaxChannel));
}

// What a motion is at a time: how far through its run, as a share, and
// whether it has ended.
struct Sample {
  double progress = 1;
  bool ended = true;
};

Sample SampleAt(std::int64_t start, std::int64_t duration, bool animation,
                std::uint16_t repeat, bool alternate, std::int64_t now) {
  const std::int64_t elapsed = std::max<std::int64_t>(now - start, 0);
  if (duration <= 0) {
    return {};
  }
  const std::int64_t run = elapsed / duration;
  if (!animation) {
    return run >= 1 ? Sample{}
                    : Sample{.progress = static_cast<double>(elapsed) /
                                         static_cast<double>(duration),
                             .ended = false};
  }
  if (repeat != 0 && std::cmp_greater_equal(run, repeat)) {
    return {};
  }
  const double share =
      static_cast<double>(elapsed % duration) / static_cast<double>(duration);
  return {.progress = alternate && run % 2 == 1 ? 1 - share : share,
          .ended = false};
}

// A colour end, resolved now.
Colour ColourOf(const AnimatedValue &value, const MotionStyle &style) {
  const auto *colour = std::get_if<ColourValue>(&value);
  if (colour == nullptr) {
    return {.red = 0, .green = 0, .blue = 0, .alpha = 0};
  }
  if (colour->rgba) {
    return {.red = colour->rgba->red,
            .green = colour->rgba->green,
            .blue = colour->rgba->blue,
            .alpha = colour->rgba->alpha};
  }
  return style.theme == nullptr
             ? Colour{.red = 0, .green = 0, .blue = 0, .alpha = 0}
             : ResolveColour(*style.theme, style.variant, colour->name);
}

double NumberOf(const AnimatedValue &value) {
  const auto *number = std::get_if<double>(&value);
  return number == nullptr ? 0.0 : *number;
}

// An offset pair, resolved against `basis` into units.
PointF UnitsOf(const AnimatedValue &value, const SizeD &basis) {
  const auto *pair = std::get_if<OffsetPair>(&value);
  if (pair == nullptr) {
    return {};
  }
  return {.x = ResolveOffset(pair->x, basis.width),
          .y = ResolveOffset(pair->y, basis.height)};
}

}  // namespace

double Ease(Easing easing, double progress) {
  if (progress <= 0) {
    return 0;
  }
  if (progress >= 1) {
    return 1;
  }
  if (easing == Easing::kLinear) {
    return progress;
  }
  const Bezier curve = BezierOf(easing);
  double low = 0;
  double high = 1;
  for (int i = 0; i < kBisections; ++i) {
    const double middle = (low + high) * kHalf;
    if (Coordinate(curve.x1, curve.x2, middle) < progress) {
      low = middle;
    } else {
      high = middle;
    }
  }
  return Coordinate(curve.y1, curve.y2, (low + high) * kHalf);
}

Colour Mix(const Colour &from, const Colour &to, double amount) {
  return {.red = Channel(from.red, to.red, amount),
          .green = Channel(from.green, to.green, amount),
          .blue = Channel(from.blue, to.blue, amount),
          .alpha = Channel(from.alpha, to.alpha, amount)};
}

double Mix(double from, double to, double amount) {
  return from + ((to - from) * amount);
}

const Animator::Motion *Animator::Find(NodeId node, Property property) const {
  const auto found = motions_.find({node, property});
  return found == motions_.end() ? nullptr : &found->second;
}

void Animator::Retain(const Tree &tree) {
  std::erase_if(motions_, [&](const auto &entry) {
    return tree.Find(entry.first.first) == nullptr;
  });
  std::erase_if(tracks_, [&](const auto &entry) {
    return tree.Find(entry.first.first) == nullptr;
  });
  std::erase_if(places_, [&](const auto &entry) {
    return tree.Find(entry.first) == nullptr;
  });
}

void Animator::OnCommit(const Tree &tree, const ChangedWindow &changed,
                        std::int64_t now, const MotionStyle &style,
                        const Layout &layout) {
  Retain(tree);
  for (const NodeChange &change : changed.nodes) {
    const Node *node = tree.Find(change.node);
    if (node == nullptr) {
      continue;
    }
    for (const OldValue &old : change.old_values) {
      StartTransition(*node, change.node, old, now, style, layout);
    }
    for (const Property property : change.stopped) {
      motions_.erase({change.node, property});
    }
    for (const Property property : change.started) {
      StartAnimation(*node, change.node, property, now, style);
    }
  }
}

void Animator::OnCreate(const Tree &tree, std::int64_t now,
                        const MotionStyle &style) {
  for (const NodeId id : tree.Ids()) {
    const Node &node = *tree.Find(id);
    for (const auto &entry : node.animations) {
      StartAnimation(node, id, entry.first, now, style);
    }
  }
}

namespace {

// What a motion shows at `now` as a value that a new motion can start from,
// where `target` is what it was moving towards.
AnimatedValue ValueNow(const AnimatedValue &from, const AnimatedValue &target,
                       double eased, const MotionStyle &style,
                       const SizeD &basis) {
  if (std::holds_alternative<double>(from)) {
    return Mix(NumberOf(from), NumberOf(target), eased);
  }
  if (std::holds_alternative<OffsetPair>(from)) {
    const PointF start = UnitsOf(from, basis);
    const PointF end = UnitsOf(target, basis);
    return OffsetPair{
        .x = {.amount = Mix(start.x, end.x, eased), .percent = false},
        .y = {.amount = Mix(start.y, end.y, eased), .percent = false}};
  }
  const Colour mixed =
      Mix(ColourOf(from, style), ColourOf(target, style), eased);
  return ColourValue{.name = {},
                     .rgba = scene::Rgba{.red = mixed.red,
                                         .green = mixed.green,
                                         .blue = mixed.blue,
                                         .alpha = mixed.alpha}};
}

// What a state track shows at `now`: its end, or the eased mix of its ends.
template <typename TrackType>
auto TrackShown(const TrackType &track, std::int64_t now) {
  const std::int64_t elapsed = now - track.start;
  if (track.duration <= 0 || elapsed >= track.duration) {
    return track.to;
  }
  return Mix(track.from, track.to,
             Ease(Easing::kEaseOut, static_cast<double>(elapsed) /
                                        static_cast<double>(track.duration)));
}

// Starts a state track from what it shows at `now` towards `target`.
template <typename TrackType, typename Value>
void Retarget(TrackType &track, const Value &target, std::int64_t now,
              double duration_ms) {
  track.from = TrackShown(track, now);
  track.to = target;
  track.start = now;
  track.duration =
      static_cast<std::int64_t>(duration_ms * kMicrosecondsPerMillisecond);
}

}  // namespace

void Animator::StartTransition(const Node &node, NodeId id, const OldValue &old,
                               std::int64_t now, const MotionStyle &style,
                               const Layout &layout) {
  const auto spec = node.transitions.find(old.property);
  const Key key{id, old.property};
  const auto running = motions_.find(key);
  if (spec == node.transitions.end() ||
      (running != motions_.end() && running->second.animation)) {
    return;
  }
  const double milliseconds =
      ResolveDuration(*style.theme, spec->second.duration);
  Motion motion;
  motion.from = old.value;
  motion.start = now;
  motion.duration =
      static_cast<std::int64_t>(milliseconds * kMicrosecondsPerMillisecond);
  motion.easing = spec->second.easing;
  if (running != motions_.end()) {
    const Motion &before = running->second;
    const Sample sample =
        SampleAt(before.start, before.duration, false, 0, false, now);
    motion.from = sample.ended
                      ? old.value
                      : ValueNow(before.from, old.value,
                                 Ease(before.easing, sample.progress), style,
                                 layout.Basis(id).value_or(SizeD{}));
  }
  if (motion.duration <= 0) {
    motions_.erase(key);
    return;
  }
  motions_[key] = std::move(motion);
}

void Animator::StartAnimation(const Node &node, NodeId id, Property property,
                              std::int64_t now, const MotionStyle &style) {
  const auto spec = node.animations.find(property);
  const Key key{id, property};
  if (spec == node.animations.end()) {
    return;
  }
  const double milliseconds =
      ResolveDuration(*style.theme, spec->second.duration);
  Motion motion;
  motion.animation = true;
  motion.from = spec->second.from;
  motion.to = spec->second.to;
  motion.start = now;
  motion.duration =
      static_cast<std::int64_t>(milliseconds * kMicrosecondsPerMillisecond);
  motion.easing = spec->second.easing;
  motion.repeat = spec->second.repeat;
  motion.alternate = spec->second.alternate;
  if (motion.duration <= 0) {
    motions_.erase(key);
    ended_.push_back({.node = id, .property = property});
    return;
  }
  motions_[key] = std::move(motion);
}

std::optional<Animator::Playing> Animator::RunningAt(NodeId node,
                                                     Property property,
                                                     std::int64_t now) const {
  const Motion *motion = Find(node, property);
  if (motion == nullptr) {
    return std::nullopt;
  }
  const Sample sample =
      SampleAt(motion->start, motion->duration, motion->animation,
               motion->repeat, motion->alternate, now);
  if (sample.ended) {
    return std::nullopt;
  }
  return Playing{.motion = motion,
                 .eased = Ease(motion->easing, sample.progress)};
}

std::optional<Colour> Animator::Shown(NodeId node, Property property,
                                      const Colour &committed, std::int64_t now,
                                      const MotionStyle &style) const {
  const auto run = RunningAt(node, property, now);
  if (!run) {
    return std::nullopt;
  }
  const Motion &motion = *run->motion;
  const Colour to = motion.animation ? ColourOf(motion.to, style) : committed;
  return Mix(ColourOf(motion.from, style), to, run->eased);
}

std::optional<double> Animator::Shown(NodeId node, Property property,
                                      double committed,
                                      std::int64_t now) const {
  const auto run = RunningAt(node, property, now);
  if (!run) {
    return std::nullopt;
  }
  const Motion &motion = *run->motion;
  const double to = motion.animation ? NumberOf(motion.to) : committed;
  return Mix(NumberOf(motion.from), to, run->eased);
}

std::optional<PointF> Animator::Shown(NodeId node, Property property,
                                      const scene::OffsetPair &committed,
                                      const SizeD &basis,
                                      std::int64_t now) const {
  const auto run = RunningAt(node, property, now);
  if (!run) {
    return std::nullopt;
  }
  const Motion &motion = *run->motion;
  const PointF from = UnitsOf(motion.from, basis);
  const PointF to =
      motion.animation ? UnitsOf(motion.to, basis) : UnitsOf(committed, basis);
  return PointF{.x = Mix(from.x, to.x, run->eased),
                .y = Mix(from.y, to.y, run->eased)};
}

Colour Animator::ShownColour(NodeId node, int slot, const Colour &target,
                             std::int64_t now, double duration_ms) {
  const auto [found, inserted] = tracks_.try_emplace(
      {node, slot},
      Track{.from = target, .to = target, .start = now, .duration = 0});
  Track &track = found->second;
  if (!inserted && !(target == track.to)) {
    Retarget(track, target, now, duration_ms);
  }
  return TrackShown(track, now);
}

double Animator::ShownPlace(NodeId node, double target, std::int64_t now,
                            double duration_ms) {
  const auto [found, inserted] = places_.try_emplace(
      node,
      PlaceTrack{.from = target, .to = target, .start = now, .duration = 0});
  PlaceTrack &track = found->second;
  if (!inserted && target != track.to) {
    Retarget(track, target, now, duration_ms);
  }
  return TrackShown(track, now);
}

bool Animator::Running(std::int64_t now) const {
  const bool moving = std::ranges::any_of(motions_, [&](const auto &entry) {
    const Motion &motion = entry.second;
    return !SampleAt(motion.start, motion.duration, motion.animation,
                     motion.repeat, motion.alternate, now)
                .ended;
  });
  const auto moves = [&](const auto &entry) {
    return entry.second.duration > 0 &&
           now - entry.second.start < entry.second.duration;
  };
  return moving || std::ranges::any_of(tracks_, moves) ||
         std::ranges::any_of(places_, moves);
}

std::vector<EndedMotion> Animator::Ended(std::int64_t now) {
  std::vector<EndedMotion> ended = std::move(ended_);
  ended_.clear();
  for (auto it = motions_.begin(); it != motions_.end();) {
    const Motion &motion = it->second;
    const bool done = SampleAt(motion.start, motion.duration, motion.animation,
                               motion.repeat, motion.alternate, now)
                          .ended;
    if (done && motion.animation) {
      ended.push_back({.node = it->first.first, .property = it->first.second});
    }
    it = done ? motions_.erase(it) : std::next(it);
  }
  std::erase_if(tracks_, [&](const auto &entry) {
    const Track &track = entry.second;
    return track.duration > 0 && now - track.start >= track.duration;
  });
  std::erase_if(places_, [&](const auto &entry) {
    const PlaceTrack &track = entry.second;
    return track.duration > 0 && now - track.start >= track.duration;
  });
  return ended;
}

void Animator::Snap() {
  std::erase_if(motions_,
                [](const auto &entry) { return !entry.second.animation; });
  tracks_.clear();
  places_.clear();
}

}  // namespace solibre::display
