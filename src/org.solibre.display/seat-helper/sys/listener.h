// The helper socket: binding it, accepting a connection with its peer's uid,
// and reading and sending messages with their descriptors.
#ifndef SOLIBRE_DISPLAY_SEAT_HELPER_SYS_LISTENER_H_
#define SOLIBRE_DISPLAY_SEAT_HELPER_SYS_LISTENER_H_

#include <sys/types.h>

#include <cstddef>
#include <expected>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

#include "shared/protocol.h"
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

/// One message read from a connection.
struct Incoming {
  std::vector<std::byte> bytes;
  Received received;
  /// Nothing was read: the peer closed the connection.
  bool closed = false;
};

/// Reads one message of at most `kMaxRequestSize` bytes. A longer message is
/// cut and marked truncated. Every descriptor the message carries is closed,
/// and the message is marked as carrying control data.
[[nodiscard]] std::expected<Incoming, int> Receive(int fd);

/// Sends one message, with one descriptor when `descriptor` is given. It never
/// raises `SIGPIPE`, and never waits: a peer that does not read its replies
/// gives `EAGAIN` once the socket's buffer is full.
[[nodiscard]] std::expected<void, int> Send(int fd,
                                            std::span<const std::byte> bytes,
                                            std::optional<int> descriptor);

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_SEAT_HELPER_SYS_LISTENER_H_
