// The app-facing socket (R16, R17): bound by the core in `apps/`, whose group
// is `app`, and read for each connection's peer.
#ifndef SOLIBRE_DISPLAY_DISPLAY_CORE_SYS_APP_SOCKET_H_
#define SOLIBRE_DISPLAY_DISPLAY_CORE_SYS_APP_SOCKET_H_

#include <sys/types.h>

#include <expected>
#include <optional>
#include <string>

#include "shared/unique_fd.h"

namespace solibre::display {

/// Replaces whatever is at `path` with a listening socket, close-on-exec and
/// not waiting. It is bound under a umask of 0117, so that in the setgid
/// folder it is `display:app` with mode 0660, and the caller's umask is
/// restored. The errno on a failure.
[[nodiscard]] std::expected<UniqueFd, int> BindAppSocket(
    const std::string &path);

/// A connection taken from the socket, and what the kernel says of its peer.
struct AppConnection {
  UniqueFd fd;
  uid_t uid = 0;
  pid_t pid = 0;
};

/// Takes a waiting connection from `listener`, close-on-exec. One whose
/// peer's uid (`SO_PEERCRED`) isn't `app_uid` is closed unread (R17), and
/// nothing is given for it, as for nothing waiting.
[[nodiscard]] std::expected<std::optional<AppConnection>, int> AcceptApp(
    int listener, uid_t app_uid);

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_CORE_SYS_APP_SOCKET_H_
