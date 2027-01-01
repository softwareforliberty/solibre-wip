// The Save and Open windows' lines of text (file-libraries R6, Messages):
// private to the library.
#ifndef SOLIBRE_FILE_CHOOSER_VIEWS_MESSAGES_H_
#define SOLIBRE_FILE_CHOOSER_VIEWS_MESSAGES_H_

#include <string>

#include <solibre/file-chooser/go_to.h>

namespace solibre::filechooser {

/// The line a refused Go to Folder shows in the Save and Open windows: Files'
/// own texts differ for a path outside the home folder.
[[nodiscard]] inline std::string WindowGoToLine(const GoToRefusal &refusal) {
  switch (refusal.reason) {
    case GoToReason::kNotPath:
    case GoToReason::kOutsideHome:
      return "Only folders in your home folder can be shown";
    case GoToReason::kNoFolder:
      return "There's no folder at " + refusal.path;
    case GoToReason::kTrash:
      return "The Trash can't be shown here";
  }
  return "";
}

}  // namespace solibre::filechooser

#endif  // SOLIBRE_FILE_CHOOSER_VIEWS_MESSAGES_H_
