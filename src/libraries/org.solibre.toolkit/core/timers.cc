#include "timers.h"

#include <chrono>
#include <functional>
#include <optional>
#include <utility>
#include <vector>

#include "ports.h"

namespace solibre::toolkit::detail {

TimerHandle Timers::After(std::chrono::milliseconds delay,
                          std::function<void()> function) {
  const TimerHandle handle(clock_->Now() + delay, serial_++);
  queue_.emplace(handle, std::move(function));
  return handle;
}

void Timers::Cancel(const TimerHandle &handle) { queue_.erase(handle); }

std::optional<TimePoint> Timers::Next() const {
  if (queue_.empty()) {
    return std::nullopt;
  }
  return queue_.begin()->first.at_;
}

std::vector<std::function<void()>> Timers::TakeDue() {
  std::vector<std::function<void()>> due;
  const TimePoint now = clock_->Now();
  while (!queue_.empty() && queue_.begin()->first.at_ <= now) {
    due.push_back(std::move(queue_.begin()->second));
    queue_.erase(queue_.begin());
  }
  return due;
}

}  // namespace solibre::toolkit::detail
