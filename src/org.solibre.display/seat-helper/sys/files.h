// The file operations that the helper's `main.cc` needs and may not make
// itself, as it includes no system header.
#ifndef SOLIBRE_DISPLAY_SEAT_HELPER_SYS_FILES_H_
#define SOLIBRE_DISPLAY_SEAT_HELPER_SYS_FILES_H_

#include <expected>
#include <string>
#include <string_view>

#include "shared/unique_fd.h"

namespace solibre::display {

/// Opens the folder at `path`, which is not a link, for reading beneath;
/// or the errno.
[[nodiscard]] std::expected<UniqueFd, int> OpenFolder(std::string_view path);

/// Opens the program at `path` for a start by `execveat` later, with
/// `O_PATH | O_CLOEXEC`, so the helper can run it after it has given up the
/// privileges to find it; or the errno.
[[nodiscard]] std::expected<UniqueFd, int> OpenProgram(std::string_view path);

/// Removes the file at `path`, which is done when none is there; or the errno.
[[nodiscard]] std::expected<void, int> RemoveFile(std::string_view path);

/// What the errno means, in words.
[[nodiscard]] std::string ErrorText(int error);

/// Writes the line and a newline to the helper's stderr, which is the kernel
/// log, in one write.
void PrintLine(std::string_view line);

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_SEAT_HELPER_SYS_FILES_H_
