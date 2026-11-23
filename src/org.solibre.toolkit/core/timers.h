// `After`'s queue: functions to run once a delay has passed (toolkit-demo R55).
#ifndef SOLIBRE_TOOLKIT_CORE_TIMERS_H_
#define SOLIBRE_TOOLKIT_CORE_TIMERS_H_

#include <chrono>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <utility>
#include <vector>

#include "ports.h"

namespace solibre::toolkit::detail {

class Timers {
 public:
  /// A queue that reads the time from `clock`, which outlives it.
  explicit Timers(Clock &clock) : clock_(&clock) {}

  /// Runs `function` once `delay` has passed from now.
  void After(std::chrono::milliseconds delay, std::function<void()> function);

  /// The earliest deadline, if any function waits.
  [[nodiscard]] std::optional<TimePoint> Next() const;

  /// The functions whose time has come, in the order of their deadlines (ties
  /// in the order they were set), taken out of the queue.
  [[nodiscard]] std::vector<std::function<void()>> TakeDue();

 private:
  Clock *clock_;
  std::uint64_t serial_ = 0;
  std::map<std::pair<TimePoint, std::uint64_t>, std::function<void()>> queue_;
};

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_CORE_TIMERS_H_
