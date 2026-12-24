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

#include <solibre/file-chooser/folder_chooser.h>
#include <solibre/file-chooser/pins_port.h>
#include "config_watch.h"
#include "text_document.h"
// jscpd:ignore-end

namespace solibre::texteditor {

namespace {

// What the controller's alerts say, and what its Save window suggests.
toolkit::DocumentOptions TextEditorOptions() {
  toolkit::DocumentOptions options;
  options.alert_title = "Text Editor";
  options.unreadable = " can't be opened because it isn't UTF-8 text.";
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
                  const std::string &home, toolkit::MemoryPort &memory,
                  const toolkit::Say &say) {
  // jscpd:ignore-end
  // Each Save or Open window reads the pins when it opens, and follows a change
  // while it is open (pinned-folders R39).
  filechooser::FolderChooser choosers(application, folders, home, &pins);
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
