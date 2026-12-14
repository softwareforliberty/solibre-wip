// A wait that doubles up to a cap. Pure; no system call.
#ifndef SOLIBRE_CONFIG_CORE_BACKOFF_H_
#define SOLIBRE_CONFIG_CORE_BACKOFF_H_

#include <algorithm>

namespace solibre::config {

/// The wait before the next try, in milliseconds: `first` at first, then
/// doubling each time up to `cap`. The library's reconnect (R16) and the
/// service's retries of a failed write or read (R40, R41) use it.
class Backoff {
 public:
  Backoff(double first_ms, double cap_ms)
      : first_(first_ms), cap_(cap_ms), next_(first_ms) {}

  /// The current wait, and doubles it for the next call.
  double Next() {
    const double wait = next_;
    next_ = std::min(next_ * 2, cap_);
    return wait;
  }

  /// Goes back to the first wait, once a try has succeeded.
  void Reset() { next_ = first_; }

 private:
  double first_;
  double cap_;
  double next_;
};

}  // namespace solibre::config

#endif  // SOLIBRE_CONFIG_CORE_BACKOFF_H_
