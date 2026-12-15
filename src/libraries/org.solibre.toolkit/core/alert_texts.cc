#include "alert_texts.h"

#include <cstddef>
#include <cstring>
#include <string>
#include <vector>

#include "document_state.h"
// jscpd:ignore-start (a copy of Text Editor's code, until the shared-file-parts
// adoption run makes Text Editor use this one)

namespace solibre::toolkit::detail {

std::string AlertText(AlertKind kind, const std::string &name, int error,
                      const AlertWords &words) {
  const std::string quoted = "\xE2\x80\x9C" + name + "\xE2\x80\x9D";
  switch (kind) {
    case AlertKind::kNotAFile:
      return quoted + " can't be opened because it isn't a file.";
    case AlertKind::kNoMemory:
      return quoted + " can't be opened because there isn't enough memory.";
    case AlertKind::kNotText:
      return quoted + words.not_text;
    case AlertKind::kOpenFailed:
      return quoted + " can't be opened: " + std::strerror(error);
    case AlertKind::kSaveFailed:
      return quoted + " couldn't be saved: " + std::strerror(error);
    case AlertKind::kReplace:
      return quoted + " already exists. Replace it?";
    case AlertKind::kSaveChanges:
      return "Save changes to " + quoted + "?";
    case AlertKind::kTooBig:
      return quoted + words.too_big;
  }
  return {};
}

std::vector<AlertButton> AlertButtons(AlertKind kind) {
  switch (kind) {
    case AlertKind::kReplace:
      return {AlertButton::kCancel, AlertButton::kReplace};
    case AlertKind::kSaveChanges:
      return {AlertButton::kDontSave, AlertButton::kCancel, AlertButton::kSave};
    case AlertKind::kNotAFile:
    case AlertKind::kNoMemory:
    case AlertKind::kNotText:
    case AlertKind::kOpenFailed:
    case AlertKind::kSaveFailed:
    case AlertKind::kTooBig:
      break;
  }
  return {AlertButton::kOk};
}

std::string ButtonText(AlertButton button) {
  switch (button) {
    case AlertButton::kOk:
      return "OK";
    case AlertButton::kCancel:
      return "Cancel";
    case AlertButton::kReplace:
      return "Replace";
    case AlertButton::kDontSave:
      return "Don't Save";
    case AlertButton::kSave:
      return "Save";
  }
  return {};
}

std::size_t AlertCancel(AlertKind kind) {
  const std::vector<AlertButton> buttons = AlertButtons(kind);
  for (std::size_t each = 0; each < buttons.size(); ++each) {
    if (buttons.at(each) == AlertButton::kCancel) {
      return each;
    }
  }
  return 0;
}

}  // namespace solibre::toolkit::detail
// jscpd:ignore-end
