// `After`'s queue: functions to run once a delay has passed (toolkit-demo R55).
#ifndef SOLIBRE_TOOLKIT_CORE_TIMERS_H_
#define SOLIBRE_TOOLKIT_CORE_TIMERS_H_

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <utility>
#include <vector>

#include "ports.h"

namespace solibre::toolkit::detail {

/// Names one timer for as long as the queue lives: no two timers of a queue
/// ever have the same one, so a handle of a timer that has gone names no other.
class TimerHandle {
 public:
  auto operator<=>(const TimerHandle &) const = default;

 private:
  friend class Timers;
  TimerHandle(TimePoint at, std::uint64_t serial) : at_(at), serial_(serial) {}

  TimePoint at_;
  std::uint64_t serial_;
};

class Timers {
 public:
  /// A queue that reads the time from `clock`, which outlives it.
  explicit Timers(Clock &clock) : clock_(&clock) {}

  /// Runs `function` once `delay` has passed from now; the handle names the
  /// timer for `Cancel`.
  TimerHandle After(std::chrono::milliseconds delay,
                    std::function<void()> function);

  /// Stops the timer `handle` names from running. Does nothing when it has run,
  /// was taken out by `TakeDue` or was cancelled already. The cost is that of
  /// `After`: a keyed lookup, never a scan (status-bar-timer-cancel Q1).
  void Cancel(const TimerHandle &handle);

  /// How many functions wait.
  [[nodiscard]] std::size_t Waiting() const { return queue_.size(); }

  /// The earliest deadline, if any function waits.
  [[nodiscard]] std::optional<TimePoint> Next() const;

  /// The functions whose time has come, in the order of their deadlines (ties
  /// in the order they were set), taken out of the queue.
  [[nodiscard]] std::vector<std::function<void()>> TakeDue();

 private:
  Clock *clock_;
  std::uint64_t serial_ = 0;
  std::map<TimerHandle, std::function<void()>> queue_;
};

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_CORE_TIMERS_H_
