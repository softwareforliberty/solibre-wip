// The monotonic clock, in milliseconds.
#ifndef SOLIBRE_SERVICE_KIT_KIT_CLOCK_H_
#define SOLIBRE_SERVICE_KIT_KIT_CLOCK_H_

#include <time.h>

namespace solibre::kit {

inline constexpr double kMillisecondsPerSecond = 1000.0;
inline constexpr double kNanosecondsPerMillisecond = 1.0e6;

/// Milliseconds since an arbitrary point, never going back.
inline double NowMs() {
  timespec now{};
  ::clock_gettime(CLOCK_MONOTONIC, &now);
  return static_cast<double>(now.tv_sec) * kMillisecondsPerSecond +
         static_cast<double>(now.tv_nsec) / kNanosecondsPerMillisecond;
}

}  // namespace solibre::kit

#endif  // SOLIBRE_SERVICE_KIT_KIT_CLOCK_H_
