// Sending a message with descriptors over a socket, for the tests of both
// programs: the scripted helper that the core's tests talk to, and the client
// that the helper's tests talk with.
#ifndef SOLIBRE_TESTS_SUPPORT_SOCKET_IO_H_
#define SOLIBRE_TESTS_SUPPORT_SOCKET_IO_H_

#include <sys/socket.h>

#include <algorithm>
#include <cstddef>
#include <cstring>
#include <span>
#include <vector>

namespace solibre::testing {

// The socket calls take generic byte types and a control buffer laid out by
// macros, which this header casts for.
// NOLINTBEGIN(cppcoreguidelines-pro-type-reinterpret-cast,cppcoreguidelines-pro-type-const-cast)

/// Sends one message with any number of descriptors; the result of sendmsg.
inline ssize_t SendWith(int fd, std::span<const std::byte> bytes,
                        const std::vector<int> &descriptors) {
  iovec vector{.iov_base = const_cast<std::byte *>(bytes.data()),
               .iov_len = bytes.size()};
  const std::size_t room = sizeof(int) * descriptors.size();
  std::vector<char> control(CMSG_SPACE(room));
  msghdr header{};
  header.msg_iov = &vector;
  header.msg_iovlen = 1;
  if (!descriptors.empty()) {
    header.msg_control = control.data();
    header.msg_controllen = control.size();
    auto *message = reinterpret_cast<cmsghdr *>(control.data());
    *message = cmsghdr{.cmsg_len = CMSG_LEN(room),
                       .cmsg_level = SOL_SOCKET,
                       .cmsg_type = SCM_RIGHTS};
    std::memcpy(CMSG_DATA(message), descriptors.data(), room);
  }
  return ::sendmsg(fd, &header, MSG_NOSIGNAL);
}

// NOLINTEND(cppcoreguidelines-pro-type-reinterpret-cast,cppcoreguidelines-pro-type-const-cast)

}  // namespace solibre::testing

#endif  // SOLIBRE_TESTS_SUPPORT_SOCKET_IO_H_
