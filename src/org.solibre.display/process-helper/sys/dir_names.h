// The names inside a folder, read with getdents: the one place the helper
// lists a folder, for emptying the workers folder (R14) and for reading the
// kernel's list of processes (R13).
#ifndef SOLIBRE_DISPLAY_PROCESS_HELPER_SYS_DIR_NAMES_H_
#define SOLIBRE_DISPLAY_PROCESS_HELPER_SYS_DIR_NAMES_H_

#include <expected>
#include <string>
#include <vector>

namespace solibre::display {

/// The names of the entries in the folder `folder` is open on, other than "."
/// and "..", or the errno. It reads a descriptor of its own for the folder, so
/// `folder` keeps its place and can be listed again, and every descriptor it
/// opens is closed on every path.
[[nodiscard]] std::expected<std::vector<std::string>, int> NamesIn(int folder);

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_PROCESS_HELPER_SYS_DIR_NAMES_H_
