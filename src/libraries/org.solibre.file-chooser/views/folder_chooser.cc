#include <solibre/file-chooser/folder_chooser.h>

#include <memory>
#include <string>
#include <utility>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/file_chooser.h>

#include <solibre/file-chooser/pins_port.h>
#include <solibre/file-operations/ports.h>

#include "chooser_window.h"

namespace solibre::filechooser {

FolderChooser::FolderChooser(toolkit::Application &application,
                             fileoperations::FolderSource &source,
                             std::string home, PinStore *pins)
    : application_(&application),
      source_(&source),
      home_(std::move(home)),
      pins_(pins),
      open_(std::make_shared<OpenWindows>()) {
  if (pins_ == nullptr) {
    return;
  }
  // The store outlives this and has no way to drop a listener, so the
  // listener holds the windows only while they are there.
  pins_->OnChanged([held = std::weak_ptr<OpenWindows>(open_)] {
    if (const auto open = held.lock()) {
      open->PinsChanged();
    }
  });
}

std::unique_ptr<toolkit::FileChooser> FolderChooser::Make(
    toolkit::ChooserAnswers &answers) {
  return MakeChooserWindow(*application_, *source_, home_, answers, pins_,
                           open_);
}

}  // namespace solibre::filechooser
