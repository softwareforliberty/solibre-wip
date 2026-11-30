#include "clock.h"

#include <chrono>
#include <cstdint>

namespace solibre::files {

std::int64_t SysClock::NowMs() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(
             std::chrono::steady_clock::now().time_since_epoch())
      .count();
}

}  // namespace solibre::files
