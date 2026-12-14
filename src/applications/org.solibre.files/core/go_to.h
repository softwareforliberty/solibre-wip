// Go to Folder (files-app R15, Q1): the text a folder is shown as, and the
// folder the text typed names, resolved so that no link leads outside the home
// folder. Pure.
#ifndef SOLIBRE_FILES_CORE_GO_TO_H_
#define SOLIBRE_FILES_CORE_GO_TO_H_

#include <expected>
#include <string>

#include "browse/core/places.h"
#include "failure.h"
#include "system_ports.h"

namespace solibre::files {

/// The text that shows the folder at `path`: `~` for the home folder, `~/p`
/// for the path `p` below it (in the Trash, `~/library/trash/items` or
/// `~/library/trash/items/p`).
[[nodiscard]] std::string ShownText(const Places &places,
                                    const std::string &path);

/// The folder `text` names, to show: `~` is the home folder, `~/p` a path
/// below it, else an absolute path, a trailing `/` ignored. Empty or relative
/// text, a path with an empty, `.` or `..` segment, and a path that resolves,
/// links followed, outside the home folder (itself resolved), are refused with
/// `kOutsideHome`; a path that doesn't resolve to a folder with `kNoFolder`.
/// The folder is given by its path below the home folder as Files names it,
/// not its resolved one, so that its windows stay in the home folder.
[[nodiscard]] std::expected<std::string, Failure> GoTo(const std::string &text,
                                                       FileSystem &files,
                                                       const Places &places);

}  // namespace solibre::files

#endif  // SOLIBRE_FILES_CORE_GO_TO_H_
