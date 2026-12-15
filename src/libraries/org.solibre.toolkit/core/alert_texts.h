// What the document layer's alerts say and offer (text-editor R24 to R28,
// spreadsheet R51). Pure.
#ifndef SOLIBRE_TOOLKIT_CORE_ALERT_TEXTS_H_
#define SOLIBRE_TOOLKIT_CORE_ALERT_TEXTS_H_

#include <string>
#include <vector>

#include "document_state.h"

namespace solibre::toolkit::detail {

/// The words an app chooses for two alerts, which follow the quoted name.
struct AlertWords {
  std::string not_text;
  std::string too_big;
};

/// The text of the alert `kind` for the file `name`, a display name, and the
/// system's `error` where the alert says it.
[[nodiscard]] std::string AlertText(AlertKind kind, const std::string &name,
                                    int error, const AlertWords &words);

/// The buttons of the alert `kind`, in order, the last the default.
[[nodiscard]] std::vector<AlertButton> AlertButtons(AlertKind kind);

/// What `button` says.
[[nodiscard]] std::string ButtonText(AlertButton button);

/// The index among `AlertButtons(kind)` of the button Escape and the close
/// button answer with: Cancel when there is one, else the only button.
[[nodiscard]] std::size_t AlertCancel(AlertKind kind);

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_CORE_ALERT_TEXTS_H_
