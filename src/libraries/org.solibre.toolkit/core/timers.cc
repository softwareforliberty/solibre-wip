#include "timers.h"

#include <chrono>
#include <functional>
#include <optional>
#include <utility>
#include <vector>

#include "ports.h"

namespace solibre::toolkit::detail {

void Timers::After(std::chrono::milliseconds delay,
                   std::function<void()> function) {
  queue_.emplace(std::pair{clock_->Now() + delay, serial_++},
                 std::move(function));
}

std::optional<TimePoint> Timers::Next() const {
  if (queue_.empty()) {
    return std::nullopt;
  }
  return queue_.begin()->first.first;
}

std::vector<std::function<void()>> Timers::TakeDue() {
  std::vector<std::function<void()>> due;
  const TimePoint now = clock_->Now();
  while (!queue_.empty() && queue_.begin()->first.first <= now) {
    due.push_back(std::move(queue_.begin()->second));
    queue_.erase(queue_.begin());
  }
  return due;
}

}  // namespace solibre::toolkit::detail
