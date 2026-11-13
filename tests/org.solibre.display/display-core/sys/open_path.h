// Opening a file in the tests of the core's system calls, where `open`'s C
// declaration is variadic.
#ifndef SOLIBRE_DISPLAY_TESTS_OPEN_PATH_H_
#define SOLIBRE_DISPLAY_TESTS_OPEN_PATH_H_

#include <fcntl.h>

namespace solibre::display {

/// `open(2)` of `path` with `flags`; -1 on a failure.
inline int OpenPath(const char *path, int flags) {
  // open is variadic in its C declaration.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  return ::open(path, flags);
}

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_TESTS_OPEN_PATH_H_
