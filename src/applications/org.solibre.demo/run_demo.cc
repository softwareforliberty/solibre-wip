#include "run_demo.h"

#include <memory>
#include <utility>
#include <vector>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/run.h>
#include <solibre/toolkit/undo_stack.h>

#include "demo_window.h"

namespace solibre::demo {

int RunDemo(toolkit::Application &application, DemoWindow::Sleep sleep,
            const toolkit::Say &say) {
  // Each window the demo makes, which its callbacks use until the loop ends.
  std::vector<std::unique_ptr<DemoWindow>> windows;
  return toolkit::RunApplication(
      application, "demo",
      [&application, &sleep, &windows] {
        // The menus are the app's own, then `Edit`, once for every window.
        if (auto edit = application.AddMenu("Edit")) {
          [[maybe_unused]] const auto items =
              toolkit::UndoStack::AddMenuItems(application, edit->get());
        }
        auto demo = DemoWindow::Make(application, sleep);
        if (!demo) {
          return false;
        }
        windows.push_back(std::move(*demo));
        // On `reopen` it opens its window again in its initial state (desktop
        // R58); a window the toolkit refuses changes nothing and says nothing.
        application.OnReopen([&application, &sleep, &windows] {
          if (auto again = DemoWindow::Make(application, sleep)) {
            windows.push_back(std::move(*again));
          }
        });
        return true;
      },
      say);
}

}  // namespace solibre::demo
