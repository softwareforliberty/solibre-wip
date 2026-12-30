// The two ends of a connection between the test client and a worker, as a
// socket pair, for the tests of the client's connection and its loop.
#ifndef TESTS_ORG_SOLIBRE_DISPLAY_SOCKET_ENDS_H_
#define TESTS_ORG_SOLIBRE_DISPLAY_SOCKET_ENDS_H_

#include <sys/socket.h>

#include <array>

#include "../../../../tests/support/cxx/expect.h"
#include "kit/unique_fd.h"

namespace solibre::display::testing {

using solibre::testing::Expect;

struct Ends {
  kit::UniqueFd client;
  kit::UniqueFd worker;
};

/// A socket pair of the kind the client and its worker talk over.
inline Ends MakeEnds() {
  std::array<int, 2> fds{};
  Expect(::socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0, fds.data()) ==
         0);
  return {.client = kit::UniqueFd(fds[0]), .worker = kit::UniqueFd(fds[1])};
}

}  // namespace solibre::display::testing

#endif  // TESTS_ORG_SOLIBRE_DISPLAY_SOCKET_ENDS_H_
