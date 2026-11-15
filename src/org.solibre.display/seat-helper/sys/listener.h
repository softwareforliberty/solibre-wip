// The helper socket: binding it, and accepting a connection with its peer's
// uid. The messages go through the shared transport.
#ifndef SOLIBRE_DISPLAY_SEAT_HELPER_SYS_LISTENER_H_
#define SOLIBRE_DISPLAY_SEAT_HELPER_SYS_LISTENER_H_

#include <sys/types.h>

#include <expected>
#include <string_view>

#include "shared/unique_fd.h"

namespace solibre::display {

/// Binds a `SOCK_SEQPACKET` socket at `path`, which holds nothing, and gives it
/// `mode` and `group`. Changing the group needs `CAP_CHOWN`, so this comes
/// before `DropPrivileges`. Gives the socket, or the errno.
[[nodiscard]] std::expected<UniqueFd, int> Bind(std::string_view path,
                                                mode_t mode, gid_t group);

/// Starts a bound socket listening. It needs no capability.
[[nodiscard]] std::expected<void, int> Listen(int socket);

/// A connection taken from the listener, and its peer's uid (`SO_PEERCRED`).
struct Accepted {
  UniqueFd fd;
  uid_t uid = 0;
};

/// Takes the connection that is waiting.
[[nodiscard]] std::expected<Accepted, int> Accept(int listener);

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_SEAT_HELPER_SYS_LISTENER_H_
