// The demo's whole run (toolkit-demo R4, R57, R58): the connection to the
// display, the window and the loop, and the line each failure says, so a test
// can check them without a display or a terminal.
#ifndef SOLIBRE_DEMO_RUN_DEMO_H_
#define SOLIBRE_DEMO_RUN_DEMO_H_

#include <string>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/run.h>

#include <solibre/file-chooser/pins_port.h>
#include <solibre/file-operations/ports.h>

#include "config_watch.h"
#include "demo_window.h"

namespace solibre::demo {

/// Adds the demo's menus to `application`, after its app menu: `Edit`, of
/// the ready-made `Undo` and `Redo` (toolkit-parts R50, R57).
void AddDemoMenus(toolkit::Application &application);

/// Connects `application` to the display (one that is connected already runs
/// as it is), makes the demo's window, whose Save and Open windows show the
/// folders `folders` lists below `home` and the pinned folders `pins` holds,
/// which they follow while they are open (adoption R2), with `sleep` for the
/// freeze button, makes it again in its initial state on each `reopen`,
/// watches the descriptor of `pinned_places`, the config `pins` reads, on the
/// loop as soon as it is connected, and runs the loop (config R8, R10). Each
/// failure is one line to `say`: `demo: cannot connect to the display`,
/// `demo: cannot make the window`, `demo: cannot watch the pinned-places
/// config` for a refused watch, which leaves the demo running, or, when `Run`
/// gave a status other than 0 for a cause, `demo: <cause>`. The exit status:
/// what `Run` gave, which closing the window no longer ends (desktop R46); 1
/// for each failure above.
[[nodiscard]] int RunDemo(toolkit::Application &application,
                          fileoperations::FolderSource &folders,
                          filechooser::PinStore &pins,
                          const config::WatchedConfig &pinned_places,
                          const std::string &home, DemoWindow::Sleep sleep,
                          const toolkit::Say &say);

}  // namespace solibre::demo

#endif  // SOLIBRE_DEMO_RUN_DEMO_H_
