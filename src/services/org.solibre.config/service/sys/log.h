// The service's log: one line to the kernel log, through the standard error.
#ifndef SOLIBRE_CONFIG_SERVICE_SYS_LOG_H_
#define SOLIBRE_CONFIG_SERVICE_SYS_LOG_H_

#include <string>

#include "service/core/ports.h"

namespace solibre::config {

/// The `Log` port over the standard error: each line is one `write`, so lines
/// of the service and of its neighbours never mix. Made once in `main.cc` and
/// passed to every part that logs.
class StderrLog : public Log {
 public:
  void Line(const std::string &text) override;
};

}  // namespace solibre::config

#endif  // SOLIBRE_CONFIG_SERVICE_SYS_LOG_H_
