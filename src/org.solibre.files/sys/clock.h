// Files' clock over the kernel's steady one (desktop R55): the time of a click.
#ifndef SOLIBRE_FILES_SYS_CLOCK_H_
#define SOLIBRE_FILES_SYS_CLOCK_H_

#include <cstdint>

#include "core/files_ports.h"

namespace solibre::files {

class SysClock final : public Clock {
 public:
  /// Milliseconds on `std::chrono::steady_clock`.
  [[nodiscard]] std::int64_t NowMs() override;
};

}  // namespace solibre::files

#endif  // SOLIBRE_FILES_SYS_CLOCK_H_
