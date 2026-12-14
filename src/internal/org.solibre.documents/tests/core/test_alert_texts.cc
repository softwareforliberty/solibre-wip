// Covers: text-editor R27, Alerts
//
// What each alert says and which buttons answer it, titled with the app's own
// title, and the kind's own reason for an unreadable file.
#include "documents/core/alert_texts.h"

#include <cerrno>
#include <cstring>
#include <string>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "documents/core/document_state.h"

namespace
{

using solibre::documents::AlertKind;
using solibre::documents::AlertText;
using solibre::documents::AlertTextOf;
using solibre::documents::Button;
using solibre::testing::Expect;

const std::string kOpen = "\xE2\x80\x9C";
const std::string kClose = "\xE2\x80\x9D";
const std::string kNotes = kOpen + "notes.txt" + kClose;

const std::vector<AlertKind> kAllKinds = {
	AlertKind::kNotAFile,	AlertKind::kNoMemory,	AlertKind::kUnreadable,
	AlertKind::kOpenFailed, AlertKind::kSaveFailed, AlertKind::kReplace,
	AlertKind::kSaveChanges,	AlertKind::kNotice
};

AlertText Of(AlertKind kind, const std::string &title, int error = 0)
{
	return AlertTextOf(kind, title, "notes.txt", error,
			   "it isn't a PNG image");
}

// Every alert carries the title of the app that shows it.
void TestEveryAlertCarriesTheAppsTitle()
{
	for (const AlertKind kind : kAllKinds) {
		Expect(Of(kind, "Text Editor").title == "Text Editor");
		Expect(Of(kind, "Image Editor").title == "Image Editor");
	}
}

void TestEachAlertSaysItsMessage()
{
	Expect(Of(AlertKind::kNotAFile, "A").message ==
	       kNotes + " can't be opened because it isn't a file.");
	Expect(Of(AlertKind::kNoMemory, "A").message ==
	       kNotes + " can't be opened because there isn't enough memory.");
	Expect(Of(AlertKind::kOpenFailed, "A", EACCES).message ==
	       kNotes + " can't be opened: " + std::strerror(EACCES));
	Expect(Of(AlertKind::kSaveFailed, "A", ENOSPC).message ==
	       kNotes + " couldn't be saved: " + std::strerror(ENOSPC));
	Expect(Of(AlertKind::kReplace, "A").message ==
	       kNotes + " already exists. Replace it?");
	Expect(Of(AlertKind::kNotice, "A").message == "notes.txt");
	Expect(Of(AlertKind::kSaveChanges, "A").message ==
	       "Save changes to " + kNotes + "?");
}

// What an unreadable file says comes from the kind that couldn't read it.
void TestAnUnreadableFileSaysTheKindsOwnReason()
{
	Expect(Of(AlertKind::kUnreadable, "A").message ==
	       kNotes + " can't be opened because it isn't a PNG image.");
}

void TestTheButtonsAnswerInOrderTheLastTheDefault()
{
	for (const AlertKind kind : kAllKinds) {
		const AlertText text = Of(kind, "A");
		Expect(!text.buttons.empty());
		if (kind == AlertKind::kReplace) {
			Expect(text.buttons.size() == 2);
			Expect(text.buttons.back().button == Button::kReplace);
		} else if (kind == AlertKind::kSaveChanges) {
			Expect(text.buttons.size() == 3);
			Expect(text.buttons.front().text == "Don't Save");
			Expect(text.buttons.back().button == Button::kSave);
		} else {
			Expect(text.buttons.size() == 1);
			Expect(text.buttons.front().text == "OK");
			Expect(text.buttons.front().button == Button::kOk);
		}
	}
}

} // namespace

int main()
{
	TestEveryAlertCarriesTheAppsTitle();
	TestEachAlertSaysItsMessage();
	TestAnUnreadableFileSaysTheKindsOwnReason();
	TestTheButtonsAnswerInOrderTheLastTheDefault();
	return check_status();
}
