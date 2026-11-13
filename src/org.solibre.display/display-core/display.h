// The display core's composition: its files, the helper, the screen, the
// input and the loop, wired together (R9 to R20, R29 to R31).
#ifndef SOLIBRE_DISPLAY_DISPLAY_CORE_DISPLAY_H_
#define SOLIBRE_DISPLAY_DISPLAY_CORE_DISPLAY_H_

#include <optional>
#include <string>

namespace solibre::display {

/// Runs the core until SIGTERM, which gives nothing, or a fatal error, which
/// gives its message, for `main` to print and to exit 1 with (R20).
std::optional<std::string> RunDisplay();

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_CORE_DISPLAY_H_
