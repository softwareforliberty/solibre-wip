// The system calls Text Editor's files make that can fail in ways a real
// folder can't be made to (text-editor R22, R24): a read or a write that an
// interrupt cuts, a flush that fails, memory that is gone. A test gives its own
// in their place; the program gives the system's.
#ifndef SOLIBRE_TOOLKIT_SYS_SYSTEM_FILE_CALLS_H_
#define SOLIBRE_TOOLKIT_SYS_SYSTEM_FILE_CALLS_H_

// jscpd:ignore-start (a copy of Text Editor's code, until the shared-file-parts
// adoption run makes Text Editor use this one)
#include <fcntl.h>
#include <sys/random.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

#include <cstddef>
#include <cstdlib>

namespace solibre::toolkit::detail {

/// The calls, each the system's unless a test gives another with the same
/// meaning and errno.
struct FileCalls {
  ssize_t (*read)(int, void *, std::size_t) = &::read;
  ssize_t (*write)(int, const void *, std::size_t) = &::write;
  int (*fsync)(int) = &::fsync;
  int (*fstat)(int, struct stat *) = &::fstat;
  void *(*malloc)(std::size_t) = &std::malloc;
  void *(*realloc)(void *, std::size_t) = &std::realloc;
  ssize_t (*getrandom)(void *, std::size_t, unsigned int) = &::getrandom;
  /// `openat` of a new file `O_CREAT`ed with `mode`.
  int (*create)(int folder, const char *name, int flags, mode_t mode) =
      [](int folder, const char *name, int flags, mode_t mode) {
        // openat is variadic in its C declaration.
        // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
        return ::openat(folder, name, flags, mode);
      };
};

}  // namespace solibre::toolkit::detail

// jscpd:ignore-end
#endif  // SOLIBRE_TOOLKIT_SYS_SYSTEM_FILE_CALLS_H_
