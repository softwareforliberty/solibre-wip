#include "run_text_editor.h"

// jscpd:ignore-start (a source names the headers it uses, as its header does)
#include <array>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/document.h>
#include <solibre/toolkit/document_files.h>
#include <solibre/toolkit/memory.h>
#include <solibre/toolkit/run.h>

#include "browse/core/files_ports.h"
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

int RunTextEditor(toolkit::Application &application,
                  toolkit::DocumentFiles &files, files::FolderSource &folders,
                  files::PinStore &pins, const config::WatchedConfig &sidebar,
                  const std::string &home, const std::string &icons,
                  toolkit::MemoryPort &memory, const toolkit::Say &say) {
  // Each Save or Open window reads the pins, which the watch keeps current.
  files::FolderChooser choosers(
      application, folders, home, icons,
      [&pins]() -> std::vector<std::string> { return pins.Pinned(); });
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
                        std::array<config::WatchedConfig, 1>{sidebar}, say);
        return controller.Start().has_value();
      },
      say);
}

}  // namespace solibre::texteditor
