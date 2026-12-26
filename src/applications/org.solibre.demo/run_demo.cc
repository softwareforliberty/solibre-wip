#include "run_demo.h"

#include <array>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/menu.h>
#include <solibre/toolkit/run.h>
#include <solibre/toolkit/undo_items.h>

#include <solibre/file-chooser/chooser.h>
#include <solibre/file-chooser/folder_chooser.h>
#include <solibre/file-chooser/pins_port.h>
#include <solibre/file-operations/ports.h>

#include "config_watch.h"
#include "demo_window.h"
#include "pages/chooser_maker.h"

namespace solibre::demo {

namespace {

// The demo's File chooser section, made over the file-chooser library's own
// windows.
class FolderChoosers final : public ChooserMaker {
 public:
  explicit FolderChoosers(filechooser::FolderChooser &choosers)
      : choosers_(&choosers) {}

  [[nodiscard]] std::unique_ptr<filechooser::FileChooser> Make(
      filechooser::ChooserAnswers &answers) override {
    return choosers_->Make(answers);
  }

 private:
  filechooser::FolderChooser *choosers_;
};

}  // namespace

void AddDemoMenus(toolkit::Application &application) {
  // The menus are the app's own, then `Edit`, once for every window.
  if (auto edit = application.AddMenu("Edit")) {
    toolkit::Ignore(toolkit::AddUndoItems(application, edit->get()));
  }
  // The View menu shows the check mark and the gutter a plain item keeps
  // (toolkit-polish R51).
  if (auto view = application.AddMenu("View")) {
    if (auto check = view->get().AddItem("Check Mark")) {
      toolkit::MenuItem *const item = &check->get();
      toolkit::Ignore(item->SetChecked(true));
      item->OnPicked(
          [item] { toolkit::Ignore(item->SetChecked(!item->IsChecked())); });
    }
    toolkit::Ignore(view->get().AddItem("Plain Item"));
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
  filechooser::FolderChooser folder_choosers(application, folders, home, pins);
  FolderChoosers choosers(folder_choosers);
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
