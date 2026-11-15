// The worker's reconnect socket (R33): bound before the sandbox, accepted on
// after it, and only from the display's uid.
#ifndef SOLIBRE_DISPLAY_DISPLAY_WORKER_SYS_RECONNECT_H_
#define SOLIBRE_DISPLAY_DISPLAY_WORKER_SYS_RECONNECT_H_

#include <sys/types.h>

#include <expected>
#include <string_view>

#include "kit/unique_fd.h"

namespace solibre::display {

/// Binds and listens on the socket named `<pid>` in `folder`, the workers'
/// folder, first removing any stale entry of that name. The socket is made
/// under umask 0117, so only its owner and group may connect, and the umask
/// is restored. The errno on failure.
[[nodiscard]] std::expected<kit::UniqueFd, int> BindReconnect(
    std::string_view folder, pid_t pid);

/// Takes a connection from the listener: its descriptor when the peer's uid
/// is `display_uid`, an empty descriptor (closing the connection) when it is
/// another's, and the errno when the accept or the peer check fails. A
/// connection that has gone, or none waiting, is an empty descriptor too.
[[nodiscard]] std::expected<kit::UniqueFd, int> AcceptCore(int listener,
                                                           uid_t display_uid);

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_WORKER_SYS_RECONNECT_H_
