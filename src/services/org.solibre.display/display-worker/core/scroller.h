// The offset of one scroll or list node (R38 to R40): a wheel's eased notches,
// a finger's and a continuous source's amounts at once, the glide after a
// finger lifts, and the show and fade of the indicator. Times are the
// worker's clock's, in microseconds; lengths are units. Pure.
#ifndef SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_SCROLLER_H_
#define SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_SCROLLER_H_

#include <cstdint>
#include <optional>
#include <vector>

#include "protocol/worker.h"

namespace solibre::display {

/// A wheel notch is 120 of `dy` and moves the content 48 units (R38).
inline constexpr double kWheelNotch = 120;
inline constexpr double kWheelNotchUnits = 48;

/// The theme's `motion.scroll` and `motion.fade`, which a scroller has until
/// it is given the theme's.
inline constexpr double kDefaultEaseMs = 160;
inline constexpr double kDefaultFadeMs = 200;

/// The durations the theme gives a scroller, in milliseconds:
/// `motion.scroll` and `motion.fade`.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// Plain values that the owner sets.
struct ScrollTiming {
  double ease_ms = kDefaultEaseMs;
  double fade_ms = kDefaultFadeMs;
};

/// The thumb of an indicator or a scroll bar: its top below the node's top,
/// and its length, in units.
struct ThumbBox {
  double top = 0;
  double length = 0;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// The spec's Thumb: as long as the node's height times the share of the
/// content shown, at least 24 units but never longer than the node, its top
/// below the node's top by the node's height less its length, times the
/// offset, divided by the content's height less the node's. A content no
/// taller than the node has a thumb as long as the node, at its top.
[[nodiscard]] ThumbBox Thumb(double node_height, double content_height,
                             double offset);

/// `Thumb` on a track `track` units long, from the node's top: its length is
/// that share of the track, and it goes to the track's end.
[[nodiscard]] ThumbBox ThumbIn(double track, double node_height,
                               double content_height, double offset);

class Scroller {
 public:
  /// How long the indicator is held after the content stops, in
  /// microseconds (R40).
  static constexpr std::int64_t kHold = 800'000;

  /// A held press in the track pages again after this, and then at this
  /// interval, in microseconds (R75); a page is the node's height less this
  /// many units.
  static constexpr std::int64_t kRepeatDelay = 500'000;
  static constexpr std::int64_t kRepeatEvery = 100'000;
  static constexpr double kPageLess = 48;

  /// The node's height and the content's, at `now`: the offset is held from 0
  /// to the content's height less the node's, and a motion under way carries
  /// on within the new range.
  void SetExtent(double node_height, double content_height, std::int64_t now);

  /// The track of the scroll bar stops `units` short of the node's end, where
  /// a two-way view's other bar is (R21). The offset's range, a page and a
  /// reveal still use the whole node.
  void SetCorner(double units) { corner_ = units; }

  /// Scrolls the content by `units` at once, within the range (a text area's
  /// auto-scroll while a press is held outside it).
  void ScrollBy(double units, std::int64_t now);

  /// The content above what is shown changed height by `units` (text-editor
  /// R45): the offset, and the target of an ease or a glide under way, move
  /// with it, so the shown text stays put, whatever the range allows now.
  void Shift(double units, std::int64_t now);

  /// The theme's durations.
  void SetTiming(const ScrollTiming &timing);

  /// The content's offset at `now`, from 0 to the content's height less the
  /// node's.
  [[nodiscard]] double Offset(std::int64_t now) const;

  /// The content's height less the node's, or 0.
  [[nodiscard]] double MaxOffset() const;

  /// Whether a scroll by `dy` (its sign alone) can move the content at `now`:
  /// the content is not at the end that `dy` goes to, which for an eased
  /// scroll is where it is going.
  [[nodiscard]] bool CanMove(std::int32_t dy, std::int64_t now) const;

  /// The content's height as last set, 0 before it is.
  [[nodiscard]] double Content() const { return content_; }

  /// Takes a new extent as `SetExtent` does, keeping the point at the node's
  /// middle at the same share of the content (R23). A glide, an ease, a thumb
  /// drag or a held page under way ends.
  void KeepCenter(double node_height, double content_height, std::int64_t now);

  /// A scroll event of `source` at `now`. A wheel's `dy` is in 120ths of a
  /// notch and eases to a target that a further notch adds to; a finger's and
  /// a continuous source's `dy` are in points (1/256 unit) and move the offset
  /// at once. A finger's `stop` starts the glide when it was moving at least
  /// 100 units per second over its last 100 ms (R39). Any event stops a glide.
  void OnScroll(protocol::worker::ScrollSource source, std::int32_t dy,
                bool stop, std::int64_t now);

  /// Stops a glide where it is at `now` (a press in the node, R39).
  void StopGlide(std::int64_t now);

  /// Scrolls the content, at once, the least that shows the rectangle from
  /// `top` to `bottom` (units from the content's top) in the node: not at all
  /// when it shows; to its top when it is taller than the node. A motion
  /// under way ends (R41).
  void Reveal(double top, double bottom, std::int64_t now);

  /// The pointer is over the scroll bar's band, or has left it (R72).
  void SetBarOver(bool over, std::int64_t now);

  /// A left press on the thumb, at `y` units below the node's top (R74): a
  /// glide or an ease stops, and the point pressed stays under the pointer
  /// as `DragTo` follows it until `EndDrag`.
  void BeginDrag(double y, std::int64_t now);
  void DragTo(double y, std::int64_t now);
  void EndDrag(std::int64_t now);
  [[nodiscard]] bool Dragging() const { return dragging_; }

  /// A left press in the track at `y` units below the node's top (R75): a page
  /// toward it, eased as a wheel notch is. Held 500 ms it pages again every
  /// 100 ms (`OnTime`) until the thumb covers `y`, which `PageTo` moves, or
  /// `EndPage`.
  void BeginPage(double y, std::int64_t now);
  void PageTo(double y);
  void EndPage(std::int64_t now);

  /// The time has come to `now`: a held press pages again if it is due.
  void OnTime(std::int64_t now);

  /// How much of the scroll bar shows at `now`, from 0 to 1: all of it while
  /// the pointer is over it or a press holds, and for 800 ms after, then
  /// fading out over `motion.fade` (R72).
  [[nodiscard]] double BarOpacity(std::int64_t now) const;

  /// How much of the indicator shows at `now`, from 0 to 1: all of it while
  /// the content moves and for 800 ms after, then fading out over
  /// `motion.fade` (R40).
  [[nodiscard]] double IndicatorOpacity(std::int64_t now) const;

  /// Whether something moves or fades at `now`, so frames come every 16 ms.
  [[nodiscard]] bool Animating(std::int64_t now) const;

  /// When the indicator next starts to fade, while it is held after a move.
  [[nodiscard]] std::optional<std::int64_t> NextDeadline(
      std::int64_t now) const;

 private:
  // NOLINTBEGIN(misc-non-private-member-variables-in-classes)
  // Plain records that the scroller alone reads.
  /// A wheel's ease from where the content was to a target.
  struct WheelEase {
    double from = 0;
    double target = 0;
    std::int64_t start = 0;
    std::int64_t end = 0;
  };
  /// The glide: from `from` at `speed` units per second (signed), over
  /// `distance` units, lasting to `end`.
  struct Glide {
    double from = 0;
    double speed = 0;
    double distance = 0;
    std::int64_t start = 0;
    std::int64_t end = 0;
  };
  [[nodiscard]] static double GlideSpeed(const Glide &glide, std::int64_t now);
  /// A finger's movement, in units, at a time.
  struct Sample {
    std::int64_t time = 0;
    double units = 0;
  };
  // NOLINTEND(misc-non-private-member-variables-in-classes)

  /// Starts a glide from `from` at `speed` units per second (signed), when it
  /// is at least 20 and the content has room to go that way.
  void StartGlide(double from, double speed, std::int64_t now);

  /// Whether an ease or a glide is under way at `now`.
  [[nodiscard]] bool Moving(std::int64_t now) const;

  /// Holds what moves at `now` as the resting offset, ending an ease or a
  /// glide.
  void Settle(std::int64_t now);

  /// Moves the content by `units` at once, remembering when it moved.
  void MoveBy(double units, std::int64_t now);

  /// A finger's lift: the glide it leaves, from the speed of its last 100 ms.
  void Lift(std::int64_t now);

  /// Eases the content `units` further than it is going (R38, R75).
  void EaseBy(double units, std::int64_t now);

  /// A press on the bar ended at `now`.
  void ReleaseBar(std::int64_t now);

  /// How much of what last showed until `end` shows at `now`.
  [[nodiscard]] double Fade(const std::optional<std::int64_t> &end,
                            std::int64_t now) const;

  /// Whether a press in the track at `page_y_` still has a page to make: the
  /// thumb at the offset the content is going to does not cover it.
  [[nodiscard]] bool WantsPage(std::int64_t now) const;

  /// Pages once toward `page_y_`.
  void PageOnce(std::int64_t now);

  /// The offset the content is going to: an ease's target, or where it is.
  [[nodiscard]] double Target(std::int64_t now) const;

  /// The bar's track: the node less the corner.
  [[nodiscard]] double Track() const;
  /// The thumb on that track, at `offset`.
  [[nodiscard]] ThumbBox ThumbAt(double offset) const {
    return ThumbIn(Track(), node_, content_, offset);
  }

  double node_ = 0;
  double content_ = 0;
  double corner_ = 0;
  double offset_ = 0;
  ScrollTiming timing_;
  std::optional<WheelEase> ease_;
  std::optional<Glide> glide_;
  std::vector<Sample> samples_;
  /// When the content last moved or will stop moving.
  std::optional<std::int64_t> activity_end_;
  /// The scroll bar: whether the pointer is over it, whether a press holds it
  /// (a drag or a page), and when neither last held.
  bool bar_over_ = false;
  bool bar_held_ = false;
  std::optional<std::int64_t> bar_end_;
  /// A drag: whether it holds, and how far below the thumb's top the press
  /// was.
  bool dragging_ = false;
  double grab_ = 0;
  /// A held press in the track: where the pointer is, and when it pages next.
  bool paging_ = false;
  double page_y_ = 0;
  std::int64_t page_due_ = 0;
};

/// A scroll event of `source` over two axes: `dx` scrolls `across`, which may
/// be null, and `dy` `down`, each as `Scroller::OnScroll` does. An axis with
/// nothing to move is left alone, as a zero would end its ease; a `stop` goes
/// to both.
void ScrollBothWays(Scroller *across, Scroller &down,
                    protocol::worker::ScrollSource source, std::int32_t dx,
                    std::int32_t dy, bool stop, std::int64_t now);

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_SCROLLER_H_
