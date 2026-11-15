// A helper's socket: bound under a umask, so its mode needs no capability.
#ifndef SOLIBRE_DISPLAY_HELPER_COMMON_SYS_SOCKET_H_
#define SOLIBRE_DISPLAY_HELPER_COMMON_SYS_SOCKET_H_

#include <expected>
#include <string_view>

#include "kit/unique_fd.h"

namespace solibre::display {

/// Why a helper's socket could not be bound.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain value that the helper's `main.cc` turns into its line.
struct SocketError {
  enum class Kind {
    kIsAFolder,  // A folder at the socket's path.
    kFailed,     // Any other failure, with its errno.
  };

  Kind kind = Kind::kFailed;
  int error = 0;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// Binds a non-blocking `SOCK_SEQPACKET` socket at `path` under `umask(0117)`
/// (mode 0660), after removing whatever is there but a folder. The folder it
/// is in is set-group-id, which gives the socket that folder's group. The
/// caller's umask is put back.
[[nodiscard]] std::expected<kit::UniqueFd, SocketError> BindHelperSocket(
    std::string_view path);

/// Starts the socket listening, for one connection; or the errno.
[[nodiscard]] std::expected<void, int> Listen(int socket);

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_HELPER_COMMON_SYS_SOCKET_H_
