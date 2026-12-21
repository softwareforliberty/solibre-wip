#include "core/backoff.h"

#include <algorithm>

namespace solibre::pinned_places {

Backoff::Backoff(double first_ms, double cap_ms)
    : first_(first_ms), cap_(cap_ms), next_(first_ms) {}

double Backoff::Next() {
  const double wait = next_;
  next_ = std::min(next_ * 2, cap_);
  return wait;
}

void Backoff::Reset() { next_ = first_; }

}  // namespace solibre::pinned_places
