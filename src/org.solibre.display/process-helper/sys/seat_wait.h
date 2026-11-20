// R8's wait for `seat/`, which the device helper makes.
#ifndef SOLIBRE_DISPLAY_PROCESS_HELPER_SYS_SEAT_WAIT_H_
#define SOLIBRE_DISPLAY_PROCESS_HELPER_SYS_SEAT_WAIT_H_

#include <chrono>
#include <expected>

#include "shared/runtime_layout.h"

namespace solibre::display {

/// How long the process helper waits for `seat/` (R8).
inline constexpr std::chrono::milliseconds kSeatWaitTime{5000};

/// Checks every 100 ms, for up to `total`, that `seat.path`, beneath
/// `machine_fd`, is a folder, not a link, with `seat`'s owner, group and mode.
/// `ETIMEDOUT` when it is not by then, else the errno of a `fstatat` that
/// fails for any other reason than the folder's being missing.
[[nodiscard]] std::expected<void, int> WaitForSeat(
    int machine_fd, const LayoutEntry &seat,
    std::chrono::milliseconds total = kSeatWaitTime);

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_PROCESS_HELPER_SYS_SEAT_WAIT_H_
