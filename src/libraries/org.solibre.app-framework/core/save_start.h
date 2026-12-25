// Where the Save window of a document whose file is gone starts (file-tracking
// R11): the file's last name in the folder it last had. Pure.
#ifndef SOLIBRE_APP_FRAMEWORK_CORE_SAVE_START_H_
#define SOLIBRE_APP_FRAMEWORK_CORE_SAVE_START_H_

#include <string>
#include <string_view>

namespace solibre::appframework::detail {

/// The folder and the name a Save window begins with.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
struct SaveStart {
  /// The folder the file last had: empty when its path holds no `/`. The
  /// framework's edge uses it only when it exists below the home folder and
  /// outside the Trash.
  std::string folder;
  /// The file's last name, or `untitled` when it isn't valid UTF-8.
  std::string name;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// The start of a Save window for the document whose file was last at
/// `last_path`; `untitled` names it when that path's name can't be shown.
[[nodiscard]] SaveStart SaveStartOf(std::string_view last_path,
                                    std::string_view untitled);

}  // namespace solibre::appframework::detail

#endif  // SOLIBRE_APP_FRAMEWORK_CORE_SAVE_START_H_
