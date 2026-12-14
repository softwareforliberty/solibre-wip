#include "alert_window.h"

#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/button.h>
#include <solibre/toolkit/column.h>
#include <solibre/toolkit/label.h>
#include <solibre/toolkit/row.h>
#include <solibre/toolkit/types.h>
#include <solibre/toolkit/window.h>

#include "documents/core/alert_texts.h"
#include "documents/core/document_state.h"
#include "ignore.h"
#include "window_parts.h"

// The sizes and names are the spec's Alerts, in logical units.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace solibre::documents
{

namespace
{

constexpr toolkit::Size kWindowSize{ 420, 160 };
constexpr std::uint32_t kReturn = 0xff0d;
constexpr std::uint32_t kKeypadEnter = 0xff8d;
constexpr std::uint32_t kEscape = 0xff1b;

// Adds the row of buttons, aligned to the end, to `column`, each telling
// `shared`'s owner what it answers.
template <typename Shared>
void AddButtons(toolkit::Column &column, const std::vector<ButtonSpec> &buttons,
		const std::shared_ptr<Shared> &shared)
{
	toolkit::Row *row = AddButtonRow(column);
	if (row == nullptr) {
		return;
	}
	for (const ButtonSpec &spec : buttons) {
		auto button = std::make_unique<toolkit::Button>(spec.text);
		button->OnClicked([shared, answer = spec.button] {
			if (shared->live && shared->handlers.on_pressed) {
				shared->handlers.on_pressed(answer);
			}
		});
		Ignore(row->Add(std::move(button)));
	}
}

// Has the window tell `shared`'s owner when it is closed, and when Return or
// Escape is pressed.
template <typename Shared>
void WatchWindow(toolkit::Window &window, const std::shared_ptr<Shared> &shared)
{
	window.OnClose([shared] {
		if (shared->live && shared->handlers.on_escaped) {
			shared->handlers.on_escaped();
		}
		// The owner closes the alert, if it is to close.
		return false;
	});
	window.OnKey([shared](const toolkit::Key &key) {
		if (!key.pressed || !shared->live) {
			return;
		}
		if ((key.keysym == kReturn || key.keysym == kKeypadEnter) &&
		    shared->handlers.on_pressed) {
			shared->handlers.on_pressed(shared->default_button);
		} else if (key.keysym == kEscape &&
			   shared->handlers.on_escaped) {
			shared->handlers.on_escaped();
		}
	});
}

// Adds the alert's text, which grows to fill what the buttons leave.
void AddMessage(toolkit::Column &column, const std::string &text)
{
	auto label = std::make_unique<toolkit::Label>(text);
	Ignore(label->SetFont("font.body"));
	Ignore(label->SetWrap(toolkit::Wrap::kWords));
	Ignore(label->SetGrow(1));
	Ignore(column.Add(std::move(label)));
}

} // namespace

AlertWindow::AlertWindow(toolkit::Application &application, Handlers handlers)
    : application_(&application), shared_(std::make_shared<Shared>())
{
	shared_->handlers = std::move(handlers);
}

// The toolkit owns the window and destroys it when the loop ends; its handlers
// reach only `shared_`, which this stops them using.
AlertWindow::~AlertWindow()
{
	shared_->live = false;
}

bool AlertWindow::Open(const AlertText &text)
{
	auto made = application_->CreateWindow(text.title, kWindowSize,
					       kWindowSize, false);
	if (!made) {
		return false;
	}
	window_ = &made->get();
	shared_->default_button = text.buttons.back().button;
	WatchWindow(*window_, shared_);
	toolkit::Column *column = SetCardContent(*window_);
	if (column == nullptr) {
		Close();
		return false;
	}
	AddMessage(*column, text.message);
	AddButtons(*column, text.buttons, shared_);
	return true;
}

void AlertWindow::Raise()
{
	if (window_ != nullptr) {
		Ignore(window_->Raise());
	}
}

void AlertWindow::Close()
{
	if (window_ == nullptr) {
		return;
	}
	window_->Close();
	window_ = nullptr;
	PostClosed(*application_, shared_);
}

} // namespace solibre::documents
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
