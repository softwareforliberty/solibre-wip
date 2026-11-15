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

#include "kit/unique_fd.h"
#include "shared/transport.h"
#include "socket_io.h"

namespace solibre::display {

// The socket calls take generic address and byte types, which these helpers
// cast to and from; the tests read nothing else through them.
// NOLINTBEGIN(cppcoreguidelines-pro-type-reinterpret-cast,cppcoreguidelines-pro-type-const-cast,cppcoreguidelines-pro-bounds-array-to-pointer-decay)

inline constexpr time_t kReceiveLimitSeconds = 3;

/// Connects to the socket at `path`, with a limit on how long a read waits; an
/// invalid descriptor on failure.
inline kit::UniqueFd ConnectWithLimit(const std::string &path) {
  auto fd = ConnectTo(path);
  if (!fd) {
    return {};
  }
  // A test that waits for a reply that never comes fails; it does not hang.
  const timeval limit{kReceiveLimitSeconds, 0};
  ::setsockopt(fd->Get(), SOL_SOCKET, SO_RCVTIMEO, &limit, sizeof limit);
  return *std::move(fd);
}

/// A pipe: `read_end` shows end-of-file once every copy of `write_end` is
/// closed.
struct Pipe {
  kit::UniqueFd read_end;
  kit::UniqueFd write_end;
};

inline Pipe MakePipe() {
  std::array<int, 2> ends{-1, -1};
  if (::pipe2(ends.data(), O_CLOEXEC | O_NONBLOCK) != 0) {
    return {};
  }
  return Pipe{kit::UniqueFd(ends[0]), kit::UniqueFd(ends[1])};
}

// NOLINTEND(cppcoreguidelines-pro-type-reinterpret-cast,cppcoreguidelines-pro-type-const-cast,cppcoreguidelines-pro-bounds-array-to-pointer-decay)

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_TESTS_SOCKET_CLIENT_H_
