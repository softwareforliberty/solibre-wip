#include "sys/settle_signal.h"

#include <sys/signalfd.h>
#include <unistd.h>

#include <cerrno>
#include <csignal>
#include <expected>
#include <utility>

#include "kit/unique_fd.h"

// The signal names come from the headers behind <signal.h>.
// NOLINTBEGIN(misc-include-cleaner)
namespace solibre::display {

std::expected<void, int> BlockSettleRequests() {
  sigset_t requests;
  ::sigemptyset(&requests);
  ::sigaddset(&requests, SIGUSR1);
  if (::sigprocmask(SIG_BLOCK, &requests, nullptr) != 0) {
    return std::unexpected(errno);
  }
  return {};
}

std::expected<SettleSignal, int> SettleSignal::Open() {
  sigset_t requests;
  ::sigemptyset(&requests);
  ::sigaddset(&requests, SIGUSR1);
  kit::UniqueFd fd(::signalfd(-1, &requests, SFD_CLOEXEC | SFD_NONBLOCK));
  if (!fd.Valid()) {
    return std::unexpected(errno);
  }
  return SettleSignal(std::move(fd));
}

void SettleSignal::Drain() const {
  signalfd_siginfo request{};
  // One read takes the one queued SIGUSR1: a standard signal raised twice
  // before it is taken is queued once. Nothing waiting is not an error.
  while (::read(fd_.Get(), &request, sizeof request) ==
         static_cast<ssize_t>(sizeof request)) {
  }
}

}  // namespace solibre::display
// NOLINTEND(misc-include-cleaner)
