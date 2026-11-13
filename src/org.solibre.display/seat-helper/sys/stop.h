// The helper's stop signal: SIGTERM, blocked and read from a descriptor, so
// the poll loop sees it with the connection (R7).
#ifndef SOLIBRE_DISPLAY_SEAT_HELPER_SYS_STOP_H_
#define SOLIBRE_DISPLAY_SEAT_HELPER_SYS_STOP_H_

#include <expected>

#include "shared/unique_fd.h"

namespace solibre::display {

/// Blocks SIGTERM in the calling thread and gives a non-blocking,
/// close-on-exec descriptor that becomes readable when SIGTERM arrives; or the
/// errno.
[[nodiscard]] std::expected<UniqueFd, int> StopOnSigterm();

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_SEAT_HELPER_SYS_STOP_H_
