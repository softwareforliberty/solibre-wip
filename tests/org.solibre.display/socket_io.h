// Sending a message with descriptors over a socket and taking one, for the
// tests of both programs: the scripted helper that the core's tests talk to,
// and the client that the helper's tests talk with.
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

// The socket calls take generic byte types and a control buffer laid out by
// macros, which this header casts for.
// NOLINTBEGIN(cppcoreguidelines-pro-type-reinterpret-cast,cppcoreguidelines-pro-type-const-cast)

/// Sends one message with any number of descriptors; the result of sendmsg.
inline ssize_t SendWith(int fd, std::span<const std::byte> bytes,
                        const std::vector<int> &descriptors) {
  iovec vector{const_cast<std::byte *>(bytes.data()), bytes.size()};
  const std::size_t room = sizeof(int) * descriptors.size();
  std::vector<char> control(CMSG_SPACE(room));
  msghdr header{};
  header.msg_iov = &vector;
  header.msg_iovlen = 1;
  if (!descriptors.empty()) {
    header.msg_control = control.data();
    header.msg_controllen = control.size();
    auto *message = reinterpret_cast<cmsghdr *>(control.data());
    *message = cmsghdr{CMSG_LEN(room), SOL_SOCKET, SCM_RIGHTS};
    std::memcpy(CMSG_DATA(message), descriptors.data(), room);
  }
  return ::sendmsg(fd, &header, MSG_NOSIGNAL);
}

// NOLINTEND(cppcoreguidelines-pro-type-reinterpret-cast,cppcoreguidelines-pro-type-const-cast)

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
