// The helper's signals: SIGTERM, which stops it, and SIGCHLD, which says a
// child has ended. Both are blocked and read from a descriptor, so the poll
// loop sees them with the connection (R7, R12).
#ifndef SOLIBRE_DISPLAY_SEAT_HELPER_SYS_STOP_H_
#define SOLIBRE_DISPLAY_SEAT_HELPER_SYS_STOP_H_

#include <expected>

#include "shared/unique_fd.h"

namespace solibre::display {

/// Blocks SIGTERM and SIGCHLD in the calling thread and gives a non-blocking,
/// close-on-exec descriptor that becomes readable when either arrives; or the
/// errno.
[[nodiscard]] std::expected<UniqueFd, int> WatchSignals();

/// Which of the watched signals arrived.
struct Signals {
  bool terminate = false;
  bool child_ended = false;
};

/// Reads every signal waiting on `fd`, a descriptor `WatchSignals` gave.
[[nodiscard]] Signals TakeSignals(int fd);

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_SEAT_HELPER_SYS_STOP_H_
