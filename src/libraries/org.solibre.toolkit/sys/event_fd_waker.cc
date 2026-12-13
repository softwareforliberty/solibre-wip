#include "event_fd_waker.h"

#include <sys/eventfd.h>
#include <unistd.h>

#include <cstdint>

#include "kit/unique_fd.h"

namespace solibre::toolkit::detail {

EventFdWaker::EventFdWaker() : fd_(::eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK)) {}

void EventFdWaker::Wake() {
  const std::uint64_t one = 1;
  if (fd_.Valid()) {
    // A counter that is full already means a wake is pending, so a write that
    // fails loses nothing.
    [[maybe_unused]] const ssize_t written =
        ::write(fd_.Get(), &one, sizeof one);
  }
}

void EventFdWaker::Drain() {
  std::uint64_t count = 0;
  if (fd_.Valid()) {
    [[maybe_unused]] const ssize_t got =
        ::read(fd_.Get(), &count, sizeof count);
  }
}

}  // namespace solibre::toolkit::detail
