// The other end of the helper socket, for the tests: connecting, and pipes
// whose far end shows whether every copy of a descriptor has been closed.
#ifndef SOLIBRE_DISPLAY_TESTS_SOCKET_CLIENT_H_
#define SOLIBRE_DISPLAY_TESTS_SOCKET_CLIENT_H_

#include <fcntl.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/un.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "../../socket_io.h"
#include "shared/unique_fd.h"

namespace solibre::display {

// The socket calls take generic address and byte types, which these helpers
// cast to and from; the tests read nothing else through them.
// NOLINTBEGIN(cppcoreguidelines-pro-type-reinterpret-cast,cppcoreguidelines-pro-type-const-cast,cppcoreguidelines-pro-bounds-array-to-pointer-decay)

inline constexpr time_t kReceiveLimitSeconds = 3;

/// Connects to the socket at `path`; an invalid descriptor on failure.
inline UniqueFd ConnectTo(const std::string &path) {
  UniqueFd fd(::socket(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0));
  sockaddr_un address{};
  address.sun_family = AF_UNIX;
  const std::span<char> name(address.sun_path);
  std::ranges::copy(path, name.begin());
  const auto *generic = reinterpret_cast<const sockaddr *>(&address);
  if (!fd.Valid() || ::connect(fd.Get(), generic, sizeof address) != 0) {
    return {};
  }
  // A test that waits for a reply that never comes fails; it does not hang.
  const timeval limit{kReceiveLimitSeconds, 0};
  ::setsockopt(fd.Get(), SOL_SOCKET, SO_RCVTIMEO, &limit, sizeof limit);
  return fd;
}

/// A pipe: `read_end` shows end-of-file once every copy of `write_end` is
/// closed.
struct Pipe {
  UniqueFd read_end;
  UniqueFd write_end;
};

inline Pipe MakePipe() {
  std::array<int, 2> ends{-1, -1};
  if (::pipe2(ends.data(), O_CLOEXEC | O_NONBLOCK) != 0) {
    return {};
  }
  return Pipe{UniqueFd(ends[0]), UniqueFd(ends[1])};
}

// NOLINTEND(cppcoreguidelines-pro-type-reinterpret-cast,cppcoreguidelines-pro-type-const-cast,cppcoreguidelines-pro-bounds-array-to-pointer-decay)

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_TESTS_SOCKET_CLIENT_H_
