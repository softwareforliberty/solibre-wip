// Running checks in a child process, for the tests that change what only a
// process of their own may: the signal mask, the capabilities. Also waiting for
// a child, and killing it when it hangs.
#ifndef SOLIBRE_DISPLAY_TESTS_CHILD_PROCESS_H_
#define SOLIBRE_DISPLAY_TESTS_CHILD_PROCESS_H_

#include <signal.h>  // NOLINT(modernize-deprecated-headers): kill is POSIX
#include <sys/wait.h>
#include <unistd.h>

#include "../support/check.h"
#include "expect.h"

namespace solibre::display {

/// Forks, runs `body` (which gives an exit status) in the child, and gives the
/// status the child ended with. A child that did not exit fails the check and
/// gives -1.
template <typename Body>
int RunInChild(Body body) {
  const pid_t child = ::fork();
  if (child == 0) {
    ::_exit(body());
  }
  int status = 0;
  CHECK(child > 0);
  if (child <= 0) {
    return -1;
  }
  CHECK(::waitpid(child, &status, 0) == child);
  // The wait macros come from headers behind <sys/wait.h>.
  // NOLINTBEGIN(misc-include-cleaner)
  CHECK(WIFEXITED(status));
  return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
  // NOLINTEND(misc-include-cleaner)
}

/// How a child ended: its exit status, or -signal. The child is waited for in
/// up to `waits` waits of `wait_ms` milliseconds and killed when it is still
/// running after them, so that a failure is reported and never hangs.
inline int WaitForChild(::pid_t child, int waits, int wait_ms) {
  constexpr int kMicrosecondsPerMillisecond = 1000;
  // A child that was never started is nobody's: waitpid(-1) and kill(-1) would
  // reap and signal every process there is.
  testing::Expect(child > 0);
  if (child <= 0) {
    return -1;
  }
  int status = 0;
  ::pid_t done = 0;
  for (int waited = 0; waited < waits && done == 0; ++waited) {
    done = ::waitpid(child, &status, WNOHANG);
    if (done == 0) {
      ::usleep(static_cast<useconds_t>(wait_ms * kMicrosecondsPerMillisecond));
    }
  }
  if (done == 0) {
    ::kill(child, SIGKILL);
    ::waitpid(child, &status, 0);
  }
  testing::Expect(done == child);
  // The wait macros come from headers behind <sys/wait.h>.
  // NOLINTBEGIN(misc-include-cleaner)
  return WIFEXITED(status) ? WEXITSTATUS(status) : -WTERMSIG(status);
  // NOLINTEND(misc-include-cleaner)
}

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_TESTS_CHILD_PROCESS_H_
