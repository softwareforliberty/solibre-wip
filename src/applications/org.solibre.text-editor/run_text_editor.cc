#include "run_text_editor.h"

#include <functional>
#include <string>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/error.h>

#include "browse/core/files_ports.h"
#include "core/editor_ports.h"
#include "editor_main.h"

namespace solibre::texteditor {

int RunTextEditor(toolkit::Application &application, DocumentFiles &files,
                  files::FolderSource &folders, files::Clock &clock,
                  files::PinStore &pins, const std::function<void()> &pump,
                  const std::string &home, const std::string &icons,
                  const Say &say) {
  const auto connected = application.Connect();
  if (!connected && connected.error() != toolkit::Error::kAlreadyConnected) {
    say("text-editor: cannot connect to the display");
    return 1;
  }
  EditorMain editor(application, files, folders, clock, pins, pump, home,
                    icons);
  if (!editor.Start(application.StartedToOpen())) {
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

}  // namespace solibre::texteditor
