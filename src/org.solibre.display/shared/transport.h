// The message transport every interface shares (R6): packets and descriptors
// over `SOCK_SEQPACKET` sockets. The generated codecs turn the bytes of a
// packet into messages and back; this moves them. Not counted in Q4: it is
// the one transport all sides use.
#ifndef SOLIBRE_DISPLAY_SHARED_TRANSPORT_H_
#define SOLIBRE_DISPLAY_SHARED_TRANSPORT_H_

#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "unique_fd.h"

namespace solibre::display {

/// One packet as received: its bytes, the descriptors that came with it, and
/// what the kernel says was cut off or sent besides descriptors.
struct Incoming {
  std::vector<std::byte> bytes;
  std::vector<UniqueFd> fds;
  bool truncated = false;
  bool other_control = false;
};

/// One packet to send; the descriptors are borrowed until `Send` returns.
struct Outgoing {
  std::vector<std::byte> bytes;
  std::vector<int> fds;
};

/// Why a decoder rejected a packet.
struct DecodeError {
  std::string problem;
};

/// Why an encoder refused a message.
struct EncodeError {
  std::string problem;
};

/// The most descriptors one packet carries.
inline constexpr std::size_t kMaxDescriptors = 5;

/// Receives one packet of at most `max_size` bytes and the descriptors that
/// come with it, each close-on-exec. An empty optional means the peer has
/// gone; `EAGAIN` on a socket with nothing queued is an errno like any other.
/// `flags` are more `recvmsg` flags, such as `MSG_DONTWAIT`. A reset peer
/// gives `ECONNRESET` once, before the packets still queued (S11).
[[nodiscard]] std::expected<std::optional<Incoming>, int> Receive(
    int fd, std::size_t max_size, int flags = 0);

/// Sends one packet without waiting (`MSG_DONTWAIT | MSG_NOSIGNAL`). A full
/// queue gives `EAGAIN`, which the caller decides on: to drop the message, to
/// wait, or to end the connection.
[[nodiscard]] std::expected<void, int> Send(int fd, const Outgoing &outgoing);

/// A `SOCK_SEQPACKET` socket, close-on-exec, bound to the socket file at
/// `path`, which must not exist; not waiting when `non_blocking`.
/// `ENAMETOOLONG` when the path does not fit an address, else the errno of the
/// bind.
[[nodiscard]] std::expected<UniqueFd, int> BindAt(std::string_view path,
                                                  bool non_blocking);

/// A `SOCK_SEQPACKET` socket, close-on-exec, connected to the socket at
/// `path`, not waiting when `non_blocking`; the errno when it cannot be.
[[nodiscard]] std::expected<UniqueFd, int> ConnectTo(std::string_view path,
                                                     bool non_blocking = false);

/// A listening `SOCK_SEQPACKET` socket at `path`, close-on-exec and not
/// waiting, that replaces whatever is at `path`. It is bound under `umask`,
/// which is the caller's again afterwards, and waits for `backlog`
/// connections. The errno on a failure.
[[nodiscard]] std::expected<UniqueFd, int> ListenAt(std::string_view path,
                                                    std::uint32_t umask,
                                                    int backlog);

/// A connection taken from a listening socket, and what the kernel says of its
/// peer (`SO_PEERCRED`).
struct Peer {
  UniqueFd fd;
  std::uint32_t uid = 0;
  std::int32_t pid = 0;
};

/// Takes the connection that waits, close-on-exec. Nothing waiting, an
/// interrupted call and a connection that has gone are an empty optional; any
/// other failure is its errno.
[[nodiscard]] std::expected<std::optional<Peer>, int> AcceptPeer(int listener);

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_SHARED_TRANSPORT_H_
