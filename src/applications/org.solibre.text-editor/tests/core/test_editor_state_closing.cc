// Covers: text-editor R27, R28, R39
//
// Closing and quitting: closing an edited window shows Save changes, whose
// Save, Don't Save and Cancel act as R27 says; every way a Save doesn't finish
// ends the pending save and the quit; a quit closes the shown dialogs and
// alerts first, then walks the edited documents, and never leaves itself
// waiting.
#include "core/editor_state.h"

// jscpd:ignore-start (each test names the symbols it uses)
#include <cerrno>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "core/document_text.h"
#include "core/editor_ports.h"
#include "state_fixtures.h"

// The ids and numbers are the tests' own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::testing::Expect;
using solibre::texteditor::AlertKind;
using solibre::texteditor::Button;
using solibre::texteditor::DialogId;
using solibre::texteditor::DocId;
using solibre::texteditor::EditorState;
using solibre::texteditor::Effects;
using solibre::texteditor::FileId;
using solibre::texteditor::NotText;

using solibre::texteditor::testing::ExpectKinds;
using solibre::texteditor::testing::Kind;
using solibre::texteditor::testing::OpenFile;
// jscpd:ignore-end

const std::string kFolder = "/users/user/documents";

// Opens the file at `path` as inode `inode`, edited, and gives its id.
DocId EditedFile(EditorState &state, const std::string &path,
                 std::uint64_t inode) {
  const DocId doc = OpenFile(state, path, inode);
  Expect(!state.Edited(doc, true).empty());
  return doc;
}

// Two edited files, a.txt then b.txt, and the id of the first.
DocId FirstOfTwoEdited(EditorState &state) {
  const DocId first = EditedFile(state, "/users/user/a.txt", 10);
  Expect(EditedFile(state, "/users/user/b.txt", 11) != 0);
  return first;
}

// A new untitled document, edited, and its id.
DocId EditedUntitled(EditorState &state) {
  const DocId doc = state.New().front().doc;
  Expect(!state.Edited(doc, true).empty());
  return doc;
}

// The Save changes alert that closing the edited `doc` shows.
DialogId SaveChangesOf(EditorState &state, DocId doc) {
  const Effects effects = state.Close(doc);
  ExpectKinds(effects, {Kind::kShowAlert});
  Expect(effects.front().alert == AlertKind::kSaveChanges);
  return effects.front().dialog;
}

// The Save window that pressing Save on the Save changes alert of the
// untitled, edited `doc` shows.
DialogId SaveWindowOf(EditorState &state, DocId doc) {
  const DialogId alert = SaveChangesOf(state, doc);
  return state.Pressed(alert, Button::kSave).back().dialog;
}

// The Replace alert that choosing a.txt in the Save window `window` shows.
DialogId ReplaceOf(EditorState &state, DialogId window) {
  return state.SaveChosen(window, kFolder, "a.txt", true).back().dialog;
}

// The Save window that pressing Save on a quit's first alert shows.
DialogId QuitSaveWindow(EditorState &state) {
  const Effects quit = state.Quit();
  return state.Pressed(quit.front().dialog, Button::kSave).back().dialog;
}

// Checks that a Save As of `doc` made now, to a.txt, writes it and retitles it
// without closing it, as no save is pending.
void ExpectLaterSaveAsRetitles(EditorState &state, DocId doc) {
  const DialogId window = state.SaveAs(doc).front().dialog;
  Expect(state.SaveChosen(window, kFolder, "a.txt", false).size() == 2);
  ExpectKinds(state.Written(doc, FileId{1, 5}), {Kind::kRetitle});
  Expect(state.Find(doc) != nullptr);
}

void TestAnUneditedWindowClosesAtOnce() {
  EditorState state;
  const DocId doc = state.New().front().doc;

  const Effects effects = state.Close(doc);

  ExpectKinds(effects, {Kind::kCloseDocument});
  Expect(effects.front().doc == doc);
  Expect(state.Find(doc) == nullptr);
  Expect(!state.Menu().close);
}

void TestClosingAnUnknownWindowDoesNothing() {
  EditorState state;

  Expect(state.Close(9).empty());
  Expect(state.Gone(9).empty());
}

void TestAnEditedWindowShowsSaveChangesAndKeepsItsWindow() {
  EditorState state;
  const DocId doc = EditedFile(state, "/users/user/notes.txt", 10);

  const Effects effects = state.Close(doc);

  ExpectKinds(effects, {Kind::kShowAlert});
  Expect(effects.front().alert == AlertKind::kSaveChanges);
  Expect(effects.front().name == "notes.txt");
  Expect(state.Find(doc) != nullptr);
  Expect(state.DialogOf(doc) == std::optional(effects.front().dialog));
}

void TestWhileSaveChangesIsShownAnotherCloseRaisesIt() {
  EditorState state;
  const DocId doc = EditedFile(state, "/users/user/notes.txt", 10);
  const DialogId alert = SaveChangesOf(state, doc);

  const Effects again = state.Close(doc);

  ExpectKinds(again, {Kind::kRaiseDialog});
  Expect(again.front().dialog == alert);
}

void TestAWindowWithASaveWindowRaisesItInsteadOfClosing() {
  EditorState state;
  const DocId doc = EditedFile(state, "/users/user/notes.txt", 10);
  const DialogId window = state.SaveAs(doc).front().dialog;

  const Effects effects = state.Close(doc);

  ExpectKinds(effects, {Kind::kRaiseDialog});
  Expect(effects.front().dialog == window);
  Expect(state.Find(doc) != nullptr);
}

void TestDontSaveClosesTheAlertThenTheWindow() {
  EditorState state;
  const DocId doc = EditedFile(state, "/users/user/notes.txt", 10);
  const DialogId alert = SaveChangesOf(state, doc);

  const Effects effects = state.Pressed(alert, Button::kDontSave);

  ExpectKinds(effects, {Kind::kCloseDialog, Kind::kCloseDocument});
  Expect(effects.back().doc == doc);
  Expect(state.Find(doc) == nullptr);
  Expect(state.Alerts().empty());
}

void TestCancelAndEscapeKeepTheWindow() {
  EditorState state;
  const DocId doc = EditedFile(state, "/users/user/notes.txt", 10);
  const DialogId alert = SaveChangesOf(state, doc);

  ExpectKinds(state.Pressed(alert, Button::kCancel), {Kind::kCloseDialog});
  Expect(state.Find(doc) != nullptr);
  Expect(!state.DialogOf(doc));

  const DialogId again = SaveChangesOf(state, doc);
  ExpectKinds(state.Escaped(again), {Kind::kCloseDialog});
  Expect(state.Find(doc) != nullptr);
}

void TestSaveWritesTheFileThenClosesTheWindow() {
  EditorState state;
  const DocId doc = EditedFile(state, "/users/user/notes.txt", 10);
  const DialogId alert = SaveChangesOf(state, doc);

  const Effects pressed = state.Pressed(alert, Button::kSave);

  ExpectKinds(pressed, {Kind::kCloseDialog, Kind::kWrite});
  Expect(pressed.back().path == "/users/user/notes.txt");
  Expect(state.Find(doc) != nullptr);

  const Effects written = state.Written(doc, FileId{1, 10});

  ExpectKinds(written, {Kind::kCloseDocument});
  Expect(state.Find(doc) == nullptr);
}

void TestSaveOnAnUntitledDocumentShowsTheSaveWindowInItsPlace() {
  EditorState state;
  const DocId doc = EditedUntitled(state);
  const DialogId alert = SaveChangesOf(state, doc);

  const Effects pressed = state.Pressed(alert, Button::kSave);

  ExpectKinds(pressed, {Kind::kCloseDialog, Kind::kShowSave});
  const DialogId window = pressed.back().dialog;
  Expect(state.DialogOf(doc) == std::optional(window));

  ExpectKinds(state.SaveChosen(window, kFolder, "a.txt", false),
              {Kind::kCloseDialog, Kind::kWrite});
  ExpectKinds(state.Written(doc, FileId{1, 5}), {Kind::kCloseDocument});
  Expect(state.Find(doc) == nullptr);
}

void TestAFailedWriteKeepsTheWindowAndEndsThePendingSave() {
  EditorState state;
  const DocId doc = EditedFile(state, "/users/user/notes.txt", 10);
  const DialogId alert = SaveChangesOf(state, doc);
  Expect(state.Pressed(alert, Button::kSave).size() == 2);

  const Effects failed = state.Written(doc, std::unexpected(EIO));

  ExpectKinds(failed, {Kind::kShowAlert});
  Expect(failed.front().alert == AlertKind::kSaveFailed);
  Expect(state.Find(doc) != nullptr);
  Expect(state.Find(doc)->edited);
  ExpectKinds(state.Pressed(failed.front().dialog, Button::kOk),
              {Kind::kCloseDialog});

  // A save of its own, later, doesn't close the window.
  ExpectKinds(state.Save(doc), {Kind::kWrite});
  ExpectKinds(state.Written(doc, FileId{1, 10}), {Kind::kRetitle});
  Expect(state.Find(doc) != nullptr);
}

void TestEveryWayTheSaveWindowClosesEndsThePendingSave() {
  EditorState state;
  const DocId doc = EditedUntitled(state);
  const DialogId window = SaveWindowOf(state, doc);

  // Escape, Cancel, the close button and Super+W all reach the state as this.
  ExpectKinds(state.Escaped(window), {Kind::kCloseDialog});
  Expect(state.Find(doc) != nullptr);

  ExpectLaterSaveAsRetitles(state, doc);
}

void TestReplaceKeepsThePendingSaveAndItsCancelShowsTheWindowAgain() {
  EditorState state;
  const DocId doc = EditedUntitled(state);
  const DialogId window = SaveWindowOf(state, doc);
  const DialogId replace = ReplaceOf(state, window);

  const Effects cancelled = state.Pressed(replace, Button::kCancel);
  ExpectKinds(cancelled, {Kind::kCloseDialog, Kind::kShowSave});
  const DialogId again = cancelled.back().dialog;
  const DialogId replace_again =
      state.SaveChosen(again, kFolder, "a.txt", true).back().dialog;

  ExpectKinds(state.Pressed(replace_again, Button::kReplace),
              {Kind::kCloseDialog, Kind::kWrite});
  ExpectKinds(state.Written(doc, FileId{1, 5}), {Kind::kCloseDocument});
}

void TestReplacesCancelThenTheSaveWindowsEscapeEndsThePendingSave() {
  EditorState state;
  const DocId doc = EditedUntitled(state);
  const DialogId window = SaveWindowOf(state, doc);
  const DialogId replace = ReplaceOf(state, window);
  const DialogId again = state.Escaped(replace).back().dialog;

  ExpectKinds(state.Escaped(again), {Kind::kCloseDialog});

  ExpectLaterSaveAsRetitles(state, doc);
}

void TestQuitWithNothingToLoseQuitsAtOnce() {
  EditorState state;
  Expect(state.Start(true).empty());
  Expect(state.CanQuit());
  ExpectKinds(state.Quit(), {Kind::kQuit});

  const DocId doc = state.New().front().doc;
  Expect(state.CanQuit());
  ExpectKinds(state.Quit(), {Kind::kQuit});
  Expect(state.Find(doc) != nullptr);
}

void TestQuitWaitsForAnEditedDocumentOrAShownWindow() {
  EditorState state;
  const DocId doc = state.New().front().doc;
  Expect(state.CanQuit());

  Expect(!state.Edited(doc, true).empty());
  Expect(!state.CanQuit());
  Expect(!state.Edited(doc, false).empty());
  Expect(state.CanQuit());

  const DialogId open = state.OpenWindow().front().dialog;
  Expect(!state.CanQuit());
  Expect(state.Escaped(open).size() == 1);
  Expect(state.CanQuit());

  const DialogId save = state.SaveAs(doc).front().dialog;
  Expect(!state.CanQuit());
  Expect(state.Escaped(save).size() == 1);

  Expect(EditorState::Open("/a").size() == 1);
  const DialogId alert = state.ReadDone("/a", NotText{}).front().dialog;
  Expect(!state.CanQuit());
  Expect(state.Pressed(alert, Button::kOk).size() == 1);
  Expect(state.CanQuit());
}

void TestQuitClosesEveryShownDialogBeforeItWalksTheEditedDocuments() {
  EditorState state;
  const DocId edited = EditedFile(state, "/users/user/notes.txt", 10);
  const DocId other = state.New().front().doc;
  const DialogId open = state.OpenWindow().front().dialog;
  const DialogId save = state.SaveAs(other).front().dialog;
  Expect(EditorState::Open("/a").size() == 1);
  const DialogId alert = state.ReadDone("/a", NotText{}).front().dialog;

  const Effects effects = state.Quit();

  ExpectKinds(effects, {Kind::kCloseDialog, Kind::kCloseDialog,
                        Kind::kCloseDialog, Kind::kShowAlert});
  Expect(effects[0].dialog == open);
  Expect(effects[1].dialog == save);
  Expect(effects[2].dialog == alert);
  Expect(effects.back().alert == AlertKind::kSaveChanges);
  Expect(effects.back().name == "notes.txt");
  Expect(state.DialogOf(edited) == std::optional(effects.back().dialog));
  Expect(!state.DialogOf(other));
  Expect(!state.OpenDialog());
}

void TestQuitWalksTheEditedDocumentsAndQuitsAfterTheLast() {
  EditorState state;
  const DocId first = EditedFile(state, "/users/user/a.txt", 10);
  const DocId unedited = state.New().front().doc;
  const DocId second = EditedFile(state, "/users/user/b.txt", 11);

  const Effects quit = state.Quit();
  ExpectKinds(quit, {Kind::kShowAlert});
  Expect(quit.front().name == "a.txt");

  const Effects next = state.Pressed(quit.front().dialog, Button::kDontSave);
  ExpectKinds(next,
              {Kind::kCloseDialog, Kind::kCloseDocument, Kind::kShowAlert});
  Expect(next[1].doc == first);
  Expect(next.back().name == "b.txt");

  const Effects last = state.Pressed(next.back().dialog, Button::kDontSave);
  ExpectKinds(last, {Kind::kCloseDialog, Kind::kCloseDocument, Kind::kQuit});
  Expect(last[1].doc == second);
  Expect(state.Find(unedited) != nullptr);
}

void TestCancelEndsTheQuitAndNoLaterCloseQuits() {
  EditorState state;
  const DocId first = FirstOfTwoEdited(state);
  const Effects quit = state.Quit();

  ExpectKinds(state.Pressed(quit.front().dialog, Button::kCancel),
              {Kind::kCloseDialog});

  // The walk isn't waiting: a close of another window ends nothing.
  const DocId third = state.New().front().doc;
  ExpectKinds(state.Close(third), {Kind::kCloseDocument});
  const DialogId alert = SaveChangesOf(state, first);
  ExpectKinds(state.Pressed(alert, Button::kDontSave),
              {Kind::kCloseDialog, Kind::kCloseDocument});

  // A quit later walks again from the first edited document.
  const Effects again = state.Quit();
  ExpectKinds(again, {Kind::kShowAlert});
  Expect(again.front().name == "b.txt");
}

void TestEscapeOnSaveChangesDuringAQuitEndsIt() {
  EditorState state;
  Expect(FirstOfTwoEdited(state) != 0);
  const Effects quit = state.Quit();

  ExpectKinds(state.Escaped(quit.front().dialog), {Kind::kCloseDialog});
  Expect(state.Alerts().empty());
}

void TestASaveThatFinishesContinuesTheQuit() {
  EditorState state;
  const DocId first = FirstOfTwoEdited(state);
  const Effects quit = state.Quit();
  ExpectKinds(state.Pressed(quit.front().dialog, Button::kSave),
              {Kind::kCloseDialog, Kind::kWrite});

  const Effects written = state.Written(first, FileId{1, 10});

  ExpectKinds(written, {Kind::kCloseDocument, Kind::kShowAlert});
  Expect(written.back().name == "b.txt");
}

void TestASaveOfTheLastEditedDocumentThatFinishesQuits() {
  EditorState state;
  const DocId doc = EditedUntitled(state);
  const DialogId window = QuitSaveWindow(state);
  Expect(state.SaveChosen(window, kFolder, "a.txt", false).size() == 2);

  const Effects written = state.Written(doc, FileId{1, 5});

  ExpectKinds(written, {Kind::kCloseDocument, Kind::kQuit});
}

void TestAFailedWriteEndsTheQuit() {
  EditorState state;
  const DocId first = FirstOfTwoEdited(state);
  const Effects quit = state.Quit();
  Expect(state.Pressed(quit.front().dialog, Button::kSave).size() == 2);

  const Effects failed = state.Written(first, std::unexpected(ENOSPC));

  ExpectKinds(failed, {Kind::kShowAlert});
  Expect(failed.front().alert == AlertKind::kSaveFailed);
  ExpectKinds(state.Pressed(failed.front().dialog, Button::kOk),
              {Kind::kCloseDialog});
  Expect(state.Alerts().empty());
  // A save of its own, later, quits nothing.
  ExpectKinds(state.Save(first), {Kind::kWrite});
  ExpectKinds(state.Written(first, FileId{1, 10}), {Kind::kRetitle});
}

void TestTheSaveWindowClosingDuringAQuitEndsIt() {
  EditorState state;
  const DocId first = EditedUntitled(state);
  Expect(EditedFile(state, "/users/user/b.txt", 11) != 0);
  const DialogId window = QuitSaveWindow(state);

  ExpectKinds(state.Escaped(window), {Kind::kCloseDialog});

  Expect(state.Alerts().empty());
  Expect(state.Find(first) != nullptr);
}

void TestAnotherQuitDuringAQuitClosesItsDialogsAndWalksAgain() {
  EditorState state;
  const DocId doc = EditedUntitled(state);
  const DialogId window = QuitSaveWindow(state);

  const Effects again = state.Quit();

  ExpectKinds(again, {Kind::kCloseDialog, Kind::kShowAlert});
  Expect(again.front().dialog == window);
  Expect(again.back().alert == AlertKind::kSaveChanges);
  // The earlier pending save ended with its window: a write of its own, later,
  // doesn't close the document.
  Expect(state.Find(doc) != nullptr);
}

void TestQuitClosesAReplaceAlertWithoutShowingTheSaveWindowAgain() {
  EditorState state;
  const DocId doc = EditedUntitled(state);
  const DialogId window = state.SaveAs(doc).front().dialog;
  const DialogId replace = ReplaceOf(state, window);

  const Effects quit = state.Quit();

  ExpectKinds(quit, {Kind::kCloseDialog, Kind::kShowAlert});
  Expect(quit.front().dialog == replace);
  Expect(quit.back().alert == AlertKind::kSaveChanges);
}

void TestAGoneWindowTakesItsDialogsAndItsPendingWrite() {
  EditorState state;
  const DocId doc = EditedUntitled(state);
  const DialogId window = state.SaveAs(doc).front().dialog;

  const Effects effects = state.Gone(doc);

  ExpectKinds(effects, {Kind::kCloseDialog});
  Expect(effects.front().dialog == window);
  Expect(state.Find(doc) == nullptr);
  Expect(state.Written(doc, FileId{1, 1}).empty());
}

void TestAGoneWindowDuringAQuitContinuesTheWalk() {
  EditorState state;
  const DocId first = EditedFile(state, "/users/user/a.txt", 10);
  const DocId second = EditedFile(state, "/users/user/b.txt", 11);
  const Effects quit = state.Quit();

  const Effects gone = state.Gone(first);
  ExpectKinds(gone, {Kind::kCloseDialog, Kind::kShowAlert});
  Expect(gone.front().dialog == quit.front().dialog);
  Expect(gone.back().name == "b.txt");

  const Effects last = state.Gone(second);
  ExpectKinds(last, {Kind::kCloseDialog, Kind::kQuit});
}

void TestAQuitWaitingForSaveChangesShowsNoSecondOne() {
  EditorState state;
  const DocId edited = EditedFile(state, "/users/user/notes.txt", 10);
  const DocId other = state.New().front().doc;
  Expect(!state.Quit().empty());
  Expect(state.DialogOf(edited).has_value());

  // Another window goes while the alert waits: the quit goes on only when it
  // is answered.
  Expect(state.Gone(other).empty());
  Expect(state.Alerts().size() == 1);
}

void TestASaveWindowThatIsNotWaitedOnClosingKeepsTheQuitGoing() {
  EditorState state;
  const DocId first = EditedFile(state, "/users/user/a.txt", 10);
  const DocId second = EditedFile(state, "/users/user/b.txt", 11);
  const Effects quit = state.Quit();
  ExpectKinds(quit, {Kind::kShowAlert});
  const DialogId alert = quit.front().dialog;
  const DialogId window = state.SaveAs(second).front().dialog;

  ExpectKinds(state.Escaped(window), {Kind::kCloseDialog});
  const Effects next = state.Pressed(alert, Button::kDontSave);

  Expect(!next.empty() && next.back().kind == Kind::kShowAlert);
  Expect(!next.empty() && next.back().alert == AlertKind::kSaveChanges);
  Expect(state.Find(first) == nullptr);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestAnUneditedWindowClosesAtOnce();
  TestClosingAnUnknownWindowDoesNothing();
  TestAnEditedWindowShowsSaveChangesAndKeepsItsWindow();
  TestWhileSaveChangesIsShownAnotherCloseRaisesIt();
  TestAWindowWithASaveWindowRaisesItInsteadOfClosing();
  TestDontSaveClosesTheAlertThenTheWindow();
  TestCancelAndEscapeKeepTheWindow();
  TestSaveWritesTheFileThenClosesTheWindow();
  TestSaveOnAnUntitledDocumentShowsTheSaveWindowInItsPlace();
  TestAFailedWriteKeepsTheWindowAndEndsThePendingSave();
  TestEveryWayTheSaveWindowClosesEndsThePendingSave();
  TestReplaceKeepsThePendingSaveAndItsCancelShowsTheWindowAgain();
  TestReplacesCancelThenTheSaveWindowsEscapeEndsThePendingSave();
  TestQuitWithNothingToLoseQuitsAtOnce();
  TestQuitWaitsForAnEditedDocumentOrAShownWindow();
  TestQuitClosesEveryShownDialogBeforeItWalksTheEditedDocuments();
  TestQuitWalksTheEditedDocumentsAndQuitsAfterTheLast();
  TestCancelEndsTheQuitAndNoLaterCloseQuits();
  TestEscapeOnSaveChangesDuringAQuitEndsIt();
  TestASaveThatFinishesContinuesTheQuit();
  TestASaveOfTheLastEditedDocumentThatFinishesQuits();
  TestAFailedWriteEndsTheQuit();
  TestTheSaveWindowClosingDuringAQuitEndsIt();
  TestAnotherQuitDuringAQuitClosesItsDialogsAndWalksAgain();
  TestQuitClosesAReplaceAlertWithoutShowingTheSaveWindowAgain();
  TestAGoneWindowTakesItsDialogsAndItsPendingWrite();
  TestAGoneWindowDuringAQuitContinuesTheWalk();
  TestAQuitWaitingForSaveChangesShowsNoSecondOne();
  TestASaveWindowThatIsNotWaitedOnClosingKeepsTheQuitGoing();
  return check_status();
}
