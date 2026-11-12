// The one bounded wait for a descriptor to become readable.
#include "readiness.h"

#include <poll.h>

#include <cerrno>

#include "sys/deadline.h"

namespace solibre::gui_check {

bool WaitReadable(int fd, Deadline deadline) {
  while (true) {
    pollfd waiting{.fd = fd, .events = POLLIN, .revents = 0};
    const int ready = ::poll(&waiting, 1, deadline.RemainingMs());
    if (ready < 0 && errno == EINTR) {
      continue;
    }
    return ready > 0;
  }
}

}  // namespace solibre::gui_check
