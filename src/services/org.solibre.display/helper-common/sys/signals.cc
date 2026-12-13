#include "helper-common/sys/signals.h"

#include <sys/signalfd.h>
#include <unistd.h>

// sigemptyset, sigaddset and pthread_sigmask are POSIX, not in <csignal>.
#include <signal.h>  // NOLINT(modernize-deprecated-headers)
#include <cerrno>
#include <expected>

#include "kit/unique_fd.h"

namespace solibre::display {

std::expected<kit::UniqueFd, int> WatchStop() {
  sigset_t watched;
  sigemptyset(&watched);
  sigaddset(&watched, SIGTERM);
  if (const int error = pthread_sigmask(SIG_BLOCK, &watched, nullptr)) {
    return std::unexpected(error);
  }
  kit::UniqueFd fd(::signalfd(-1, &watched, SFD_CLOEXEC | SFD_NONBLOCK));
  if (!fd.Valid()) {
    return std::unexpected(errno);
  }
  return fd;
}

bool TakeStop(int fd) {
  bool stop = false;
  signalfd_siginfo record{};
  while (::read(fd, &record, sizeof record) ==
         static_cast<ssize_t>(sizeof record)) {
    stop = stop || record.ssi_signo == SIGTERM;
  }
  return stop;
}

}  // namespace solibre::display
