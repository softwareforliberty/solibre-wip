#include "sys/stop.h"

#include <sys/signalfd.h>

// sigemptyset, sigaddset and pthread_sigmask are POSIX, not in <csignal>.
#include <signal.h>  // NOLINT(modernize-deprecated-headers)
#include <cerrno>
#include <expected>

#include "shared/unique_fd.h"

namespace solibre::display {

std::expected<UniqueFd, int> StopOnSigterm() {
  sigset_t stop;
  sigemptyset(&stop);
  sigaddset(&stop, SIGTERM);
  if (const int error = pthread_sigmask(SIG_BLOCK, &stop, nullptr)) {
    return std::unexpected(error);
  }
  UniqueFd fd(::signalfd(-1, &stop, SFD_CLOEXEC | SFD_NONBLOCK));
  if (!fd.Valid()) {
    return std::unexpected(errno);
  }
  return fd;
}

}  // namespace solibre::display
