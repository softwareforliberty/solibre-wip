// Files' own bundle folder, which other apps' windows show icons from
// (text-editor R18, R31).
#ifndef SOLIBRE_FILES_BROWSE_SYS_BUNDLE_FOLDER_H_
#define SOLIBRE_FILES_BROWSE_SYS_BUNDLE_FOLDER_H_

#include <string>

namespace solibre::files {

/// Files' own bundle folder, `/system/current/applications/files.app`, whose
/// icons other apps' windows show.
[[nodiscard]] std::string FilesBundleFolder();

}  // namespace solibre::files

#endif  // SOLIBRE_FILES_BROWSE_SYS_BUNDLE_FOLDER_H_
