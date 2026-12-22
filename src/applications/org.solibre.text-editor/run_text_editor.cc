#include "run_text_editor.h"
#include <solibre/file-operations/ports.h>

// jscpd:ignore-start (a source names the headers it uses, as its header does)
#include <array>
#include <memory>
#include <optional>
#include <string>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/document.h>
#include <solibre/toolkit/document_files.h>
#include <solibre/toolkit/memory.h>
#include <solibre/toolkit/run.h>

#include <solibre/file-chooser/pins_port.h>
#include "browse/folder_chooser.h"
#include "config_watch.h"
#include "text_document.h"
// jscpd:ignore-end

namespace solibre::texteditor {

namespace {

// What the controller's alerts say, and what its Save window suggests.
toolkit::DocumentOptions TextEditorOptions() {
  toolkit::DocumentOptions options;
  options.alert_title = "Text Editor";
  options.untitled_name = "Untitled.txt";
  options.edit_menu = true;
  return options;
}

}  // namespace

// jscpd:ignore-start (a definition repeats its declaration)
int RunTextEditor(toolkit::Application &application,
                  toolkit::DocumentFiles &files,
                  fileoperations::FolderSource &folders,
                  filechooser::PinStore &pins,
                  const config::WatchedConfig &pinned_places,
                  const std::string &home, const std::string &icons,
                  toolkit::MemoryPort &memory, const toolkit::Say &say) {
  // jscpd:ignore-end
  // Each Save or Open window reads the pins when it opens, and follows a change
  // while it is open (pinned-folders R39).
  files::FolderChooser choosers(application, folders, home, icons,
                                [&pins] { return pins.Pinned(); });
  // The store outlives this run and has no way to drop a listener, so the
  // listener holds the choosers only while `alive` does.
  const auto alive = std::make_shared<const bool>(true);
  pins.OnChanged([&choosers, held = std::weak_ptr<const bool>(alive)] {
    if (!held.expired()) {
      choosers.PinsChanged();
    }
  });
  toolkit::DocumentController controller(
      application, files, choosers,
      [&application, &memory] {
        return std::make_unique<TextDocument>(application, memory);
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
        return controller.Start().has_value();
      },
      say);
}

}  // namespace solibre::texteditor
