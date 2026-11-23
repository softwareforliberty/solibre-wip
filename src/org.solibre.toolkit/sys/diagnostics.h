// What the toolkit says of a failure it cannot hand back: a line on standard
// error, so that an app's log shows why its connection ended (toolkit-demo
// R57).
#ifndef SOLIBRE_TOOLKIT_SYS_DIAGNOSTICS_H_
#define SOLIBRE_TOOLKIT_SYS_DIAGNOSTICS_H_

#include <string_view>

namespace solibre::toolkit::detail {

/// Writes `toolkit: <what>` and a newline to standard error. A line that
/// cannot be written has nowhere else to go, and is lost.
void Report(std::string_view what);

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_SYS_DIAGNOSTICS_H_
