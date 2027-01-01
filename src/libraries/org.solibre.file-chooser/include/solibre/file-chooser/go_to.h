// Go to Folder (files-app R15, Q1): the text a folder is shown as, and the
// folder the text typed names, resolved so that no link leads outside the home
// folder. Pure.
#ifndef SOLIBRE_FILE_CHOOSER_GO_TO_H_
#define SOLIBRE_FILE_CHOOSER_GO_TO_H_

#include <cstdint>
#include <expected>
#include <string>

#include <solibre/file-chooser/browser.h>
#include <solibre/file-chooser/reach.h>
#include <solibre/file-operations/places.h>
#include <solibre/file-operations/ports.h>

namespace solibre::filechooser {

/// Why Go to Folder refuses a text.
enum class GoToReason : std::uint8_t {
  kNotPath,
  kOutsideHome,
  kNoFolder,
  kTrash
};

/// A refusal: its reason, and for `kNoFolder` the path that was typed, which
/// its line names.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain value.
struct GoToRefusal {
  /// Why the text was refused.
  GoToReason reason;
  /// The path that was typed, for `kNoFolder`.
  std::string path;

  /// Whether both name the same refusal.
  bool operator==(const GoToRefusal &other) const = default;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// The text that shows the folder at `path`: `~` for the home folder, `~/p`
/// for the path `p` below it (in the Trash, `~/library/trash/items` or
/// `~/library/trash/items/p`); a path outside the home folder is shown as
/// itself.
[[nodiscard]] std::string ShownText(const fileoperations::Places &places,
                                    const std::string &path);

/// The folder `text` names, to show: `~` is the home folder, `~/p` a path
/// below it, else an absolute path, trailing `/`s ignored but for `/` itself.
/// Empty or relative text and a path with an empty, `.` or `..` segment are
/// refused with `kNotPath`. With a `reach` of the home extent, a path outside
/// the home folder, or one that resolves, links followed, outside the home
/// folder (itself resolved), is refused with `kOutsideHome`. A path that
/// doesn't resolve to a folder is refused with `kNoFolder`. With a `reach`
/// that doesn't reach the folder, one at or below the Trash folder, the text
/// is refused with `kTrash`.
/// The path is resolved by `folders`, which also says whether it is a folder.
/// A folder at or below the home folder is given by its path below it as Files
/// names it, not its resolved one, so that its windows stay in the home
/// folder; any other by its resolved path.
[[nodiscard]] std::expected<std::string, GoToRefusal> GoTo(
    const std::string &text, fileoperations::FolderSource &folders,
    const fileoperations::Places &places, Reach reach);

}  // namespace solibre::filechooser

#endif  // SOLIBRE_FILE_CHOOSER_GO_TO_H_
