// Text Editor's whole run (text-editor R29): the connection to the display,
// the windows and the loop, and the line each failure says, so a test can
// check them without a display or a terminal.
#ifndef SOLIBRE_TEXT_EDITOR_RUN_TEXT_EDITOR_H_
#define SOLIBRE_TEXT_EDITOR_RUN_TEXT_EDITOR_H_

#include <functional>
#include <string>

#include <solibre/toolkit/application.h>

#include "browse/core/files_ports.h"
#include "core/editor_ports.h"

namespace solibre::texteditor {

/// Where Text Editor says why it failed: one line, with no newline.
using Say = std::function<void(const std::string &)>;

/// Connects `application` to the display (one that is connected already runs
/// as it is), starts Text Editor over `files` and `folders`, read by `clock`,
/// whose Save and Open windows show the folders below `home` with the icons of
/// the folder `icons` and the pinned folders `pins` holds, `pump` having done
/// the config's work that is due as each opens, and runs the loop. Each failure
/// is one line to `say`: `text-editor: cannot connect to the display`,
/// `text-editor: cannot make the window`, or, when `Run` gave a status other
/// than 0 for a cause, `text-editor: <cause>`. The exit status is what `Run`
/// gave, and 1 for each failure above.
[[nodiscard]] int RunTextEditor(toolkit::Application &application,
                                DocumentFiles &files,
                                files::FolderSource &folders,
                                files::Clock &clock, files::PinStore &pins,
                                const std::function<void()> &pump,
                                const std::string &home,
                                const std::string &icons, const Say &say);

}  // namespace solibre::texteditor

#endif  // SOLIBRE_TEXT_EDITOR_RUN_TEXT_EDITOR_H_
