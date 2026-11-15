// The helper's loop (R3, R6, R7, R13): one connection at a time, from the
// display's uid alone, speaking the `seat` interface through `SeatSession`.
// When the connection ends or the helper is told to stop, it ends the display
// processes and then takes every device back.
#ifndef SOLIBRE_DISPLAY_SEAT_HELPER_SYS_SERVER_H_
#define SOLIBRE_DISPLAY_SEAT_HELPER_SYS_SERVER_H_

#include <sys/types.h>

#include <expected>
#include <functional>
#include <string>
#include <string_view>

#include "core/connection.h"
#include "core/processes.h"

namespace solibre::display {

/// Where the loop writes the lines the helper prints.
using LogLine = std::function<void(const std::string &)>;

/// Serves the listening socket until `SIGTERM` arrives on `signal_fd`
/// (`WatchSignals`'s), and then ends the display's processes and takes every
/// device back, whether or not a connection is open. A `SIGCHLD` there makes
/// it reap the children and send the connection the `ended` of each it
/// started (R12). A connection from another uid, or a second one, is
/// closed at once without being read. The helper sends its `hello` first. A
/// message that the decoder rejects, or that the session does not accept,
/// ends its connection with no reply, as does a reply that cannot be sent
/// because its peer does not read. The lines the session gives (the take-backs
/// that failed, and processes that remain) are logged. Gives the errno of a
/// `poll` or an `accept` that fails, after the same ending.
[[nodiscard]] std::expected<void, int> Serve(
    int listener, int signal_fd, uid_t display_uid, DeviceOps &devices,
    ProcessOps &processes, std::string_view devices_folder, const LogLine &log);

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_SEAT_HELPER_SYS_SERVER_H_
