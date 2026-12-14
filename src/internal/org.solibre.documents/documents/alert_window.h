// One alert window (text-editor R27, Alerts): a short text and the buttons
// that answer it, the last the default.
#ifndef SOLIBRE_DOCUMENTS_ALERT_WINDOW_H_
#define SOLIBRE_DOCUMENTS_ALERT_WINDOW_H_

#include <functional>
#include <memory>
#include <string>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/window.h>

#include "documents/core/alert_texts.h"
#include "documents/core/document_state.h"

namespace solibre::documents
{

class AlertWindow {
    public:
	/// What an alert tells its owner. Each runs on the thread of the event loop,
	/// and none after the owner has destroyed the alert.
	struct Handlers {
		/// A button was pressed, or Enter pressed the default button.
		std::function<void(Button)> on_pressed;
		/// Escape, the close button or Super+W: the alert stays until the owner
		/// closes it.
		std::function<void()> on_escaped;
		/// In the turn after `Close`, when the owner may destroy the alert.
		std::function<void()> on_closed;
	};

	/// An alert of `application`, which is connected. It outlives the alert.
	AlertWindow(toolkit::Application &application, Handlers handlers);
	AlertWindow(const AlertWindow &) = delete;
	AlertWindow &operator=(const AlertWindow &) = delete;
	AlertWindow(AlertWindow &&) = delete;
	AlertWindow &operator=(AlertWindow &&) = delete;
	/// Stops the handlers the toolkit keeps from running. The window, if open,
	/// is the toolkit's, and goes when the loop ends.
	~AlertWindow();

	/// Makes the window `text` describes: its title, its message and its
	/// buttons, the last the default. False when the display refuses the window.
	[[nodiscard]] bool Open(const AlertText &text);
	/// Raises the window and gives it the focus.
	void Raise();
	/// Closes the window at the end of the turn, and tells `on_closed` after.
	void Close();

    private:
	// What the handlers the toolkit keeps reach: it outlives the alert, which
	// may be destroyed before the toolkit has closed its window.
	// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
	struct Shared {
		Handlers handlers;
		// The button Enter presses, and the buttons in order.
		Button default_button = Button::kOk;
		bool live = true;
	};
	// NOLINTEND(misc-non-private-member-variables-in-classes)

	toolkit::Application *application_;
	std::shared_ptr<Shared> shared_;
	toolkit::Window *window_ = nullptr;
};

} // namespace solibre::documents

#endif // SOLIBRE_DOCUMENTS_ALERT_WINDOW_H_
