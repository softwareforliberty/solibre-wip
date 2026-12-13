// The toolkit's clock over the kernel's steady one (toolkit-demo R55). It holds
// no rule of the loop.
#ifndef SOLIBRE_TOOLKIT_SYS_STEADY_CLOCK_H_
#define SOLIBRE_TOOLKIT_SYS_STEADY_CLOCK_H_

#include "core/ports.h"

namespace solibre::toolkit::detail {

class SteadyClock final : public Clock {
 public:
  /// The steady clock's time now.
  [[nodiscard]] TimePoint Now() override;
};

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_SYS_STEADY_CLOCK_H_
