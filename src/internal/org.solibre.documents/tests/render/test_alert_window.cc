// Covers: text-editor R27, Alerts, Reference cases
//
// An alert window over the whole worker: its size, each alert's text and
// buttons, a click on each button, Enter on the default, Escape, the close
// button and Super+W as Escape, no handler after the owner has destroyed it,
// and the Save changes and Not text alerts matching their reference.
#include "documents/alert_window.h"

// jscpd:ignore-start (each test names the symbols it uses)
#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../libraries/org.solibre.toolkit/tests/loopback_platform.h"
#include "../../../../services/org.solibre.display/tests/render/reference.h"
#include "documents/core/document_state.h"
#include "core/layout.h"
#include "protocol/app.h"
#include "window_rig.h"

// The numbers are ids, sizes and keysyms.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace
{

namespace app = solibre::display::protocol::app;
using solibre::display::SizeD;
using solibre::display::testing::Image;
using solibre::display::testing::MatchesReference;
using solibre::documents::AlertKind;
using solibre::documents::AlertTextOf;
using solibre::documents::AlertWindow;
using solibre::documents::Button;
using solibre::documents::testing::ExpectCloseTellsTheOwnerOnceAfterward;
using solibre::documents::testing::FillTheDisplayWithWindows;
using solibre::documents::testing::kEscape;
using solibre::documents::testing::kReturn;
using solibre::documents::testing::kWindow;
using solibre::documents::testing::PressCloseButton;
using solibre::documents::testing::PressKey;
using solibre::documents::testing::SettleAndKeepFrames;
using solibre::documents::testing::TextEditorStage;
using solibre::documents::testing::TheCreatedWindow;
using solibre::testing::Expect;
using solibre::toolkit::testing::BoxOf;
using solibre::toolkit::testing::ButtonWith;
using solibre::toolkit::testing::FocusAndClick;
using solibre::toolkit::testing::JoinedRig;
using solibre::toolkit::testing::Sent;
using solibre::toolkit::testing::TextNode;
// jscpd:ignore-end

const std::string kOpenQuote = "\xE2\x80\x9C";
const std::string kCloseQuote = "\xE2\x80\x9D";

// What an alert tells the tests: the buttons pressed, and the escapes and
// closes.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)
struct Rig : JoinedRig {
	Rig() : JoinedRig(TextEditorStage())
	{
		AlertWindow::Handlers handlers;
		handlers.on_pressed = [this](Button button) {
			pressed.push_back(button);
		};
		handlers.on_escaped = [this] { ++escaped; };
		handlers.on_closed = [this] { ++closed; };
		alert = std::make_unique<AlertWindow>(joined.application,
						      std::move(handlers));
		SettleAndKeepFrames(*this);
	}

	std::unique_ptr<AlertWindow> alert;
	std::vector<Button> pressed;
	int escaped = 0;
	int closed = 0;
};
// NOLINTEND(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)

std::string Quoted(const std::string &name)
{
	return kOpenQuote + name + kCloseQuote;
}

// The alert of `kind` for notes.txt, as Text Editor words it.
solibre::documents::AlertText TextOf(AlertKind kind, int error)
{
	return AlertTextOf(kind, "Text Editor", "notes.txt", error,
			   "it isn't UTF-8 text");
}

// Clicks the button holding `text`.
void ClickButton(Rig &rig, const std::string &text)
{
	const auto &tree = rig.Loop().Mirror().Committed(kWindow)->tree;
	const auto layout = rig.Worker().Laid(tree, SizeD{ 420, 160 });
	const std::uint32_t button = ButtonWith(rig.Loop(), text);
	Expect(button != 0);
	FocusAndClick(rig.Worker(), BoxOf(layout, button), kWindow);
}

// An alert case: what it is for, the text it says and the buttons.
struct Case {
	AlertKind kind;
	int error;
	std::string text;
	std::vector<std::string> buttons;
	std::vector<Button> answers;
};

std::vector<Case> Cases()
{
	const std::string name = Quoted("notes.txt");
	return {
		{ AlertKind::kNotAFile,
		  0,
		  name + " can't be opened because it isn't a file.",
		  { "OK" },
		  { Button::kOk } },
		{ AlertKind::kNoMemory,
		  0,
		  name + " can't be opened because there isn't enough memory.",
		  { "OK" },
		  { Button::kOk } },
		{ AlertKind::kUnreadable,
		  0,
		  name + " can't be opened because it isn't UTF-8 text.",
		  { "OK" },
		  { Button::kOk } },
		{ AlertKind::kOpenFailed,
		  EACCES,
		  name + " can't be opened: Permission denied",
		  { "OK" },
		  { Button::kOk } },
		{ AlertKind::kSaveFailed,
		  ENOSPC,
		  name + " couldn't be saved: No space left on device",
		  { "OK" },
		  { Button::kOk } },
		{ AlertKind::kReplace,
		  0,
		  name + " already exists. Replace it?",
		  { "Cancel", "Replace" },
		  { Button::kCancel, Button::kReplace } },
		{ AlertKind::kSaveChanges,
		  0,
		  "Save changes to " + name + "?",
		  { "Don't Save", "Cancel", "Save" },
		  { Button::kDontSave, Button::kCancel, Button::kSave } },
	};
}

// Covers: text-editor R27, Alerts: 420 by 160, not resizable, titled Text
// Editor.
void TestTheWindowIsAsTheSpecSays()
{
	Rig rig;
	Expect(rig.alert->Open(TextOf(AlertKind::kUnreadable, 0)));

	rig.RunWithNothingRejected();

	const auto created = TheCreatedWindow(rig);
	Expect(created.title == "Text Editor");
	Expect(created.width == 420 && created.height == 160);
	Expect(!created.resizable);
}

// Covers: text-editor R27, Alerts: each alert says its text and has its
// buttons in order.
void TestEachAlertSaysItsTextWithItsButtons()
{
	for (const Case &each : Cases()) {
		Rig rig;
		Expect(rig.alert->Open(TextOf(each.kind, each.error)));

		rig.RunWithNothingRejected();

		Expect(TextNode(rig.Loop(), each.text) != 0);
		std::uint32_t before = 0;
		for (const std::string &button : each.buttons) {
			const std::uint32_t node =
				ButtonWith(rig.Loop(), button);
			Expect(node > before);
			before = node;
		}
	}
}

// Covers: text-editor R27: a click on each button tells the owner that button.
void TestAClickOnAButtonTellsTheOwnerWhichButton()
{
	for (const Case &each : Cases()) {
		for (std::size_t at = 0; at < each.buttons.size(); ++at) {
			Rig rig;
			Expect(rig.alert->Open(TextOf(each.kind, each.error)));
			rig.Loop().Then([&rig, text = each.buttons[at]] {
				ClickButton(rig, text);
			});

			rig.RunWithNothingRejected();

			Expect(rig.pressed ==
			       std::vector<Button>{ each.answers[at] });
			Expect(rig.escaped == 0);
		}
	}
}

// Covers: text-editor R27: Enter presses the last button, the default.
void TestEnterPressesTheLastButton()
{
	for (const Case &each : Cases()) {
		Rig rig;
		Expect(rig.alert->Open(TextOf(each.kind, each.error)));
		rig.Loop().Then([&rig] { PressKey(rig, kReturn); });

		rig.RunWithNothingRejected();

		Expect(rig.pressed ==
		       std::vector<Button>{ each.answers.back() });
	}
}

// Covers: text-editor R27: Escape tells the owner, and the alert stays until
// the owner closes it.
void TestEscapeTellsTheOwnerAndLeavesTheAlert()
{
	Rig rig;
	Expect(rig.alert->Open(TextOf(AlertKind::kSaveChanges, 0)));
	rig.Loop().Then([&rig] { PressKey(rig, kEscape); });
	rig.Loop().Then([&rig] {
		Expect(rig.escaped == 1);
		Expect(rig.pressed.empty());
		Expect(Sent<app::DestroyWindow>(rig).empty());
	});

	rig.RunWithNothingRejected();
}

// Covers: text-editor R27: the close button, which Super+W is too, is Escape.
void TestTheCloseButtonIsEscape()
{
	Rig rig;
	Expect(rig.alert->Open(TextOf(AlertKind::kReplace, 0)));
	rig.Loop().Then([&rig] { PressCloseButton(rig); });
	rig.Loop().Then([&rig] {
		Expect(rig.escaped == 1);
		Expect(Sent<app::DestroyWindow>(rig).empty());
	});

	rig.RunWithNothingRejected();
}

// Covers: text-editor R27: closing destroys the window and tells the owner
// once, in the turn after.
void TestClosingTheAlertTellsTheOwnerOnce()
{
	Rig rig;
	Expect(rig.alert->Open(TextOf(AlertKind::kUnreadable, 0)));
	ExpectCloseTellsTheOwnerOnceAfterward(rig,
					      [&rig] { rig.alert->Close(); });
}

// Covers: text-editor R27: an alert its owner has destroyed runs no handler,
// whatever keys and clicks reach the window in the turn.
void TestADestroyedAlertRunsNoHandler()
{
	Rig rig;
	Expect(rig.alert->Open(TextOf(AlertKind::kReplace, 0)));
	rig.Loop().Then([&rig] {
		rig.alert.reset();
		PressKey(rig, kReturn);
		PressKey(rig, kEscape);
	});

	rig.RunWithNothingRejected();

	Expect(rig.pressed.empty());
	Expect(rig.escaped == 0);
	Expect(rig.closed == 0);
}

// Covers: text-editor R27: a display that refuses the window leaves none.
void TestADisplayThatRefusesTheWindowLeavesNone()
{
	Rig rig;
	FillTheDisplayWithWindows(rig);

	Expect(!rig.alert->Open(TextOf(AlertKind::kUnreadable, 0)));
}

// The frame of an alert, shown.
Image ShownAlert(AlertKind kind)
{
	Rig rig;
	Expect(rig.alert->Open(TextOf(kind, 0)));
	rig.RunWithNothingRejected();
	return rig.Worker().Frame(kWindow);
}

// The two images of one height, `left` then `right`, as one.
Image SideBySide(const Image &left, const Image &right)
{
	Image both(left.width + right.width, left.height, 0);
	const auto at = [&both](int x, int y) {
		return (static_cast<std::size_t>(y) *
			static_cast<std::size_t>(both.width)) +
		       static_cast<std::size_t>(x);
	};
	for (int y = 0; y < left.height; ++y) {
		for (int x = 0; x < left.width; ++x) {
			both.pixels.at(at(x, y)) = left.At(x, y);
		}
		for (int x = 0; x < right.width; ++x) {
			both.pixels.at(at(left.width + x, y)) = right.At(x, y);
		}
	}
	return both;
}

// Covers: text-editor R30, Reference cases (`alerts`): Save changes and Not
// text, side by side.
void TestTheAlertsMatchTheirReference()
{
	const Image first = ShownAlert(AlertKind::kSaveChanges);
	const Image second = ShownAlert(AlertKind::kUnreadable);
	Expect(first.width == 420 && second.width == 420);
	const Image both = SideBySide(first, second);

	Expect(MatchesReference("alerts", both));
}

} // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main()
{
	TestTheWindowIsAsTheSpecSays();
	TestEachAlertSaysItsTextWithItsButtons();
	TestAClickOnAButtonTellsTheOwnerWhichButton();
	TestEnterPressesTheLastButton();
	TestEscapeTellsTheOwnerAndLeavesTheAlert();
	TestTheCloseButtonIsEscape();
	TestClosingTheAlertTellsTheOwnerOnce();
	TestADestroyedAlertRunsNoHandler();
	TestADisplayThatRefusesTheWindowLeavesNone();
	TestTheAlertsMatchTheirReference();
	return check_status();
}
