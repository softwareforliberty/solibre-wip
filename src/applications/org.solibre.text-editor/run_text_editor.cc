#include "run_text_editor.h"

// jscpd:ignore-start (a source names the headers it uses, as its header does)
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/document.h>
#include <solibre/toolkit/document_files.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/memory.h>

#include "browse/core/files_ports.h"
#include "browse/folder_chooser.h"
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

// jscpd:ignore-start (the document apps run alike, until the toolkit runs them)
int RunTextEditor(toolkit::Application &application,
                  toolkit::DocumentFiles &files, files::FolderSource &folders,
                  files::PinStore &pins, const std::function<void()> &pump,
                  const std::string &home, const std::string &icons,
                  toolkit::MemoryPort &memory, const Say &say) {
  const auto connected = application.Connect();
  if (!connected && connected.error() != toolkit::Error::kAlreadyConnected) {
    say("text-editor: cannot connect to the display");
    return 1;
  }
  // Each Save or Open window pumps the config first, then reads the pins.
  files::FolderChooser choosers(application, folders, home, icons,
                                [&pins, &pump]() -> std::vector<std::string> {
                                  pump();
                                  return pins.Pinned();
                                });
  toolkit::DocumentController controller(
      application, files, choosers,
      [&application, &memory] {
        return std::make_unique<TextDocument>(application, memory);
      },
      TextEditorOptions());
  if (!controller.Start()) {
    say("text-editor: cannot make the window");
    return 1;
  }
  const int status = application.Run();
  if (status != 0) {
    const std::string failure = application.LastFailure();
    if (!failure.empty()) {
      say("text-editor: " + failure);
    }
  }
  return status;
}

// jscpd:ignore-end

}  // namespace solibre::texteditor
