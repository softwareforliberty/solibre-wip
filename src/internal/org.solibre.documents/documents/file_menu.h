// The File menu (text-editor R21, File menu): its items and
// shortcuts, and which of them act on a document window.
#ifndef SOLIBRE_DOCUMENTS_FILE_MENU_H_
#define SOLIBRE_DOCUMENTS_FILE_MENU_H_

#include <functional>
#include <utility>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/menu.h>

#include "documents/core/document_state.h"

namespace solibre::documents
{

class FileMenu {
    public:
	/// What picking each item does.
	struct Handlers {
		std::function<void()> on_new;
		std::function<void()> on_open;
		std::function<void()> on_close_window;
		std::function<void()> on_save;
		std::function<void()> on_save_as;
	};

	/// A menu of `application`, which is connected, and which outlives it.
	FileMenu(toolkit::Application &application, Handlers handlers)
	    : application_(&application), handlers_(std::move(handlers))
	{
	}

	/// Makes the `File` menu, its Close Window, Save and Save As… disabled;
	/// false when the toolkit refuses it.
	[[nodiscard]] bool Build();
	/// Enables the items that act on a document window as `state` says.
	void Update(const MenuState &state);

    private:
	toolkit::Application *application_;
	Handlers handlers_;
	toolkit::MenuItem *close_ = nullptr;
	toolkit::MenuItem *save_ = nullptr;
	toolkit::MenuItem *save_as_ = nullptr;
};

} // namespace solibre::documents

#endif // SOLIBRE_DOCUMENTS_FILE_MENU_H_
