#include "steady_clock.h"

#include <chrono>

#include "core/ports.h"

namespace solibre::toolkit::detail {

TimePoint SteadyClock::Now() { return std::chrono::steady_clock::now(); }

}  // namespace solibre::toolkit::detail
