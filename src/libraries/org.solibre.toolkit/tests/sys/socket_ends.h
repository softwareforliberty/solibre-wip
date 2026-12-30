// The two ends of a connected socket pair, which the toolkit's socket tests
// make for the app's end and the worker's end.
#ifndef TESTS_ORG_SOLIBRE_TOOLKIT_SYS_SOCKET_ENDS_H_
#define TESTS_ORG_SOLIBRE_TOOLKIT_SYS_SOCKET_ENDS_H_

#include <sys/socket.h>

#include <array>

#include "../../../../../tests/support/cxx/expect.h"
#include "kit/unique_fd.h"

namespace solibre::toolkit::testing {

struct Ends {
  solibre::kit::UniqueFd app_end;
  solibre::kit::UniqueFd worker_end;
};

/// A connected pair of sequenced-packet sockets.
inline Ends MakeEnds() {
  std::array<int, 2> fds{};
  solibre::testing::Expect(
      ::socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0, fds.data()) == 0);
  return {.app_end = solibre::kit::UniqueFd(fds[0]),
          .worker_end = solibre::kit::UniqueFd(fds[1])};
}

}  // namespace solibre::toolkit::testing

#endif  // TESTS_ORG_SOLIBRE_TOOLKIT_SYS_SOCKET_ENDS_H_
