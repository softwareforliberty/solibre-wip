// What the document layer's alerts say and offer (text-editor R24 to R28,
// spreadsheet R51). Pure.
#ifndef SOLIBRE_APP_FRAMEWORK_CORE_ALERT_TEXTS_H_
#define SOLIBRE_APP_FRAMEWORK_CORE_ALERT_TEXTS_H_

#include <string>
#include <string_view>
#include <vector>

#include "document_state.h"

namespace solibre::appframework::detail {

/// The words an app chooses for two alerts, which follow the quoted name.
struct AlertWords {
  std::string unreadable;
  std::string too_big;
};

/// The text of the alert `kind` for the file `name`, a display name, and the
/// system's `error` where the alert says it. A Changed alert says what
/// `changed_flags` (R34) tell: edited, undoable.
[[nodiscard]] std::string AlertText(AlertKind kind, const std::string &name,
                                    int error, const AlertWords &words,
                                    int changed_flags = 0);

/// The buttons of the alert `kind`, in order, the last the default.
[[nodiscard]] std::vector<AlertButton> AlertButtons(AlertKind kind);

/// What `button` says.
[[nodiscard]] std::string_view ButtonText(AlertButton button);

}  // namespace solibre::appframework::detail

#endif  // SOLIBRE_APP_FRAMEWORK_CORE_ALERT_TEXTS_H_
