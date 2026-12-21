// R12: the service's listening socket.
#ifndef SOLIBRE_PINNED_PLACES_SERVICE_SYS_SOCKET_H_
#define SOLIBRE_PINNED_PLACES_SERVICE_SYS_SOCKET_H_

#include <expected>
#include <string>

#include "kit/unique_fd.h"
#include "service/core/ports.h"

namespace solibre::pinned_places::service {

/// The socket the service listens on, and the folder it is in, which the
/// service holds so that it can remove the socket on `SIGTERM` (R21).
struct Listening {
  kit::UniqueFd listener;
  kit::UniqueFd folder;
  /// The socket's name in `folder`.
  std::string name;
};

/// The service's own socket: `socket` in its runtime folder.
[[nodiscard]] std::string OwnSocketPath();

/// Removes a non-folder at `path`, then binds there with mode 0666, since each
/// caller is checked by its uid (R13), and listens. A folder there, or any
/// failure, logs `cannot create <path>: <strerror>` through `log` and gives
/// the errno.
[[nodiscard]] std::expected<Listening, int> OpenSocket(const std::string &path,
                                                       Log &log);

}  // namespace solibre::pinned_places::service

#endif  // SOLIBRE_PINNED_PLACES_SERVICE_SYS_SOCKET_H_
