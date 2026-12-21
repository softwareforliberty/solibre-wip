// What the Properties window shows of an entry (files-app R27, R28): its
// title and rows, with a folder's count read the way the folder list reads
// it. Pure; the file system and the folders are read through the ports.
#ifndef SOLIBRE_FILES_CORE_PROPERTIES_H_
#define SOLIBRE_FILES_CORE_PROPERTIES_H_

#include <optional>
#include <string>
#include <vector>

#include <solibre/file-operations/places.h>
#include <solibre/file-operations/ports.h>
#include "browse/core/files_ports.h"
#include "system_ports.h"
#include "texts.h"

namespace solibre::files {

/// The Properties window's title and rows.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// Plain values that the view draws.
struct PropertiesView {
  std::string title;
  std::vector<PropertyRow> rows;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// The Properties of the entry at `path`, or nothing when it can't be
/// described. `row_kind_text` is the kind the folder list shows for the entry,
/// when it shows it; `hidden` is the window's hidden setting, which a folder's
/// count follows, the home folder's `library` included.
[[nodiscard]] std::optional<PropertiesView> PropertiesOf(
    const fileoperations::Places &places, fileoperations::FileSystem &files,
    fileoperations::FolderSource &folders, const std::string &path, bool hidden,
    const std::optional<std::string> &row_kind_text);

}  // namespace solibre::files

#endif  // SOLIBRE_FILES_CORE_PROPERTIES_H_
