#include "run_image_editor.h"

#include <string>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/error.h>

#include "browse/core/files_ports.h"
#include "documents/core/document_ports.h"
#include "image_main.h"

namespace solibre::imageeditor {

int RunImageEditor(toolkit::Application &application,
                  documents::DocumentFiles &files, files::FolderSource &folders,
                  const std::string &home, const std::string &icons,
                  const Say &say) {
  const auto connected = application.Connect();
  if (!connected && connected.error() != toolkit::Error::kAlreadyConnected) {
    say("image-editor: cannot connect to the display");
    return 1;
  }
  ImageMain editor(application, files, folders, home, icons);
  if (!editor.Start(application.StartedToOpen())) {
    say("image-editor: cannot make the window");
    return 1;
  }
  const int status = application.Run();
  if (status != 0) {
    const std::string failure = application.LastFailure();
    if (!failure.empty()) {
      say("image-editor: " + failure);
    }
  }
  return status;
}

}  // namespace solibre::imageeditor
