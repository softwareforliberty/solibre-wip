// A clock for the tests of the core's system calls: the monotonic time, in
// milliseconds, to measure how long a call took.
#ifndef SOLIBRE_DISPLAY_TESTS_MONOTONIC_MS_H_
#define SOLIBRE_DISPLAY_TESTS_MONOTONIC_MS_H_

#include <chrono>

namespace solibre::display {

/// The monotonic clock's time, in milliseconds from any fixed start.
inline double MonotonicMs() {
  const auto now = std::chrono::steady_clock::now().time_since_epoch();
  return std::chrono::duration<double, std::milli>(now).count();
}

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_TESTS_MONOTONIC_MS_H_
