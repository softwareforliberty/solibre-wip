#include "run_text_editor.h"

// jscpd:ignore-start (a source names the headers it uses, as its header does)
#include <array>
#include <memory>
#include <optional>

#include <solibre/app-framework/document.h>
#include <solibre/app-framework/document_files.h>
#include <solibre/app-framework/file_chooser.h>
#include <solibre/memory/memory.h>
#include <solibre/toolkit/application.h>
#include <solibre/toolkit/run.h>

#include "config_watch.h"
#include "text_document.h"
#include "view_menu.h"
// jscpd:ignore-end

namespace solibre::texteditor {

namespace {

// What the controller's alerts say, and what its Save window suggests.
appframework::DocumentOptions TextEditorOptions() {
  appframework::DocumentOptions options;
  options.alert_title = "Text Editor";
  options.unreadable = " can't be opened because it isn't UTF-8 text.";
  options.untitled_name = "Untitled.txt";
  options.edit_menu = true;
  return options;
}

}  // namespace

// jscpd:ignore-start (a definition repeats its declaration)
int RunTextEditor(toolkit::Application &application,
                  appframework::DocumentFiles &files,
                  appframework::FileChoosers &choosers,
                  const config::WatchedConfig &pinned_places,
                  memory::MemoryPort &memory, const toolkit::Say &say) {
  // jscpd:ignore-end
  // Made before the controller, so every document's factory holds it and it
  // outlives them all.
  ViewMenu view(application);
  appframework::DocumentController controller(
      application, files, choosers,
      [&application, &memory, &view] {
        return std::make_unique<TextDocument>(application, memory, view);
      },
      TextEditorOptions());
  // Made once the display is connected, in `start`, and gone when the run ends.
  std::optional<config::ConfigWatches<toolkit::Application>> watches;
  return toolkit::RunApplication(
      application, "text-editor",
      [&] {
        watches.emplace(application, "text-editor",
                        std::array<config::WatchedConfig, 1>{pinned_places},
                        say);
        const bool started = controller.Start().has_value();
        // After the controller's `Edit` menu, which `Start` made.
        view.AddMenu();
        return started;
      },
      say);
}

}  // namespace solibre::texteditor
