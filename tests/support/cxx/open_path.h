// Opening a file and reading a descriptor's flags in the tests of the core's
// system calls, where the C declarations of `open` and `fcntl` are variadic.
#ifndef SOLIBRE_TESTS_SUPPORT_OPEN_PATH_H_
#define SOLIBRE_TESTS_SUPPORT_OPEN_PATH_H_

#include <fcntl.h>

namespace solibre::testing {

/// `open(2)` of `path` with `flags`; -1 on a failure.
inline int OpenPath(const char *path, int flags) {
  // open is variadic in its C declaration.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  return ::open(path, flags);
}

/// The descriptor flags of `fd` (`FD_CLOEXEC`), or -1 when it isn't open.
inline int DescriptorFlags(int fd) {
  // fcntl is variadic in its C declaration.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  return ::fcntl(fd, F_GETFD);
}

}  // namespace solibre::testing

#endif  // SOLIBRE_TESTS_SUPPORT_OPEN_PATH_H_
