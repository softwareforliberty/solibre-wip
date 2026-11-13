// The monotonic clock, in milliseconds (R30).
#ifndef SOLIBRE_DISPLAY_DISPLAY_CORE_SYS_CLOCK_H_
#define SOLIBRE_DISPLAY_DISPLAY_CORE_SYS_CLOCK_H_

#include <time.h>

namespace solibre::display {

inline constexpr double kMillisecondsPerSecond = 1000.0;
inline constexpr double kNanosecondsPerMillisecond = 1.0e6;

/// Milliseconds since an arbitrary point, never going back.
inline double NowMs() {
  timespec now{};
  ::clock_gettime(CLOCK_MONOTONIC, &now);
  return static_cast<double>(now.tv_sec) * kMillisecondsPerSecond +
         static_cast<double>(now.tv_nsec) / kNanosecondsPerMillisecond;
}

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_CORE_SYS_CLOCK_H_
