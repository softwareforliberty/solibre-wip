// Motion (R43 to R46): the easings, the mixing of colours and numbers, and
// the `Animator`, which keeps each window's transitions and animations, one
// for each node and property, and the colours of a control's states, and says
// what each shows at a time. Times are the worker's clock's, in microseconds.
// Pure.
#ifndef SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_MOTION_H_
#define SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_MOTION_H_

#include <cstdint>
#include <map>
#include <optional>
#include <utility>
#include <vector>

#include "drawing/colour.h"
#include "drawing/geometry.h"
#include "drawing/theme.h"
#include "layout.h"
#include "protocol/app.h"
#include "scene/values.h"
#include "scene_tree.h"

namespace solibre::display {

/// R45's easing of a share of the time from 0 to 1, as a share of the way
/// from 0 to 1: CSS's `linear`, `ease-in`, `ease-out` and `ease-in-out`
/// cubic Béziers. A share outside the run holds an end.
[[nodiscard]] double Ease(protocol::app::Easing easing, double progress);

/// The colour `amount` of the way from `from` to `to`, each channel (alpha
/// included) rounded to the nearest.
[[nodiscard]] Colour Mix(const Colour &from, const Colour &to, double amount);

/// The number `amount` of the way from `from` to `to`.
[[nodiscard]] double Mix(double from, double to, double amount);

/// What a colour end of a motion is resolved against.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain pair that one call reads.
struct MotionStyle {
  const Theme *theme = nullptr;
  Variant variant = Variant::kLight;
};

/// An animation that ended, for the owner of the tree to drop (`EndAnimation`).
struct EndedMotion {
  NodeId node = 0;
  protocol::app::Property property = protocol::app::Property::kFill;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

class Animator {
 public:
  /// A commit's changes at `now`: a property with a transition that changed
  /// starts to move from what was shown (and one that an animation moves
  /// changes nothing), an `animate` starts, a `stop-animation` and a removed
  /// node end theirs. `layout` is the latest one, which says what a
  /// percentage is a share of.
  void OnCommit(const Tree &tree, const ChangedWindow &changed,
                std::int64_t now, const MotionStyle &style,
                const Layout &layout);

  /// A window shown for the first time at `now`: every animation its nodes
  /// hold starts.
  void OnCreate(const Tree &tree, std::int64_t now, const MotionStyle &style);

  /// What a colour property shows at `now` when it moves, against `committed`,
  /// the colour the tree holds; nothing when nothing moves it.
  [[nodiscard]] std::optional<Colour> Shown(NodeId node,
                                            protocol::app::Property property,
                                            const Colour &committed,
                                            std::int64_t now,
                                            const MotionStyle &style) const;

  /// The same for a number (`opacity`).
  [[nodiscard]] std::optional<double> Shown(NodeId node,
                                            protocol::app::Property property,
                                            double committed,
                                            std::int64_t now) const;

  /// The same for `offset`, in units: both its ends are resolved against
  /// `basis` now, so they may mix units and percentages and follow a layout
  /// that changed since they began.
  [[nodiscard]] std::optional<PointF> Shown(NodeId node,
                                            protocol::app::Property property,
                                            const scene::OffsetPair &committed,
                                            const SizeD &basis,
                                            std::int64_t now) const;

  /// The colour of a control's state `slot` (one of a node's colours) that
  /// follows `target`: it moves to a new target over `duration_ms`, eased
  /// out (R43), and the first target is shown at once.
  [[nodiscard]] Colour ShownColour(NodeId node, int slot, const Colour &target,
                                   std::int64_t now, double duration_ms);

  /// The place of a switch's knob, from 0 at the track's start to 1 at its
  /// end, that follows `target`: it moves to a new target over `duration_ms`,
  /// eased out as a state colour does, and the first target is shown at once
  /// (system-settings R11).
  [[nodiscard]] double ShownPlace(NodeId node, double target, std::int64_t now,
                                  double duration_ms);

  /// Whether anything moves at `now`: a transition, an animation, a state
  /// colour or a knob.
  [[nodiscard]] bool Running(std::int64_t now) const;

  /// The animations that ended by `now` (a last run done, or a duration of 0
  /// at the commit that added it), each once; the transitions and state
  /// colours that ended are forgotten.
  [[nodiscard]] std::vector<EndedMotion> Ended(std::int64_t now);

  /// A variant change moves nothing: every transition and state colour jumps
  /// to its end. Animations go on.
  void Snap();

 private:
  // One transition or animation of one property.
  struct Motion {
    bool animation = false;
    scene::AnimatedValue from;
    scene::AnimatedValue to;
    std::int64_t start = 0;
    std::int64_t duration = 0;
    protocol::app::Easing easing = protocol::app::Easing::kLinear;
    std::uint16_t repeat = 0;
    bool alternate = false;
  };
  // One colour of a control that follows its state.
  struct Track {
    Colour from;
    Colour to;
    std::int64_t start = 0;
    std::int64_t duration = 0;
  };
  // One knob that follows its switch's state.
  struct PlaceTrack {
    double from = 0;
    double to = 0;
    std::int64_t start = 0;
    std::int64_t duration = 0;
  };
  using Key = std::pair<NodeId, protocol::app::Property>;

  [[nodiscard]] const Motion *Find(NodeId node,
                                   protocol::app::Property property) const;
  /// A motion that is running at `now`, and how far along its easing it is.
  struct Playing {
    const Motion *motion;
    double eased;
  };
  [[nodiscard]] std::optional<Playing> RunningAt(
      NodeId node, protocol::app::Property property, std::int64_t now) const;
  void StartTransition(const Node &node, NodeId id, const OldValue &old,
                       std::int64_t now, const MotionStyle &style,
                       const Layout &layout);
  void StartAnimation(const Node &node, NodeId id,
                      protocol::app::Property property, std::int64_t now,
                      const MotionStyle &style);
  void Retain(const Tree &tree);

  std::map<Key, Motion> motions_;
  std::map<std::pair<NodeId, int>, Track> tracks_;
  std::map<NodeId, PlaceTrack> places_;
  std::vector<EndedMotion> ended_;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_MOTION_H_
