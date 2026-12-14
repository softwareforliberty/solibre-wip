// Image Editor's whole run (image-editor R39): the connection to the display,
// the windows and the loop, and the line each failure says, so a test can
// check them without a display or a terminal.
#ifndef SOLIBRE_IMAGE_EDITOR_RUN_IMAGE_EDITOR_H_
#define SOLIBRE_IMAGE_EDITOR_RUN_IMAGE_EDITOR_H_

#include <functional>
#include <string>

#include <solibre/toolkit/application.h>

#include "browse/core/files_ports.h"
#include "documents/core/document_ports.h"

namespace solibre::imageeditor {

/// Where Image Editor says why it failed: one line, with no newline.
using Say = std::function<void(const std::string &)>;

/// Connects `application` to the display (one that is connected already runs
/// as it is), starts Image Editor over `files` and `folders`, whose Save and
/// Open windows show the folders below `home` with the icons of the folder
/// `icons`, and runs the loop. Each failure is one line to `say`:
/// `image-editor: cannot connect to the display`, `image-editor: cannot make
/// the window`, or `image-editor: <cause>`. The exit status is what `Run`
/// gave, and 1 for each failure above.
[[nodiscard]] int RunImageEditor(toolkit::Application &application,
                                 documents::DocumentFiles &files,
                                 files::FolderSource &folders,
                                 const std::string &home,
                                 const std::string &icons, const Say &say);

}  // namespace solibre::imageeditor

#endif  // SOLIBRE_IMAGE_EDITOR_RUN_IMAGE_EDITOR_H_
