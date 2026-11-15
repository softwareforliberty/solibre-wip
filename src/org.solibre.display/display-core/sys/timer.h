// A `timerfd` for one helper link's next try and undecided end (R15 to R17),
// which the loop watches.
#ifndef SOLIBRE_DISPLAY_DISPLAY_CORE_SYS_TIMER_H_
#define SOLIBRE_DISPLAY_DISPLAY_CORE_SYS_TIMER_H_

#include <expected>
#include <utility>

#include "kit/unique_fd.h"

namespace solibre::display {

class Timer {
 public:
  /// A timer that is not armed, or the errno when it cannot be made.
  [[nodiscard]] static std::expected<Timer, int> Create();

  /// Fires once, `milliseconds` from now, and at least 1 millisecond from now.
  /// Arming an armed timer moves its time.
  void Arm(double milliseconds) const;
  /// Reads what the timer holds, so that it is not readable again.
  void Clear() const;

  [[nodiscard]] int Fd() const { return fd_.Get(); }

 private:
  explicit Timer(kit::UniqueFd fd) : fd_(std::move(fd)) {}

  kit::UniqueFd fd_;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_CORE_SYS_TIMER_H_
