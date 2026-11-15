#include "sys/stop.h"

#include <sys/signalfd.h>
#include <unistd.h>

// sigemptyset, sigaddset and pthread_sigmask are POSIX, not in <csignal>.
#include <signal.h>  // NOLINT(modernize-deprecated-headers)
#include <cerrno>
#include <expected>

#include "shared/unique_fd.h"

namespace solibre::display {

std::expected<UniqueFd, int> WatchSignals() {
  sigset_t watched;
  sigemptyset(&watched);
  sigaddset(&watched, SIGTERM);
  sigaddset(&watched, SIGCHLD);
  if (const int error = pthread_sigmask(SIG_BLOCK, &watched, nullptr)) {
    return std::unexpected(error);
  }
  UniqueFd fd(::signalfd(-1, &watched, SFD_CLOEXEC | SFD_NONBLOCK));
  if (!fd.Valid()) {
    return std::unexpected(errno);
  }
  return fd;
}

Signals TakeSignals(int fd) {
  Signals taken;
  signalfd_siginfo record{};
  while (::read(fd, &record, sizeof record) ==
         static_cast<ssize_t>(sizeof record)) {
    taken.terminate = taken.terminate || record.ssi_signo == SIGTERM;
    taken.child_ended = taken.child_ended || record.ssi_signo == SIGCHLD;
  }
  return taken;
}

}  // namespace solibre::display
