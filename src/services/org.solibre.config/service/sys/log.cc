#include "service/sys/log.h"

#include <unistd.h>

#include <string>

namespace solibre::config {

void StderrLog::Line(const std::string &text) {
  const std::string line = text + '\n';
  // A line that can't be logged has nowhere left to be reported.
  static_cast<void>(::write(STDERR_FILENO, line.data(), line.size()));
}

}  // namespace solibre::config
