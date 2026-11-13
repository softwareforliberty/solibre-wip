// Running checks in a child process, for the tests that change what only a
// process of their own may: the signal mask, the capabilities.
#ifndef SOLIBRE_DISPLAY_TESTS_CHILD_PROCESS_H_
#define SOLIBRE_DISPLAY_TESTS_CHILD_PROCESS_H_

#include <sys/wait.h>
#include <unistd.h>

#include "../support/check.h"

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
  CHECK(::waitpid(child, &status, 0) == child);
  // The wait macros come from headers behind <sys/wait.h>.
  // NOLINTBEGIN(misc-include-cleaner)
  CHECK(WIFEXITED(status));
  return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
  // NOLINTEND(misc-include-cleaner)
}

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_TESTS_CHILD_PROCESS_H_
