// Covers: text-editor R24, R25, R26, spreadsheet R52
//
// Saving and opening through windows: Save writes the document's file or acts
// as Save As; Save As and Open… show one window each, a second request
// raising it; the Save window's Save writes a new file or, after Replace,
// replaces one, Replace's Cancel showing the Save window again; a failed write
// shows Save failed; the document's file and title follow a save.
#include "core/document_state.h"

// jscpd:ignore-start (each test names the symbols it uses)
#include <cerrno>
#include <cstdint>
#include <expected>
#include <optional>
#include <string>
#include <vector>

#include <solibre/app-framework/document_files.h>
#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../support/state_fixtures.h"

// The ids and numbers are the tests' own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::appframework::FileId;
using solibre::appframework::Refusal;
using solibre::appframework::detail::AlertButton;
using solibre::appframework::detail::AlertKind;
using solibre::appframework::detail::DialogId;
using solibre::appframework::detail::DocId;
using solibre::appframework::detail::DocumentState;
using solibre::appframework::detail::Effect;
using solibre::appframework::detail::Effects;
using solibre::testing::Expect;

using solibre::appframework::detail::testing::ExpectKinds;
using solibre::appframework::detail::testing::Kind;
using solibre::appframework::detail::testing::OpenFile;
using solibre::appframework::detail::testing::Through;
// jscpd:ignore-end

const std::string kNotes = "/users/user/notes.txt";
const std::string kFolder = "/users/user/documents";

// A state with one document opened from `path` (inode 10), and its id.
DocId OpenedFile(DocumentState &state, const std::string &path) {
  return OpenFile(state, path, 10);
}

// A state with one untitled document, and its id.
DocId Untitled(DocumentState &state) {
  const Effects shown = state.Start(false);
  Expect(shown.size() == 1);
  return shown.empty() ? 0 : shown.front().doc;
}

void TestSaveWritesTheFileOfADocumentThatHasOne() {
  DocumentState state;
  const DocId doc = OpenedFile(state, kNotes);

  const Effects effects = Through(state, state.Save(doc));

  ExpectKinds(effects, {Kind::kWrite});
  Expect(effects.front().doc == doc);
  Expect(effects.front().path == kNotes);
  Expect(effects.front().replace);
}

void TestAWriteThatEndsClearsEditedAndKeepsTheFile() {
  DocumentState state;
  const DocId doc = OpenedFile(state, kNotes);
  ExpectKinds(state.Edited(doc, true), {Kind::kRetitle});
  Expect(state.Title(doc).ends_with("Edited"));
  ExpectKinds(Through(state, state.Save(doc)), {Kind::kWrite});

  const Effects effects = state.Written(doc, FileId{1, 10});

  ExpectKinds(effects, {Kind::kRetitle});
  Expect(effects.front().name == "notes.txt");
  Expect(!state.Find(doc)->edited);
  Expect(state.Find(doc)->path == kNotes);
  Expect(state.Find(doc)->file == std::optional(FileId{1, 10}));
}

void TestEditedRetitlesOnlyWhenItChanges() {
  DocumentState state;
  const DocId doc = OpenedFile(state, kNotes);

  Expect(state.Edited(doc, false).empty());
  const Effects edited = state.Edited(doc, true);
  ExpectKinds(edited, {Kind::kRetitle});
  Expect(edited.front().name == "notes.txt \xE2\x80\x94 Edited");
  Expect(state.Edited(doc, true).empty());
  ExpectKinds(state.Edited(doc, false), {Kind::kRetitle});
  Expect(state.Edited(99, true).empty());
}

// Covers: adoption R11
void TestTheSaveWindowSuggestsUntitledWhenNoNameIsSet() {
  DocumentState state;
  const DocId doc = Untitled(state);

  Expect(Through(state, state.Save(doc)).front().name == "Untitled");
}

void TestSaveOnAnUntitledDocumentActsAsSaveAs() {
  DocumentState state("Untitled.txt");
  const DocId doc = Untitled(state);

  const Effects effects = Through(state, state.Save(doc));

  ExpectKinds(effects, {Kind::kShowSave});
  Expect(effects.front().doc == doc);
  Expect(effects.front().name == "Untitled.txt");
  Expect(effects.front().path.empty());
  Expect(effects.front().folder.empty());
}

void TestSaveAsShowsTheSaveWindowWithTheFilesName() {
  DocumentState state;
  const DocId doc = OpenedFile(state, kNotes);

  const Effects effects = Through(state, state.SaveAs(doc));

  ExpectKinds(effects, {Kind::kShowSave});
  Expect(effects.front().name == "notes.txt");
  Expect(effects.front().path == kNotes);
  Expect(state.DialogOf(doc) == std::optional(effects.front().dialog));
}

void TestSaveAsOfABadNameStartsWithUntitledTxt() {
  DocumentState state("Untitled.txt");
  const DocId doc = OpenFile(state, "/a/bad-\xFF", 3);

  Expect(Through(state, state.SaveAs(doc)).front().name == "Untitled.txt");
}

void TestASecondRequestWhileTheSaveWindowIsShownRaisesIt() {
  DocumentState state;
  const DocId doc = OpenedFile(state, kNotes);
  const DialogId dialog = Through(state, state.SaveAs(doc)).front().dialog;

  const Effects again = Through(state, state.SaveAs(doc));
  const Effects save = Through(state, state.Save(doc));

  ExpectKinds(again, {Kind::kRaiseDialog});
  Expect(again.front().dialog == dialog);
  ExpectKinds(save, {Kind::kRaiseDialog});
  Expect(save.front().dialog == dialog);
}

void TestEachDocumentHasASaveWindowOfItsOwn() {
  DocumentState state;
  const DocId first = OpenedFile(state, kNotes);
  const DocId second = OpenFile(state, "/users/user/b.txt", 11);

  const Effects one = Through(state, state.SaveAs(first));
  const Effects two = Through(state, state.SaveAs(second));

  ExpectKinds(two, {Kind::kShowSave});
  Expect(one.front().dialog != two.front().dialog);
}

void TestTheSaveWindowsSaveWritesANewFileInTheChosenFolder() {
  DocumentState state;
  const DocId doc = Untitled(state);
  const DialogId dialog = Through(state, state.SaveAs(doc)).front().dialog;

  const Effects effects = state.SaveChosen(dialog, kFolder, "draft.txt", false);

  ExpectKinds(effects, {Kind::kCloseDialog, Kind::kWrite});
  Expect(effects.front().dialog == dialog);
  Expect(effects.back().doc == doc);
  Expect(effects.back().path == kFolder + "/draft.txt");
  Expect(!effects.back().replace);
  Expect(!state.DialogOf(doc));
}

void TestAFolderWithATrailingSlashIsJoinedOnce() {
  DocumentState state;
  const DocId doc = Untitled(state);
  const DialogId dialog = Through(state, state.SaveAs(doc)).front().dialog;

  const Effects effects = state.SaveChosen(dialog, "/", "a.txt", false);

  Expect(effects.back().path == "/a.txt");
}

void TestTheFileAndTitleFollowASaveAs() {
  DocumentState state;
  const DocId doc = Untitled(state);
  Expect(state.Title(doc) == "Untitled");
  const DialogId dialog = Through(state, state.SaveAs(doc)).front().dialog;
  Expect(state.SaveChosen(dialog, kFolder, "draft.txt", false).size() == 2);
  Expect(!state.Edited(doc, true).empty());

  const Effects effects = state.Written(doc, FileId{1, 55});

  ExpectKinds(effects, {Kind::kRetitle, Kind::kWatch, Kind::kRecentAdd});
  Expect(effects.front().name == "draft.txt");
  Expect(state.Find(doc)->path == kFolder + "/draft.txt");
  Expect(state.Find(doc)->file == std::optional(FileId{1, 55}));
  Expect(!state.Find(doc)->edited);
}

// Covers: spreadsheet R32
void TestAnAppsOptionsNameTheSaveWindowsFieldAndTheExtensionItGains() {
  DocumentState state("Untitled.csv", ".csv");
  const DocId doc = Untitled(state);

  const Effects effects = Through(state, state.SaveAs(doc));

  ExpectKinds(effects, {Kind::kShowSave});
  Expect(effects.front().name == "Untitled.csv");
  Expect(state.SavedName("budget") == "budget.csv");
  Expect(state.SavedName("budget.txt") == "budget.txt");
  Expect(state.SavedName(".hidden") == ".hidden");
  Expect(state.SavedName("").empty());
}

void TestAnAppWithNoExtensionLeavesASavedNameAlone() {
  const DocumentState state;
  Expect(state.SavedName("budget") == "budget");
}

void TestANewFileFreesItsUntitledNumber() {
  DocumentState state;
  const DocId first = Untitled(state);
  const DocId second = state.New().front().doc;
  Expect(state.Title(second) == "Untitled 2");
  const DialogId dialog = Through(state, state.SaveAs(first)).front().dialog;
  Expect(state.SaveChosen(dialog, kFolder, "a.txt", false).size() == 2);
  Expect(state.Written(first, FileId{1, 5}).size() == 3);

  const Effects again = state.New();

  Expect(again.front().name == "Untitled");
}

void TestATakenNameShowsReplaceAndItsReplaceWrites() {
  DocumentState state;
  const DocId doc = Untitled(state);
  const DialogId window = Through(state, state.SaveAs(doc)).front().dialog;

  const Effects taken = state.SaveChosen(window, kFolder, "draft.txt", true);

  ExpectKinds(taken, {Kind::kCloseDialog, Kind::kShowAlert});
  const Effect &alert = taken.back();
  Expect(alert.alert == AlertKind::kReplace);
  Expect(alert.name == "draft.txt");
  Expect(state.DialogOf(doc) == std::optional(alert.dialog));

  const Effects replaced = state.Pressed(alert.dialog, AlertButton::kReplace);

  ExpectKinds(replaced, {Kind::kCloseDialog, Kind::kWrite});
  Expect(replaced.back().path == kFolder + "/draft.txt");
  Expect(replaced.back().replace);
  Expect(!state.DialogOf(doc));
}

void TestReplacesCancelShowsTheSaveWindowAgainAsItWas() {
  DocumentState state;
  const DocId doc = OpenedFile(state, kNotes);
  const DialogId window = Through(state, state.SaveAs(doc)).front().dialog;
  const Effects taken = state.SaveChosen(window, kFolder, "typed.txt", true);

  const Effects cancelled =
      state.Pressed(taken.back().dialog, AlertButton::kCancel);

  ExpectKinds(cancelled, {Kind::kCloseDialog, Kind::kShowSave});
  Expect(cancelled.back().doc == doc);
  Expect(cancelled.back().folder == kFolder);
  Expect(cancelled.back().name == "typed.txt");
  Expect(state.DialogOf(doc) == std::optional(cancelled.back().dialog));
}

void TestEscapeOnReplaceIsItsCancel() {
  DocumentState state;
  const DocId doc = Untitled(state);
  const DialogId window = Through(state, state.SaveAs(doc)).front().dialog;
  const Effects taken = state.SaveChosen(window, kFolder, "a.txt", true);

  const Effects escaped = state.Escaped(taken.back().dialog);

  ExpectKinds(escaped, {Kind::kCloseDialog, Kind::kShowSave});
  Expect(escaped.back().name == "a.txt");
}

void TestEscapeOnTheSaveWindowClosesItAndWritesNothing() {
  DocumentState state;
  const DocId doc = Untitled(state);
  const DialogId window = Through(state, state.SaveAs(doc)).front().dialog;

  const Effects escaped = state.Escaped(window);

  ExpectKinds(escaped, {Kind::kCloseDialog});
  Expect(!state.DialogOf(doc));
  ExpectKinds(Through(state, state.SaveAs(doc)), {Kind::kShowSave});
}

void TestAFailedWriteShowsSaveFailedAndTheDocumentStaysEdited() {
  DocumentState state;
  const DocId doc = OpenedFile(state, kNotes);
  Expect(!state.Edited(doc, true).empty());
  ExpectKinds(Through(state, state.Save(doc)), {Kind::kWrite});

  const Effects effects = state.Written(doc, std::unexpected(ENOSPC));

  ExpectKinds(effects, {Kind::kShowAlert});
  Expect(effects.front().alert == AlertKind::kSaveFailed);
  Expect(effects.front().name == "notes.txt");
  Expect(effects.front().error == ENOSPC);
  Expect(state.Find(doc)->edited);
  Expect(state.DialogOf(doc) == std::optional(effects.front().dialog));
}

void TestAFailedSaveAsLeavesTheDocumentAsItWasAndNamesTheNewFile() {
  DocumentState state;
  const DocId doc = Untitled(state);
  const DialogId window = Through(state, state.SaveAs(doc)).front().dialog;
  Expect(state.SaveChosen(window, kFolder, "draft.txt", false).size() == 2);

  const Effects effects = state.Written(doc, std::unexpected(EACCES));

  Expect(effects.front().name == "draft.txt");
  Expect(state.Find(doc)->path.empty());
  Expect(!state.Find(doc)->file);
  Expect(state.Title(doc) == "Untitled");
}

void TestSaveFailedsOkClosesItAndTheDocumentCanBeSavedAgain() {
  DocumentState state;
  const DocId doc = OpenedFile(state, kNotes);
  ExpectKinds(Through(state, state.Save(doc)), {Kind::kWrite});
  const DialogId alert =
      state.Written(doc, std::unexpected(EIO)).front().dialog;

  ExpectKinds(Through(state, state.Save(doc)), {Kind::kRaiseDialog});
  const Effects closed = state.Pressed(alert, AlertButton::kOk);

  ExpectKinds(closed, {Kind::kCloseDialog});
  Expect(!state.DialogOf(doc));
  ExpectKinds(Through(state, state.Save(doc)), {Kind::kWrite});
}

void TestAWriteOfADocumentThatIsNoLongerOpenIsIgnored() {
  DocumentState state;
  Expect(state.Written(99, FileId{1, 1}).empty());
  Expect(state.Written(99, std::unexpected(EIO)).empty());
}

void TestTheMenuSavesTheFocusedWindowAndIsDisabledWithNone() {
  DocumentState state;
  Expect(state.Start(true).empty());
  Expect(!state.Menu().save);
  Expect(!state.Menu().save_as);

  const DocId doc = OpenedFile(state, kNotes);

  Expect(state.Menu().save);
  Expect(state.Menu().save_as);
  Expect(state.Find(doc) != nullptr);
}

void TestOpenShowsTheOpenWindowBeginningAtTheFocusedDocumentsFile() {
  DocumentState state;
  Expect(state.Start(true).empty());

  const Effects none = state.OpenWindow();
  ExpectKinds(none, {Kind::kShowOpen});
  Expect(none.front().path.empty());
  Expect(state.Escaped(none.front().dialog).size() == 1);

  Expect(OpenedFile(state, kNotes) != 0);
  const Effects focused = state.OpenWindow();
  ExpectKinds(focused, {Kind::kShowOpen});
  Expect(focused.front().path == kNotes);
  Expect(state.OpenDialog() == std::optional(focused.front().dialog));
}

void TestASecondOpenRaisesTheOpenWindow() {
  DocumentState state;
  Expect(state.Start(true).empty());
  const DialogId window = state.OpenWindow().front().dialog;

  const Effects again = state.OpenWindow();

  ExpectKinds(again, {Kind::kRaiseDialog});
  Expect(again.front().dialog == window);
}

void TestTheOpenWindowsOpenClosesItThenReadsThePath() {
  DocumentState state;
  Expect(state.Start(true).empty());
  const DialogId window = state.OpenWindow().front().dialog;

  const Effects effects = state.OpenChosen(window, kNotes);

  ExpectKinds(effects, {Kind::kCloseDialog, Kind::kRead});
  Expect(effects.back().path == kNotes);
  Expect(!state.OpenDialog());
}

void TestAnOpenOfAFailedPathShowsItsAlertWithTheOpenWindowClosed() {
  DocumentState state;
  Expect(state.Start(true).empty());
  const DialogId window = state.OpenWindow().front().dialog;
  Expect(state.OpenChosen(window, kNotes).size() == 2);

  const Effects effects = state.ReadDone(kNotes, Refusal::kUnreadable);

  ExpectKinds(effects, {Kind::kShowAlert});
  Expect(!state.OpenDialog());
}

void TestEscapeOnTheOpenWindowClosesIt() {
  DocumentState state;
  Expect(state.Start(true).empty());
  const DialogId window = state.OpenWindow().front().dialog;

  const Effects escaped = state.Escaped(window);

  ExpectKinds(escaped, {Kind::kCloseDialog});
  Expect(!state.OpenDialog());
  ExpectKinds(state.OpenWindow(), {Kind::kShowOpen});
}

void TestAChoiceOfAWindowThatIsNotShownIsIgnored() {
  DocumentState state;
  Expect(state.Start(true).empty());

  Expect(state.OpenChosen(7, kNotes).empty());
  Expect(state.SaveChosen(7, kFolder, "a", false).empty());
}

// Opens `path` as the file with `inode`, and gives its id.
DocId OpenedAs(DocumentState &state, const std::string &path,
               std::uint64_t inode) {
  const Effects shown = state.ReadDone(path, FileId{1, inode});
  ExpectKinds(shown, {Kind::kShowDocument, Kind::kWatch, Kind::kRecentAdd});
  return shown.empty() ? 0 : shown.front().doc;
}

void TestEachDocumentsWriteIsItsOwn() {
  DocumentState state;
  const DocId first = OpenedAs(state, kNotes, 10);
  const DocId second = OpenedAs(state, "/users/user/other.txt", 11);
  Expect(!state.Edited(first, true).empty());
  Expect(!state.Edited(second, true).empty());
  ExpectKinds(Through(state, state.Save(first)), {Kind::kWrite});
  ExpectKinds(Through(state, state.Save(second)), {Kind::kWrite});
  // A second Save of the first replaces its pending write, and keeps the
  // second's.
  ExpectKinds(Through(state, state.Save(first)), {Kind::kWrite});

  ExpectKinds(state.Written(second, FileId{1, 11}), {Kind::kRetitle});
  Expect(state.Find(second)->path == "/users/user/other.txt");
  ExpectKinds(state.Written(first, FileId{1, 10}), {Kind::kRetitle});
  Expect(state.Find(first)->path == kNotes);
  Expect(state.Written(first, FileId{1, 10}).empty());
}

void TestDialogsAreGivenConsecutiveIds() {
  DocumentState state;
  const DocId first = OpenedAs(state, kNotes, 10);
  const DocId second = OpenedAs(state, "/users/user/other.txt", 11);
  const DialogId one = Through(state, state.SaveAs(first)).front().dialog;
  const DialogId two = Through(state, state.SaveAs(second)).front().dialog;
  const DialogId three = state.OpenWindow().front().dialog;
  Expect(two == one + 1);
  Expect(three == two + 1);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestSaveWritesTheFileOfADocumentThatHasOne();
  TestAWriteThatEndsClearsEditedAndKeepsTheFile();
  TestEditedRetitlesOnlyWhenItChanges();
  TestTheSaveWindowSuggestsUntitledWhenNoNameIsSet();
  TestSaveOnAnUntitledDocumentActsAsSaveAs();
  TestSaveAsShowsTheSaveWindowWithTheFilesName();
  TestSaveAsOfABadNameStartsWithUntitledTxt();
  TestASecondRequestWhileTheSaveWindowIsShownRaisesIt();
  TestEachDocumentHasASaveWindowOfItsOwn();
  TestTheSaveWindowsSaveWritesANewFileInTheChosenFolder();
  TestAFolderWithATrailingSlashIsJoinedOnce();
  TestTheFileAndTitleFollowASaveAs();
  TestAnAppsOptionsNameTheSaveWindowsFieldAndTheExtensionItGains();
  TestAnAppWithNoExtensionLeavesASavedNameAlone();
  TestANewFileFreesItsUntitledNumber();
  TestATakenNameShowsReplaceAndItsReplaceWrites();
  TestReplacesCancelShowsTheSaveWindowAgainAsItWas();
  TestEscapeOnReplaceIsItsCancel();
  TestEscapeOnTheSaveWindowClosesItAndWritesNothing();
  TestAFailedWriteShowsSaveFailedAndTheDocumentStaysEdited();
  TestAFailedSaveAsLeavesTheDocumentAsItWasAndNamesTheNewFile();
  TestSaveFailedsOkClosesItAndTheDocumentCanBeSavedAgain();
  TestAWriteOfADocumentThatIsNoLongerOpenIsIgnored();
  TestTheMenuSavesTheFocusedWindowAndIsDisabledWithNone();
  TestOpenShowsTheOpenWindowBeginningAtTheFocusedDocumentsFile();
  TestASecondOpenRaisesTheOpenWindow();
  TestTheOpenWindowsOpenClosesItThenReadsThePath();
  TestAnOpenOfAFailedPathShowsItsAlertWithTheOpenWindowClosed();
  TestEscapeOnTheOpenWindowClosesIt();
  TestAChoiceOfAWindowThatIsNotShownIsIgnored();
  TestEachDocumentsWriteIsItsOwn();
  TestDialogsAreGivenConsecutiveIds();
  return check_status();
}
