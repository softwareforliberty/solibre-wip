// What the core does when a helper's connection ends (seat-helper-split R15 to
// R17): a stop or a crash, the second an undecided end waits, and the times
// the tries to connect have, from the core's start and from a crash. Pure.
#ifndef SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_HELPER_STATE_H_
#define SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_HELPER_STATE_H_

#include <optional>

namespace solibre::display {

/// How a helper's connection ended.
enum class HelperEnd { kStop, kCrash };

/// The spec's rule: a connection that ended after `stopping`, or while the
/// helper process still runs, is a stop, which the helper ended itself; any
/// other end is a crash.
[[nodiscard]] constexpr HelperEnd JudgeEnd(bool stopping, bool process_ended) {
  return !stopping && process_ended ? HelperEnd::kCrash : HelperEnd::kStop;
}

/// One helper link's times, all in milliseconds from any fixed start.
class HelperState {
 public:
  /// What `Ended` makes of an end that was found.
  enum class EndedAs { kStop, kUndecided };

  /// The time the first tries have from the core's start (R15).
  static constexpr double kStartMs = 10000;
  /// The time the tries have from a crash (R17).
  static constexpr double kCrashMs = 5000;
  /// A fixed step between two tries (R15).
  static constexpr double kEveryMs = 100;
  /// How long an end without `stopping` waits for the helper process to end
  /// before it is judged a stop.
  static constexpr double kUndecidedMs = 1000;

  /// Opens R15's 10 seconds from the core's start, the same time for both
  /// links, and the first try.
  void Start(double started_at) {
    give_up_at_ = started_at + kStartMs;
    next_ = started_at;
  }

  /// After this a crash is survived. Before it, any end is a stop (R16).
  void Survive() { survive_ = true; }

  /// An end of the connection was found, `stopping` having arrived or not.
  /// Always a stop before `Survive()` or with `stopping`; otherwise it is
  /// undecided, for `kUndecidedMs` from `now`.
  [[nodiscard]] EndedAs Ended(bool stopping, double now) {
    if (stopping || !survive_) {
      return EndedAs::kStop;
    }
    undecided_until_ = now + kUndecidedMs;
    return EndedAs::kUndecided;
  }

  /// When the undecided end is judged, if one is.
  [[nodiscard]] std::optional<double> UndecidedUntil() const {
    return undecided_until_;
  }

  /// The undecided end is judged: the helper process ended, or the second ran
  /// out. A crash opens R17's 5 seconds, and the first try is due now.
  [[nodiscard]] HelperEnd Judged(bool process_ended, double now) {
    undecided_until_.reset();
    const HelperEnd end = JudgeEnd(false, process_ended);
    if (end == HelperEnd::kCrash) {
      give_up_at_ = now + kCrashMs;
      next_ = now;
    }
    return end;
  }

  /// When the next try is due, while the helper is not connected.
  [[nodiscard]] std::optional<double> NextTry() const { return next_; }

  /// A try failed with `error`: the errno to give up with once the time from
  /// the start or from the crash is spent (R15, R17); otherwise the next try
  /// is scheduled.
  [[nodiscard]] std::optional<int> TryFailed(double now, int error) {
    if (now + kEveryMs > give_up_at_) {
      next_.reset();
      return error;
    }
    next_ = now + kEveryMs;
    return std::nullopt;
  }

  /// The helper is connected: no more tries.
  void Connected() { next_.reset(); }

 private:
  bool survive_ = false;
  double give_up_at_ = 0;
  std::optional<double> next_;
  std::optional<double> undecided_until_;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_HELPER_STATE_H_
