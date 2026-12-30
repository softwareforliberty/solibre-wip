// The two ends of a socket pair that carries packets, and taking the packet
// that waits, for the tests of the transport and the codecs.
#ifndef TESTS_ORG_SOLIBRE_DISPLAY_PROTOCOL_PACKET_ENDS_H_
#define TESTS_ORG_SOLIBRE_DISPLAY_PROTOCOL_PACKET_ENDS_H_

#include <sys/socket.h>

#include <array>
#include <cstddef>
#include <optional>
#include <utility>

#include "../../../../../tests/support/check.h"
#include "kit/unique_fd.h"
#include "shared/transport.h"

namespace solibre::display::testing {

// The socket constants come from headers the checks don't see them in.
// NOLINTBEGIN(misc-include-cleaner)

/// Two descriptors: what one end sends, the other receives.
struct PacketEnds {
  kit::UniqueFd left;
  kit::UniqueFd right;
};

/// A `SOCK_SEQPACKET` pair that never blocks.
inline PacketEnds MakePacketEnds() {
  std::array<int, 2> fds{};
  CHECK(::socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_NONBLOCK, 0, fds.data()) ==
        0);
  return {.left = kit::UniqueFd(fds[0]), .right = kit::UniqueFd(fds[1])};
}

/// The packet that waits at `fd`, of at most `max_size` bytes; an empty one,
/// and a failed check, when none does.
inline Incoming TakePacket(int fd, std::size_t max_size) {
  auto received = Receive(fd, max_size);
  CHECK(received.has_value());
  if (!received.has_value()) {
    return {};
  }
  std::optional<Incoming> packet = std::move(*received);
  CHECK(packet.has_value());
  if (!packet.has_value()) {
    return {};
  }
  return std::move(*packet);
}

// NOLINTEND(misc-include-cleaner)

}  // namespace solibre::display::testing

#endif  // TESTS_ORG_SOLIBRE_DISPLAY_PROTOCOL_PACKET_ENDS_H_
