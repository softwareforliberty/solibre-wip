// R50: the service's listening socket.
#ifndef SOLIBRE_CONFIG_SERVICE_SYS_SOCKET_H_
#define SOLIBRE_CONFIG_SERVICE_SYS_SOCKET_H_

#include <expected>
#include <string>

#include "kit/unique_fd.h"
#include "service/core/ports.h"

namespace solibre::config {

/// Clears the socket's path (a non-folder is removed, and a folder moved
/// aside with a line), then binds there with mode 0666, since each caller is
/// checked by its uid (R42), and listens. A failure logs `cannot create
/// <path>: <strerror>` through `log` and gives the errno.
[[nodiscard]] std::expected<kit::UniqueFd, int> OpenSocket(
    const std::string &path, Log &log);

}  // namespace solibre::config

#endif  // SOLIBRE_CONFIG_SERVICE_SYS_SOCKET_H_
