// Taking one packet off a socket, for the tests of both programs: the helpers'
// tests and the worker's.
#ifndef SOLIBRE_DISPLAY_TESTS_SOCKET_IO_H_
#define SOLIBRE_DISPLAY_TESTS_SOCKET_IO_H_

#include <sys/socket.h>

#include <algorithm>
#include <cstddef>
#include <cstring>
#include <optional>
#include <span>
#include <utility>
#include <vector>

#include "shared/transport.h"

namespace solibre::display {

/// The packet that waits on the descriptor, of at most `max_size` bytes;
/// nothing when none waits or the peer has gone.
inline std::optional<Incoming> ReceivePacket(int fd, std::size_t max_size) {
  auto received = Receive(fd, max_size);
  if (!received || !*received) {
    return std::nullopt;
  }
  return std::move(*received);
}

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_TESTS_SOCKET_IO_H_
