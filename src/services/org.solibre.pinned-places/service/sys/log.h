// The service's log: one line to the kernel log, through the standard error.
#ifndef SOLIBRE_PINNED_PLACES_SERVICE_SYS_LOG_H_
#define SOLIBRE_PINNED_PLACES_SERVICE_SYS_LOG_H_

#include <string_view>

#include "service/core/ports.h"

namespace solibre::pinned_places::service {

/// The `Log` port over the standard error: each line is one `write`, so lines
/// of the service and of its neighbours never mix. Made once in `main.cc` and
/// passed to every part that logs.
class StderrLog final : public Log {
 public:
  void Line(std::string_view text) override;
};

}  // namespace solibre::pinned_places::service

#endif  // SOLIBRE_PINNED_PLACES_SERVICE_SYS_LOG_H_
