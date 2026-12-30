#include "alert_texts.h"

#include <cstddef>
#include <cstring>
#include <string>
#include <string_view>
#include <vector>

#include "document_state.h"

namespace solibre::appframework::detail {

namespace {

// The Changed alert's text for the quoted file name and the flags (R34, the
// Alerts table).
std::string ChangedText(const std::string &quoted, int changed_flags) {
  const std::string text = quoted +
                           " was modified elsewhere and has diverged from "
                           "this version. Reload it?";
  const bool edited = (changed_flags & kChangedEdited) != 0;
  if ((changed_flags & kChangedUndoable) != 0) {
    return edited ? text + " You can undo the reload." : text;
  }
  return text + (edited
                     ? " Reloading discards your changes and can't be undone."
                     : " The reload can't be undone.");
}

}  // namespace

std::string AlertText(AlertKind kind, const std::string &name, int error,
                      const AlertWords &words, int changed_flags) {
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
    case AlertKind::kChanged:
      return ChangedText(quoted, changed_flags);
  }
  return {};
}

std::vector<AlertButton> AlertButtons(AlertKind kind) {
  switch (kind) {
    case AlertKind::kReplace:
      return {AlertButton::kCancel, AlertButton::kReplace};
    case AlertKind::kSaveChanges:
      return {AlertButton::kDontSave, AlertButton::kCancel, AlertButton::kSave};
    case AlertKind::kChanged:
      return {AlertButton::kKeepAsIs, AlertButton::kReload};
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

std::string_view ButtonText(AlertButton button) {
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
    case AlertButton::kKeepAsIs:
      return "Keep As-Is";
    case AlertButton::kReload:
      return "Reload";
  }
  return {};
}

}  // namespace solibre::appframework::detail
