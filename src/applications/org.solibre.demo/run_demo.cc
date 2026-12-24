#include "run_demo.h"

#include <array>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/run.h>
#include <solibre/toolkit/undo_stack.h>

#include <solibre/file-chooser/folder_chooser.h>
#include <solibre/file-chooser/pins_port.h>
#include <solibre/file-operations/ports.h>

#include "config_watch.h"
#include "demo_window.h"

namespace solibre::demo {

void AddDemoMenus(toolkit::Application &application) {
  // The menus are the app's own, then `Edit`, once for every window.
  if (auto edit = application.AddMenu("Edit")) {
    toolkit::Ignore(toolkit::UndoStack::AddMenuItems(application, edit->get()));
  }
}

// jscpd:ignore-start (a definition repeats its declaration)
int RunDemo(toolkit::Application &application,
            fileoperations::FolderSource &folders, filechooser::PinStore &pins,
            const config::WatchedConfig &pinned_places, const std::string &home,
            DemoWindow::Sleep sleep, const toolkit::Say &say) {
  // jscpd:ignore-end
  // The Save and Open windows, which show the pinned folders and follow a
  // change while they are open (adoption R2).
  filechooser::FolderChooser choosers(application, folders, home, &pins);
  // Each window the demo makes, which its callbacks use until the loop ends.
  std::vector<std::unique_ptr<DemoWindow>> windows;
  // Made once the display is connected, in `start`, and gone when the run ends.
  std::optional<config::ConfigWatches<toolkit::Application>> watches;
  return toolkit::RunApplication(
      application, "demo",
      [&application, &choosers, &sleep, &windows, &watches, &pinned_places,
       &say] {
        watches.emplace(application, "demo",
                        std::array<config::WatchedConfig, 1>{pinned_places},
                        say);
        AddDemoMenus(application);
        auto demo = DemoWindow::Make(application, choosers, sleep);
        if (!demo) {
          return false;
        }
        windows.push_back(std::move(*demo));
        // On `reopen` it opens its window again in its initial state (desktop
        // R58); a window the toolkit refuses changes nothing and says nothing.
        application.OnReopen([&application, &choosers, &sleep, &windows] {
          if (auto again = DemoWindow::Make(application, choosers, sleep)) {
            windows.push_back(std::move(*again));
          }
        });
        return true;
      },
      say);
}

}  // namespace solibre::demo
