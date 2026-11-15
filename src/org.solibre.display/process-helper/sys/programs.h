// The two programs the process helper starts, opened while the privileges that
// find them remain.
#ifndef SOLIBRE_DISPLAY_PROCESS_HELPER_SYS_PROGRAMS_H_
#define SOLIBRE_DISPLAY_PROCESS_HELPER_SYS_PROGRAMS_H_

#include <expected>
#include <string_view>

#include "kit/unique_fd.h"

namespace solibre::display {

/// Opens the program at `path` for a start by `execveat` later, with
/// `O_PATH | O_CLOEXEC`, so the helper can run it after it has given up the
/// privileges to find it; or the errno.
[[nodiscard]] std::expected<kit::UniqueFd, int> OpenProgram(
    std::string_view path);

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_PROCESS_HELPER_SYS_PROGRAMS_H_
