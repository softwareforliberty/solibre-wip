#include "sys/core_channel.h"

#include <poll.h>

#include <cerrno>
#include <utility>

#include "shared/transport.h"
#include "shared/unique_fd.h"

// poll.h is the header musl and glibc both have; the check wants glibc's
// <sys/poll.h>, which musl turns into a warning.
// NOLINTBEGIN(misc-include-cleaner)
namespace solibre::display {

namespace {

// Waits until the channel can take a packet; false when it has ended.
bool WaitWritable(int fd) {
  pollfd watched{.fd = fd, .events = POLLOUT, .revents = 0};
  while (true) {
    const int ready = ::ppoll(&watched, 1, nullptr, nullptr);
    if (ready < 0 && errno != EINTR) {
      return false;
    }
    if (ready > 0) {
      return (watched.revents & POLLOUT) != 0;
    }
  }
}

}  // namespace

void CoreChannel::Use(UniqueFd channel) {
  fd_ = std::move(channel);
  lost_ = false;
}

void CoreChannel::Send(const Outgoing &outgoing) {
  while (Valid()) {
    const auto sent = ::solibre::display::Send(fd_.Get(), outgoing);
    if (sent) {
      return;
    }
    if (sent.error() == EINTR) {
      continue;
    }
    if (sent.error() != EAGAIN || !WaitWritable(fd_.Get())) {
      lost_ = true;
    }
  }
}

bool CoreChannel::TakeLost() {
  if (!lost_ || !fd_.Valid()) {
    return false;
  }
  fd_.Reset();
  return true;
}

}  // namespace solibre::display
// NOLINTEND(misc-include-cleaner)
