// The programs the process helper starts: the display bundle's two, opened
// while the privileges that find them remain, and an app's entry.
#ifndef SOLIBRE_DISPLAY_PROCESS_HELPER_SYS_PROGRAMS_H_
#define SOLIBRE_DISPLAY_PROCESS_HELPER_SYS_PROGRAMS_H_

#include <cstdint>
#include <expected>
#include <string>

#include "kit/unique_fd.h"

namespace solibre::display {

/// Opens the program at `path` for a start by `execveat` later, with
/// `O_PATH | O_CLOEXEC`, so the helper can run it after it has given up the
/// privileges to find it, by `openat2` with the restrictions in `resolve`
/// (`RESOLVE_NO_SYMLINKS` for an app's entry, desktop R10). Gives the file,
/// or the errno: `ENOENT` for a missing path, `ELOOP` for a symlink that
/// `resolve` forbids, `EACCES` for one that is not a regular file.
[[nodiscard]] std::expected<kit::UniqueFd, int> OpenProgram(
    const std::string &path, std::uint64_t resolve = 0);

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_PROCESS_HELPER_SYS_PROGRAMS_H_
