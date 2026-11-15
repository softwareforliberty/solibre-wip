// The signal a helper reads from a descriptor: its stop.
#ifndef SOLIBRE_DISPLAY_HELPER_COMMON_SYS_SIGNALS_H_
#define SOLIBRE_DISPLAY_HELPER_COMMON_SYS_SIGNALS_H_

#include <expected>

#include "kit/unique_fd.h"

namespace solibre::display {

/// Blocks `SIGTERM` in the calling thread and gives a non-blocking,
/// close-on-exec descriptor that becomes readable when it arrives; or the
/// errno. The process helper's `SIGCHLD` is its own.
[[nodiscard]] std::expected<kit::UniqueFd, int> WatchStop();

/// Takes every signal waiting on `fd`, a descriptor `WatchStop` gave, and says
/// whether a `SIGTERM` was among them.
[[nodiscard]] bool TakeStop(int fd);

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_HELPER_COMMON_SYS_SIGNALS_H_
