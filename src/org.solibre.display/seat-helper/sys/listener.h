// The helper socket: binding it, and starting it listening. Connections are
// taken, and the messages go through, the shared transport.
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

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_SEAT_HELPER_SYS_LISTENER_H_
