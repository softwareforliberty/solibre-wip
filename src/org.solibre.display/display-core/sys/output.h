// The core's messages: one line on standard error, which the kernel log
// receives (R9, R11).
#ifndef SOLIBRE_DISPLAY_DISPLAY_CORE_SYS_OUTPUT_H_
#define SOLIBRE_DISPLAY_DISPLAY_CORE_SYS_OUTPUT_H_

#include <unistd.h>

#include <string>

namespace solibre::display {

/// Writes `line` and a newline to standard error, in one write so that the
/// kernel log takes them as one line.
inline void PrintError(const std::string &line) {
  const std::string text = line + '\n';
  // A line that cannot be written has nowhere else to go.
  static_cast<void>(::write(STDERR_FILENO, text.data(), text.size()));
}

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_CORE_SYS_OUTPUT_H_
