// The helper's loop (R3, R6, R7): one connection at a time, from the display's
// uid alone, with every device taken back when the connection ends or the
// helper is told to stop.
#ifndef SOLIBRE_DISPLAY_SEAT_HELPER_SYS_SERVER_H_
#define SOLIBRE_DISPLAY_SEAT_HELPER_SYS_SERVER_H_

#include <sys/types.h>

#include <expected>
#include <functional>
#include <string>
#include <string_view>

#include "core/connection.h"

namespace solibre::display {

/// Where the loop writes the lines the helper prints.
using LogLine = std::function<void(const std::string &)>;

/// Serves the listening socket until `stop_fd` is readable, and then takes
/// every device back. A connection from another uid, or a second one, is
/// closed at once without being read. A message that is not a well-formed
/// request ends its connection with no reply. Each take-back that fails is
/// logged as the `cannot take back` line. A connection whose reply cannot be
/// sent, as its peer does not read, is ended the same way. Gives the errno of
/// a `poll` or an `accept` that fails.
[[nodiscard]] std::expected<void, int> Serve(int listener, int stop_fd,
                                             uid_t display_uid, DeviceOps &ops,
                                             std::string_view devices_folder,
                                             const LogLine &log);

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_SEAT_HELPER_SYS_SERVER_H_
