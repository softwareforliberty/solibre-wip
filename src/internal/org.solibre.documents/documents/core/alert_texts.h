// What each alert says and which buttons answer it (text-editor R27, Alerts),
// titled with the app's own title. Pure.
#ifndef SOLIBRE_DOCUMENTS_CORE_ALERT_TEXTS_H_
#define SOLIBRE_DOCUMENTS_CORE_ALERT_TEXTS_H_

#include <string>
#include <vector>

#include "document_state.h"

namespace solibre::documents
{

/// A button of an alert: what it says and what it answers.
struct ButtonSpec {
	std::string text;
	Button button = Button::kOk;
};

/// An alert's words: the title of its window, its message and its buttons in
/// order, the last the default.
struct AlertText {
	std::string title;
	std::string message;
	std::vector<ButtonSpec> buttons;
};

/// The alert of `kind` for the file `name`, a display name, titled `title`.
/// `error` is the system's number where the alert says it. For `kUnreadable`,
/// `unreadable` is the kind's reason, a clause such as `it isn't UTF-8 text`.
[[nodiscard]] AlertText AlertTextOf(AlertKind kind, const std::string &title,
				    const std::string &name, int error,
				    const std::string &unreadable);

} // namespace solibre::documents

#endif // SOLIBRE_DOCUMENTS_CORE_ALERT_TEXTS_H_
