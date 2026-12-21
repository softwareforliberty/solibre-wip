#include "service/sys/log.h"

#include <unistd.h>

#include <string>
#include <string_view>

namespace solibre::pinned_places::service {

void StderrLog::Line(std::string_view text) {
  std::string line(text);
  line += '\n';
  // A line that can't be logged has nowhere left to be reported.
  static_cast<void>(::write(STDERR_FILENO, line.data(), line.size()));
}

}  // namespace solibre::pinned_places::service
