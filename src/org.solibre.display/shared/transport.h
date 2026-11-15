// The message transport every interface shares (R6): packets and descriptors
// over `SOCK_SEQPACKET` sockets. The generated codecs turn the bytes of a
// packet into messages and back; this moves them. Not counted in Q4: it is
// the one transport all sides use.
#ifndef SOLIBRE_DISPLAY_SHARED_TRANSPORT_H_
#define SOLIBRE_DISPLAY_SHARED_TRANSPORT_H_

#include <cstddef>
#include <expected>
#include <optional>
#include <string>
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
[[nodiscard]] std::expected<std::optional<Incoming>, int> Receive(
    int fd, std::size_t max_size);

/// Sends one packet without waiting (`MSG_DONTWAIT | MSG_NOSIGNAL`). A full
/// queue gives `EAGAIN`, which the caller decides on: to drop the message, to
/// wait, or to end the connection.
[[nodiscard]] std::expected<void, int> Send(int fd, const Outgoing &outgoing);

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_SHARED_TRANSPORT_H_
