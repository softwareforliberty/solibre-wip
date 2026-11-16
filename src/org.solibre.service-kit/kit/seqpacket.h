// `SOCK_SEQPACKET` sockets: binding and listening, accepting a connection
// with its peer's uid, connecting without waiting, and reading and sending one
// message at a time with its descriptors.
#ifndef SOLIBRE_SERVICE_KIT_KIT_SEQPACKET_H_
#define SOLIBRE_SERVICE_KIT_KIT_SEQPACKET_H_

#include <sys/types.h>

#include <cstddef>
#include <expected>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

#include "kit/unique_fd.h"

namespace solibre::kit {

/// Binds a socket at `path`, which holds nothing, and gives it `mode` and,
/// when given, `group`. Changing the group needs `CAP_CHOWN`, so this comes
/// before a service drops its privileges. Gives the socket, or the errno.
[[nodiscard]] std::expected<UniqueFd, int> Bind(std::string_view path,
                                                mode_t mode,
                                                std::optional<gid_t> group);

/// The connections a listener keeps waiting for an accept when none is given:
/// the display's, whose one client is the seat helper.
inline constexpr int kDefaultBacklog = 1;

/// Starts a bound socket listening, with room for `backlog` connections
/// waiting to be accepted. It needs no capability.
[[nodiscard]] std::expected<void, int> Listen(int socket,
                                              int backlog = kDefaultBacklog);

/// A connection taken from the listener, and its peer's uid (`SO_PEERCRED`).
struct Accepted {
  UniqueFd fd;
  uid_t uid = 0;
};

/// Takes the connection that is waiting. The connection never blocks: a read
/// with nothing to read gives `EAGAIN`.
[[nodiscard]] std::expected<Accepted, int> Accept(int listener);

/// Connects to the socket at `path` without waiting. The socket is
/// non-blocking. The errno when nobody listens there (`ENOENT` for no socket,
/// `ECONNREFUSED` for one nobody listens on), or when the listener's backlog is
/// full (`EAGAIN`).
[[nodiscard]] std::expected<UniqueFd, int> Connect(std::string_view path);

/// One message read from a connection.
struct Incoming {
  std::vector<std::byte> bytes;
  /// The message was longer than the most asked for, and is cut.
  bool truncated = false;
  /// The message carried control data, such as descriptors.
  bool had_control = false;
  /// Nothing was read: the peer closed the connection.
  bool closed = false;
};

/// Reads one message of at most `max_bytes`. A longer message is cut and
/// marked truncated. Every descriptor the message carries is closed, and the
/// message is marked as carrying control data.
[[nodiscard]] std::expected<Incoming, int> Receive(int fd,
                                                   std::size_t max_bytes);

/// Sends one message, with one descriptor when `descriptor` is given. It never
/// raises `SIGPIPE`, and never waits: a peer that does not read its messages
/// gives `EAGAIN` once the socket's buffer is full.
[[nodiscard]] std::expected<void, int> Send(int fd,
                                            std::span<const std::byte> bytes,
                                            std::optional<int> descriptor);

}  // namespace solibre::kit

#endif  // SOLIBRE_SERVICE_KIT_KIT_SEQPACKET_H_
