// Covers: text-editor R19, R20, R21, R22
//
// Text Editor's documents: what Start, Reopen and New open, what Open does
// with each result of reading a path (a window, a raise of the window that
// holds the same file, or an alert), a refused set closing its window, the
// focused window and the File menu's enabled items, and an alert's buttons.
#include "documents/core/document_state.h"

#include <cerrno>
#include <cstddef>
// jscpd:ignore-start (each test names the symbols it uses)
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "documents/core/document_ports.h"
#include "state_fixtures.h"

// The ids and numbers are the tests' own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace
{

using solibre::documents::AlertKind;
using solibre::documents::Button;
using solibre::documents::DialogId;
using solibre::documents::DocId;
using solibre::documents::DocumentState;
using solibre::documents::Effects;
using solibre::documents::FileId;
using solibre::documents::OpenResult;
using solibre::documents::Unreadable;
using solibre::testing::Expect;
// jscpd:ignore-end
using solibre::documents::Opened;
using solibre::documents::ReadFailure;

using solibre::documents::testing::ExpectKinds;
using solibre::documents::testing::Kind;
using solibre::documents::testing::OpenWith;

const std::string kNotes = "/users/user/notes.txt";
const std::string kOther = "/users/user/other.txt";

OpenResult Text(std::uint64_t inode)
{
	return Opened{ FileId{ 1, inode } };
}

OpenResult Failed(ReadFailure::Kind kind, int error = 0)
{
	return ReadFailure{ kind, error };
}

// Opens `path` as the text of the file with the inode, and gives the id of
// the document that opened.
DocId OpenedDoc(DocumentState &state, const std::string &path,
		std::uint64_t inode)
{
	const Effects shown = OpenWith(state, path, Text(inode));
	ExpectKinds(shown, { Kind::kShowDocument });
	Expect(shown.front().path == path);
	return shown.empty() ? 0 : shown.front().doc;
}

void TestStartedNotOpeningItOpensOneUntitledDocument()
{
	DocumentState state{ "Untitled.txt" };

	const Effects effects = state.Start(false);

	ExpectKinds(effects, { Kind::kShowDocument });
	Expect(state.Documents().size() == 1);
	Expect(effects.front().name == "Untitled");
	Expect(effects.front().path.empty());
	Expect(state.Documents().front().path.empty());
	Expect(state.Documents().front().untitled == 1);
	Expect(!state.Documents().front().edited);
}

void TestStartedOpeningItOpensNothingAndOnlyTheOpenedWindows()
{
	DocumentState state{ "Untitled.txt" };

	Expect(state.Start(true).empty());
	Expect(state.Documents().empty());
	Expect(!state.FocusedDocument());

	const DocId opened = OpenedDoc(state, kNotes, 10);
	Expect(state.Documents().size() == 1);
	Expect(state.Find(opened) != nullptr);
}

void TestReopenAndNewOpenUntitledDocumentsNumberedFromTheLowestFree()
{
	DocumentState state{ "Untitled.txt" };
	Expect(state.Start(false).size() == 1);

	const Effects reopened = state.Reopen();
	const Effects made = state.New();

	ExpectKinds(reopened, { Kind::kShowDocument });
	ExpectKinds(made, { Kind::kShowDocument });
	Expect(reopened.front().name == "Untitled 2");
	Expect(made.front().name == "Untitled 3");
	Expect(state.Documents().size() == 3);
}

void TestAnUntitledNumberIsOnlyOfOpenUntitledWindows()
{
	DocumentState state{ "Untitled.txt" };
	Expect(state.Start(true).empty());
	const DocId first = state.New().front().doc;
	const DocId second = state.New().front().doc;
	Expect(state.Title(first) == "Untitled");
	Expect(state.Title(second) == "Untitled 2");

	const Effects refused = state.Refused(first);
	const Effects again = state.New();

	Expect(!refused.empty());
	Expect(again.front().name == "Untitled");
	Expect(state.Title(again.front().doc) == "Untitled");
	Expect(state.Title(second) == "Untitled 2");
}

void TestADocumentOpenedFromAFileIsTitledByItsDisplayName()
{
	DocumentState state{ "Untitled.txt" };
	Expect(state.Start(true).empty());

	const Effects shown =
		OpenWith(state, "/users/user/bad-\xFF.txt", Text(5));

	Expect(shown.size() == 1);
	Expect(shown.front().name == "bad-\xEF\xBF\xBD.txt");
	Expect(state.Title(shown.front().doc) == "bad-\xEF\xBF\xBD.txt");
	const solibre::documents::Document *document =
		state.Find(shown.front().doc);
	Expect(document != nullptr &&
	       document->path == "/users/user/bad-\xFF.txt");
	Expect(document != nullptr &&
	       document->file == std::optional(FileId{ 1, 5 }));
}

void TestAnOpenIsReadFirstAndOpensNothingUntilItsResult()
{
	DocumentState state{ "Untitled.txt" };
	Expect(state.Start(true).empty());

	const Effects effects = DocumentState::Open(kNotes);

	ExpectKinds(effects, { Kind::kRead });
	Expect(effects.front().path == kNotes);
	Expect(state.Documents().empty());
}

void TestAPathAWindowAlreadyHoldsIsRaisedNotOpenedAgain()
{
	DocumentState state{ "Untitled.txt" };
	Expect(state.Start(true).empty());
	const DocId first = OpenedDoc(state, kNotes, 10);
	const DocId second = OpenedDoc(state, kOther, 11);

	// The same file by another path: the same device and inode.
	const Effects raised = OpenWith(state, "/links/notes", Text(10));

	ExpectKinds(raised, { Kind::kRaiseDocument });
	Expect(raised.front().doc == first);
	Expect(state.Documents().size() == 2);
	Expect(state.Find(second) != nullptr);
}

void TestAFileOnAnotherDeviceIsAnotherDocument()
{
	DocumentState state{ "Untitled.txt" };
	Expect(state.Start(true).empty());
	Expect(OpenedDoc(state, kNotes, 10) != 0);
	const Effects shown =
		OpenWith(state, kOther, Opened{ FileId{ 2, 10 } });

	ExpectKinds(shown, { Kind::kShowDocument });
	Expect(state.Documents().size() == 2);
}

void TestEachFailureOfAnOpenShowsItsOwnAlert()
{
	struct Case {
		OpenResult result;
		AlertKind alert;
		int error;
	};
	const std::vector<Case> cases = {
		{ Failed(ReadFailure::Kind::kNotAFile), AlertKind::kNotAFile,
		  0 },
		{ Failed(ReadFailure::Kind::kNoMemory), AlertKind::kNoMemory,
		  0 },
		{ Unreadable{ 1 }, AlertKind::kUnreadable, 1 },
		{ Failed(ReadFailure::Kind::kError, EACCES),
		  AlertKind::kOpenFailed, EACCES }
	};
	for (const Case &each : cases) {
		DocumentState state{ "Untitled.txt" };
		Expect(state.Start(true).empty());
		const Effects effects = OpenWith(state, kNotes, each.result);

		ExpectKinds(effects, { Kind::kShowAlert });
		Expect(effects.front().alert == each.alert);
		Expect(effects.front().error == each.error);
		Expect(effects.front().name == "notes.txt");
		Expect(state.Documents().empty());
		Expect(state.Alerts() ==
		       std::vector<solibre::documents::DialogId>{
			       effects.front().dialog });
	}
}

void TestTheAlertNamesTheFileAsFilesShowsIt()
{
	DocumentState state{ "Untitled.txt" };
	Expect(state.Start(true).empty());
	const Effects effects = OpenWith(state, "/a/\xFF", Unreadable{ 1 });

	Expect(effects.front().name == "\xEF\xBF\xBD");
}

void TestFailedOpensShowAlertsOfTheirOwnAtOnce()
{
	DocumentState state{ "Untitled.txt" };
	Expect(state.Start(true).empty());
	const Effects first = OpenWith(state, kNotes, Unreadable{ 1 });
	const Effects second = OpenWith(state, kOther, Unreadable{ 1 });

	Expect(first.front().dialog != second.front().dialog);
	Expect(state.Alerts().size() == 2);
}

void TestAnAlertsOkAndEscapeCloseIt()
{
	DocumentState state{ "Untitled.txt" };
	Expect(state.Start(true).empty());
	const auto shown =
		OpenWith(state, kNotes, Unreadable{ 1 }).front().dialog;
	const auto other =
		OpenWith(state, kOther, Unreadable{ 1 }).front().dialog;

	const Effects ok = state.Pressed(shown, Button::kOk);
	const Effects escaped = state.Escaped(other);

	ExpectKinds(ok, { Kind::kCloseDialog });
	Expect(ok.front().dialog == shown);
	ExpectKinds(escaped, { Kind::kCloseDialog });
	Expect(escaped.front().dialog == other);
	Expect(state.Alerts().empty());
}

void TestAnAlertThatIsNotShownIsIgnored()
{
	DocumentState state{ "Untitled.txt" };
	Expect(state.Start(true).empty());

	Expect(state.Pressed(99, Button::kOk).empty());
	Expect(state.Escaped(99).empty());
}

void TestARefusedSetClosesItsWindowAndShowsNoMemory()
{
	DocumentState state{ "Untitled.txt" };
	Expect(state.Start(true).empty());
	const DocId doc = OpenedDoc(state, kNotes, 10);

	const Effects effects = state.Refused(doc);

	ExpectKinds(effects, { Kind::kCloseDocument, Kind::kShowAlert });
	Expect(effects.front().doc == doc);
	Expect(effects.back().alert == AlertKind::kNoMemory);
	Expect(effects.back().name == "notes.txt");
	Expect(state.Find(doc) == nullptr);
	Expect(state.Documents().empty());
}

void TestANoticeShowsAnAlertAndKeepsEveryDocument()
{
	DocumentState state{ "Untitled.txt" };
	Expect(state.Start(true).empty());
	const DocId doc = OpenedDoc(state, kNotes, 10);

	const Effects effects = state.Notice("Words.");

	ExpectKinds(effects, { Kind::kShowAlert });
	Expect(effects.front().alert == AlertKind::kNotice);
	Expect(effects.front().name == "Words.");
	Expect(state.Find(doc) != nullptr);
}

void TestARefusedSetOfAnUnknownDocumentDoesNothing()
{
	DocumentState state{ "Untitled.txt" };
	Expect(state.Start(true).empty());

	Expect(state.Refused(42).empty());
}

void TestRefusedTheSameFileCanBeOpenedAgain()
{
	DocumentState state{ "Untitled.txt" };
	Expect(state.Start(true).empty());
	const DocId doc = OpenedDoc(state, kNotes, 10);
	Expect(!state.Refused(doc).empty());

	const Effects again = OpenWith(state, kNotes, Text(10));

	ExpectKinds(again, { Kind::kShowDocument });
}

void TestTheMenuActsOnTheWindowThatLastHadTheFocus()
{
	DocumentState state{ "Untitled.txt" };
	Expect(state.Start(true).empty());
	Expect(!state.Menu().close);

	const DocId first = OpenedDoc(state, kNotes, 10);
	const DocId second = OpenedDoc(state, kOther, 11);
	Expect(state.Menu().close);
	Expect(state.FocusedDocument() == std::optional(second));

	state.Focused(first);
	Expect(state.FocusedDocument() == std::optional(first));
	state.Focused(second);
	Expect(state.FocusedDocument() == std::optional(second));
}

void TestAFocusedWindowThatIsNotOpenIsIgnored()
{
	DocumentState state{ "Untitled.txt" };
	Expect(state.Start(true).empty());
	const DocId doc = OpenedDoc(state, kNotes, 10);

	state.Focused(77);

	Expect(state.FocusedDocument() == std::optional(doc));
}

void TestTheFocusFallsBackToTheWindowBeforeWhenOneCloses()
{
	DocumentState state{ "Untitled.txt" };
	Expect(state.Start(true).empty());
	const DocId first = OpenedDoc(state, kNotes, 10);
	const DocId second = OpenedDoc(state, kOther, 11);
	state.Focused(first);
	Expect(!state.Refused(first).empty());

	Expect(state.FocusedDocument() == std::optional(second));
	Expect(!state.Refused(second).empty());

	Expect(!state.FocusedDocument());
	Expect(!state.Menu().close);
}

void TestEachDocumentHasItsOwnIdThatIsNeverGivenAgain()
{
	DocumentState state{ "Untitled.txt" };
	Expect(state.Start(true).empty());
	const DocId first = OpenedDoc(state, kNotes, 10);
	Expect(!state.Refused(first).empty());

	const DocId second = OpenedDoc(state, kNotes, 10);

	Expect(first != second);
}

void TestEachNewDocumentAndDialogGetsTheNextId()
{
	DocumentState state{ "Untitled.txt" };
	Expect(state.Start(true).empty());
	const DocId first = OpenedDoc(state, kNotes, 10);
	const DocId second = OpenedDoc(state, kOther, 11);
	const DocId third = state.New().front().doc;
	Expect(second == first + 1);
	Expect(third == second + 1);
	const Effects one =
		state.ReadDone("/a", Failed(ReadFailure::Kind::kNotAFile));
	const Effects two =
		state.ReadDone("/b", Failed(ReadFailure::Kind::kNotAFile));
	Expect(two.front().dialog == one.front().dialog + 1);
}

void TestEditedActsOnlyOnTheDocumentItNamesAndOnlyOnAChange()
{
	DocumentState state{ "Untitled.txt" };
	Expect(state.Start(true).empty());
	const DocId first = OpenedDoc(state, kNotes, 10);
	const DocId second = OpenedDoc(state, kOther, 11);

	Expect(state.Edited(99, true).empty());
	Expect(state.Edited(second, false).empty());
	ExpectKinds(state.Edited(second, true), { Kind::kRetitle });
	Expect(state.Edited(second, true).empty());
	Expect(state.Find(second)->edited);
	Expect(!state.Find(first)->edited);
}

void TestADialogBelongsToItsDocumentAndTheOpenWindowToNone()
{
	DocumentState state{ "Untitled.txt" };
	Expect(state.Start(true).empty());
	const DocId first = OpenedDoc(state, kNotes, 10);
	const DocId second = OpenedDoc(state, kOther, 11);

	const DialogId save = state.SaveAs(second).front().dialog;
	Expect(state.DialogOf(first) == std::nullopt);
	Expect(state.DialogOf(second) == std::optional(save));
	Expect(state.OpenDialog() == std::nullopt);

	const DialogId open = state.OpenWindow().front().dialog;
	Expect(state.OpenDialog() == std::optional(open));
	Expect(state.DialogOf(0) == std::nullopt);
	Expect(state.DialogOf(second) == std::optional(save));
}

void TestARefusedSetForgetsOnlyItsOwnPendingWrite()
{
	DocumentState state{ "Untitled.txt" };
	Expect(state.Start(true).empty());
	const DocId first = OpenedDoc(state, kNotes, 10);
	const DocId second = OpenedDoc(state, kOther, 11);
	Expect(!state.Edited(second, true).empty());
	ExpectKinds(state.Save(first), { Kind::kWrite });
	ExpectKinds(state.Save(second), { Kind::kWrite });
	Expect(!state.Refused(first).empty());

	ExpectKinds(state.Written(second, FileId{ 1, 11 }), { Kind::kRetitle });
	Expect(state.Written(first, FileId{ 1, 10 }).empty());
}

} // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main()
{
	TestStartedNotOpeningItOpensOneUntitledDocument();
	TestStartedOpeningItOpensNothingAndOnlyTheOpenedWindows();
	TestReopenAndNewOpenUntitledDocumentsNumberedFromTheLowestFree();
	TestAnUntitledNumberIsOnlyOfOpenUntitledWindows();
	TestADocumentOpenedFromAFileIsTitledByItsDisplayName();
	TestAnOpenIsReadFirstAndOpensNothingUntilItsResult();
	TestAPathAWindowAlreadyHoldsIsRaisedNotOpenedAgain();
	TestAFileOnAnotherDeviceIsAnotherDocument();
	TestEachFailureOfAnOpenShowsItsOwnAlert();
	TestTheAlertNamesTheFileAsFilesShowsIt();
	TestFailedOpensShowAlertsOfTheirOwnAtOnce();
	TestAnAlertsOkAndEscapeCloseIt();
	TestAnAlertThatIsNotShownIsIgnored();
	TestARefusedSetClosesItsWindowAndShowsNoMemory();
	TestANoticeShowsAnAlertAndKeepsEveryDocument();
	TestARefusedSetOfAnUnknownDocumentDoesNothing();
	TestRefusedTheSameFileCanBeOpenedAgain();
	TestTheMenuActsOnTheWindowThatLastHadTheFocus();
	TestAFocusedWindowThatIsNotOpenIsIgnored();
	TestTheFocusFallsBackToTheWindowBeforeWhenOneCloses();
	TestEachDocumentHasItsOwnIdThatIsNeverGivenAgain();
	TestEachNewDocumentAndDialogGetsTheNextId();
	TestEditedActsOnlyOnTheDocumentItNamesAndOnlyOnAChange();
	TestADialogBelongsToItsDocumentAndTheOpenWindowToNone();
	TestARefusedSetForgetsOnlyItsOwnPendingWrite();
	return check_status();
}
