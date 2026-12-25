#include <solibre/file-chooser/folder_chooser.h>

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>

#include <solibre/toolkit/application.h>

// jscpd:ignore-start (the headers of the entry header it implements)
#include <solibre/file-chooser/chooser.h>
#include <solibre/file-chooser/pins_port.h>
#include <solibre/file-operations/ports.h>
// jscpd:ignore-end

#include "chooser_window.h"

namespace solibre::filechooser {

FolderChooser::FolderChooser(
    toolkit::Application &application, fileoperations::FolderSource &source,
    std::string home, std::optional<std::reference_wrapper<PinStore>> pins)
    : application_(&application),
      source_(&source),
      home_(std::move(home)),
      pins_(pins),
      open_(std::make_shared<OpenWindows>()) {
  if (!pins_) {
    return;
  }
  // The store outlives this and has no way to drop a listener, so the
  // listener holds the windows only while they are there.
  pins_->get().OnChanged([held = std::weak_ptr<OpenWindows>(open_)] {
    if (const auto open = held.lock()) {
      open->PinsChanged();
    }
  });
}

std::unique_ptr<FileChooser> FolderChooser::Make(ChooserAnswers &answers) {
  return MakeChooserWindow(*application_, *source_, home_, answers,
                           pins_ ? &pins_->get() : nullptr, open_);
}

}  // namespace solibre::filechooser
