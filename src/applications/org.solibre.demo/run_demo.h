// The demo's whole run (toolkit-demo R4, R57, R58): the connection to the
// display, the window and the loop, and the line each failure says, so a test
// can check them without a display or a terminal.
#ifndef SOLIBRE_DEMO_RUN_DEMO_H_
#define SOLIBRE_DEMO_RUN_DEMO_H_

#include <string>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/run.h>

#include <solibre/file-operations/ports.h>

#include "demo_window.h"

namespace solibre::demo {

/// Adds the demo's menus to `application`, after its app menu: `Edit`, of
/// the ready-made `Undo` and `Redo` (toolkit-parts R50, R57).
void AddDemoMenus(toolkit::Application &application);

/// Connects `application` to the display (one that is connected already runs
/// as it is), makes the demo's window, whose Save and Open windows show the
/// folders `folders` lists below `home` and no pinned folder (toolkit-showcase
/// R41), with `sleep` for the freeze button, makes it again in its initial
/// state on each `reopen`, and runs the loop. Each failure is one line to
/// `say`: `demo: cannot connect to the display`, `demo: cannot make the
/// window`, or, when `Run` gave a status other than 0 for a cause, `demo:
/// <cause>`. The exit status: what `Run` gave, which closing the window no
/// longer ends (desktop R46); 1 for each failure above.
[[nodiscard]] int RunDemo(toolkit::Application &application,
                          fileoperations::FolderSource &folders,
                          const std::string &home, DemoWindow::Sleep sleep,
                          const toolkit::Say &say);

}  // namespace solibre::demo

#endif  // SOLIBRE_DEMO_RUN_DEMO_H_
