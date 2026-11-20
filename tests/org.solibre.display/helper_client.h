// The other end of a helper's socket, for the tests of the helpers' loops:
// connecting with a limit on how long a read waits, and pipes the loop can
// watch.
#ifndef SOLIBRE_DISPLAY_TESTS_HELPER_CLIENT_H_
#define SOLIBRE_DISPLAY_TESTS_HELPER_CLIENT_H_

#include <fcntl.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

#include <array>
#include <string>
#include <utility>

#include "shared/transport.h"
#include "shared/unique_fd.h"

namespace solibre::display {

inline constexpr time_t kClientReceiveLimitSeconds = 3;

/// Connects to the socket at `path`, with a limit on how long a read waits; an
/// invalid descriptor on failure.
inline UniqueFd ConnectWithLimit(const std::string &path) {
  auto fd = ConnectTo(path);
  if (!fd) {
    return {};
  }
  // A test that waits for a packet that never comes fails; it does not hang.
  const timeval limit{kClientReceiveLimitSeconds, 0};
  ::setsockopt(fd->Get(), SOL_SOCKET, SO_RCVTIMEO, &limit, sizeof limit);
  return *std::move(fd);
}

/// A pipe: `read_end` is readable once `write_end` has been written to.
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

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_TESTS_HELPER_CLIENT_H_
