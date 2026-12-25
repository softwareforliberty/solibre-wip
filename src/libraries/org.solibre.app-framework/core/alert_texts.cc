#include "alert_texts.h"

#include <cstddef>
#include <cstring>
#include <string>
#include <vector>

#include "document_state.h"

namespace solibre::appframework::detail {

std::string AlertText(AlertKind kind, const std::string &name, int error,
                      const AlertWords &words) {
  const std::string quoted = "\xE2\x80\x9C" + name + "\xE2\x80\x9D";
  switch (kind) {
    case AlertKind::kNotAFile:
      return quoted + " can't be opened because it isn't a file.";
    case AlertKind::kNoMemory:
      return quoted + " can't be opened because there isn't enough memory.";
    case AlertKind::kUnreadable:
      return quoted + words.unreadable;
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
    case AlertKind::kUnreadable:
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

}  // namespace solibre::appframework::detail
