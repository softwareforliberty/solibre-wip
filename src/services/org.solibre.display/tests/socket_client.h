// The other end of the helper socket, for the tests: connecting with a limit on
// how long a read waits. The pipes are the shared test helpers'.
#ifndef SOLIBRE_DISPLAY_TESTS_SOCKET_CLIENT_H_
#define SOLIBRE_DISPLAY_TESTS_SOCKET_CLIENT_H_

#include <sys/socket.h>
#include <sys/time.h>

#include <string>
#include <utility>

#include "../../../../tests/support/cxx/socket_client.h"
#include "kit/unique_fd.h"
#include "shared/transport.h"
#include "socket_io.h"

namespace solibre::display {

using solibre::testing::kReceiveLimitSeconds;
using solibre::testing::MakePipe;
using solibre::testing::Pipe;

// The socket calls take a generic address type, which the connection casts to;
// the tests read nothing else through it.
// NOLINTBEGIN(cppcoreguidelines-pro-type-reinterpret-cast,cppcoreguidelines-pro-type-const-cast,cppcoreguidelines-pro-bounds-array-to-pointer-decay)

/// Connects to the socket at `path`, with a limit on how long a read waits; an
/// invalid descriptor on failure.
inline kit::UniqueFd ConnectWithLimit(const std::string &path) {
  auto fd = ConnectTo(path);
  if (!fd) {
    return {};
  }
  // A test that waits for a reply that never comes fails; it does not hang.
  const timeval limit{.tv_sec = kReceiveLimitSeconds, .tv_usec = 0};
  ::setsockopt(fd->Get(), SOL_SOCKET, SO_RCVTIMEO, &limit, sizeof limit);
  return *std::move(fd);
}

// NOLINTEND(cppcoreguidelines-pro-type-reinterpret-cast,cppcoreguidelines-pro-type-const-cast,cppcoreguidelines-pro-bounds-array-to-pointer-decay)

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_TESTS_SOCKET_CLIENT_H_
