// Covers: text-editor R27, R28, R39, spreadsheet R52
//
// Closing and quitting: closing an edited window shows Save changes, whose
// Save, Don't Save and Cancel act as R27 says; every way a Save doesn't finish
// ends the pending save and the quit; a quit closes the shown dialogs and
// alerts first, then walks the edited documents, and never leaves itself
// waiting.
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
using solibre::appframework::detail::Effects;
using solibre::testing::Expect;

using solibre::appframework::detail::testing::ExpectKinds;
using solibre::appframework::detail::testing::Kind;
using solibre::appframework::detail::testing::OpenFile;
using solibre::appframework::detail::testing::Through;
// jscpd:ignore-end

const std::string kFolder = "/users/user/documents";

// Opens the file at `path` as inode `inode`, edited, and gives its id.
DocId EditedFile(DocumentState &state, const std::string &path,
                 std::uint64_t inode) {
  const DocId doc = OpenFile(state, path, inode);
  Expect(!state.Edited(doc, true).empty());
  return doc;
}

// Two edited files, a.txt then b.txt, and the id of the first.
DocId FirstOfTwoEdited(DocumentState &state) {
  const DocId first = EditedFile(state, "/users/user/a.txt", 10);
  Expect(EditedFile(state, "/users/user/b.txt", 11) != 0);
  return first;
}

// A new untitled document, edited, and its id.
DocId EditedUntitled(DocumentState &state) {
  const DocId doc = state.New().front().doc;
  Expect(!state.Edited(doc, true).empty());
  return doc;
}

// The Save changes alert that closing the edited `doc` shows.
DialogId SaveChangesOf(DocumentState &state, DocId doc) {
  const Effects effects = Through(state, state.Close(doc));
  ExpectKinds(effects, {Kind::kShowAlert});
  Expect(effects.front().alert == AlertKind::kSaveChanges);
  return effects.front().dialog;
}

// The Save window that pressing Save on the Save changes alert of the
// untitled, edited `doc` shows.
DialogId SaveWindowOf(DocumentState &state, DocId doc) {
  const DialogId alert = SaveChangesOf(state, doc);
  return state.Pressed(alert, AlertButton::kSave).back().dialog;
}

// The Replace alert that choosing a.txt in the Save window `window` shows.
DialogId ReplaceOf(DocumentState &state, DialogId window) {
  return state.SaveChosen(window, kFolder, "a.txt", true).back().dialog;
}

// The Save window that pressing Save on a quit's first alert shows.
DialogId QuitSaveWindow(DocumentState &state) {
  const Effects quit = Through(state, state.Quit());
  return state.Pressed(quit.front().dialog, AlertButton::kSave).back().dialog;
}

// Checks that a Save As of `doc` made now, to a.txt, writes it and retitles it
// without closing it, as no save is pending.
void ExpectLaterSaveAsRetitles(DocumentState &state, DocId doc) {
  const DialogId window = Through(state, state.SaveAs(doc)).front().dialog;
  Expect(state.SaveChosen(window, kFolder, "a.txt", false).size() == 2);
  ExpectKinds(state.Written(doc, FileId{.device = 1, .inode = 5}),
              {Kind::kRetitle, Kind::kWatch, Kind::kRecentAdd});
  Expect(state.Find(doc) != nullptr);
}

void TestAnUneditedWindowClosesAtOnce() {
  DocumentState state;
  const DocId doc = state.New().front().doc;

  const Effects effects = Through(state, state.Close(doc));

  ExpectKinds(effects, {Kind::kCloseDocument});
  Expect(effects.front().doc == doc);
  Expect(state.Find(doc) == nullptr);
  Expect(!state.Menu().close);
}

void TestClosingAnUnknownWindowDoesNothing() {
  DocumentState state;

  Expect(Through(state, state.Close(9)).empty());
  Expect(state.Gone(9).empty());
}

void TestAnEditedWindowShowsSaveChangesAndKeepsItsWindow() {
  DocumentState state;
  const DocId doc = EditedFile(state, "/users/user/notes.txt", 10);

  const Effects effects = Through(state, state.Close(doc));

  ExpectKinds(effects, {Kind::kShowAlert});
  Expect(effects.front().alert == AlertKind::kSaveChanges);
  Expect(effects.front().name == "notes.txt");
  Expect(state.Find(doc) != nullptr);
  Expect(state.DialogOf(doc) == std::optional(effects.front().dialog));
}

void TestWhileSaveChangesIsShownAnotherCloseRaisesIt() {
  DocumentState state;
  const DocId doc = EditedFile(state, "/users/user/notes.txt", 10);
  const DialogId alert = SaveChangesOf(state, doc);

  const Effects again = Through(state, state.Close(doc));

  ExpectKinds(again, {Kind::kRaiseDialog});
  Expect(again.front().dialog == alert);
}

void TestAWindowWithASaveWindowRaisesItInsteadOfClosing() {
  DocumentState state;
  const DocId doc = EditedFile(state, "/users/user/notes.txt", 10);
  const DialogId window = Through(state, state.SaveAs(doc)).front().dialog;

  const Effects effects = Through(state, state.Close(doc));

  ExpectKinds(effects, {Kind::kRaiseDialog});
  Expect(effects.front().dialog == window);
  Expect(state.Find(doc) != nullptr);
}

void TestDontSaveClosesTheAlertThenTheWindow() {
  DocumentState state;
  const DocId doc = EditedFile(state, "/users/user/notes.txt", 10);
  const DialogId alert = SaveChangesOf(state, doc);

  const Effects effects = state.Pressed(alert, AlertButton::kDontSave);

  ExpectKinds(effects, {Kind::kCloseDialog, Kind::kCloseDocument});
  Expect(effects.back().doc == doc);
  Expect(state.Find(doc) == nullptr);
  Expect(state.Alerts().empty());
}

void TestCancelAndEscapeKeepTheWindow() {
  DocumentState state;
  const DocId doc = EditedFile(state, "/users/user/notes.txt", 10);
  const DialogId alert = SaveChangesOf(state, doc);

  ExpectKinds(state.Pressed(alert, AlertButton::kCancel), {Kind::kCloseDialog});
  Expect(state.Find(doc) != nullptr);
  Expect(!state.DialogOf(doc));

  const DialogId again = SaveChangesOf(state, doc);
  ExpectKinds(state.Escaped(again), {Kind::kCloseDialog});
  Expect(state.Find(doc) != nullptr);
}

void TestSaveWritesTheFileThenClosesTheWindow() {
  DocumentState state;
  const DocId doc = EditedFile(state, "/users/user/notes.txt", 10);
  const DialogId alert = SaveChangesOf(state, doc);

  const Effects pressed = state.Pressed(alert, AlertButton::kSave);

  ExpectKinds(pressed, {Kind::kCloseDialog, Kind::kWrite});
  Expect(pressed.back().path == "/users/user/notes.txt");
  Expect(state.Find(doc) != nullptr);

  const Effects written = state.Written(doc, FileId{.device = 1, .inode = 10});

  ExpectKinds(written, {Kind::kCloseDocument});
  Expect(state.Find(doc) == nullptr);
}

void TestSaveOnAnUntitledDocumentShowsTheSaveWindowInItsPlace() {
  DocumentState state;
  const DocId doc = EditedUntitled(state);
  const DialogId alert = SaveChangesOf(state, doc);

  const Effects pressed = state.Pressed(alert, AlertButton::kSave);

  ExpectKinds(pressed, {Kind::kCloseDialog, Kind::kShowSave});
  const DialogId window = pressed.back().dialog;
  Expect(state.DialogOf(doc) == std::optional(window));

  ExpectKinds(state.SaveChosen(window, kFolder, "a.txt", false),
              {Kind::kCloseDialog, Kind::kWrite});
  ExpectKinds(state.Written(doc, FileId{.device = 1, .inode = 5}),
              {Kind::kCloseDocument});
  Expect(state.Find(doc) == nullptr);
}

void TestAFailedWriteKeepsTheWindowAndEndsThePendingSave() {
  DocumentState state;
  const DocId doc = EditedFile(state, "/users/user/notes.txt", 10);
  const DialogId alert = SaveChangesOf(state, doc);
  Expect(state.Pressed(alert, AlertButton::kSave).size() == 2);

  const Effects failed = state.Written(doc, std::unexpected(EIO));

  ExpectKinds(failed, {Kind::kShowAlert});
  Expect(failed.front().alert == AlertKind::kSaveFailed);
  Expect(state.Find(doc) != nullptr);
  Expect(state.Find(doc)->edited);
  ExpectKinds(state.Pressed(failed.front().dialog, AlertButton::kOk),
              {Kind::kCloseDialog});

  // A save of its own, later, doesn't close the window.
  ExpectKinds(Through(state, state.Save(doc)), {Kind::kWrite});
  ExpectKinds(state.Written(doc, FileId{.device = 1, .inode = 10}),
              {Kind::kRetitle});
  Expect(state.Find(doc) != nullptr);
}

void TestEveryWayTheSaveWindowClosesEndsThePendingSave() {
  DocumentState state;
  const DocId doc = EditedUntitled(state);
  const DialogId window = SaveWindowOf(state, doc);

  // Escape, Cancel, the close button and Super+W all reach the state as this.
  ExpectKinds(state.Escaped(window), {Kind::kCloseDialog});
  Expect(state.Find(doc) != nullptr);

  ExpectLaterSaveAsRetitles(state, doc);
}

void TestReplaceKeepsThePendingSaveAndItsCancelShowsTheWindowAgain() {
  DocumentState state;
  const DocId doc = EditedUntitled(state);
  const DialogId window = SaveWindowOf(state, doc);
  const DialogId replace = ReplaceOf(state, window);

  const Effects cancelled = state.Pressed(replace, AlertButton::kCancel);
  ExpectKinds(cancelled, {Kind::kCloseDialog, Kind::kShowSave});
  const DialogId again = cancelled.back().dialog;
  const DialogId replace_again =
      state.SaveChosen(again, kFolder, "a.txt", true).back().dialog;

  ExpectKinds(state.Pressed(replace_again, AlertButton::kReplace),
              {Kind::kCloseDialog, Kind::kWrite});
  ExpectKinds(state.Written(doc, FileId{.device = 1, .inode = 5}),
              {Kind::kCloseDocument});
}

void TestReplacesCancelThenTheSaveWindowsEscapeEndsThePendingSave() {
  DocumentState state;
  const DocId doc = EditedUntitled(state);
  const DialogId window = SaveWindowOf(state, doc);
  const DialogId replace = ReplaceOf(state, window);
  const DialogId again = state.Escaped(replace).back().dialog;

  ExpectKinds(state.Escaped(again), {Kind::kCloseDialog});

  ExpectLaterSaveAsRetitles(state, doc);
}

void TestQuitWithNothingToLoseQuitsAtOnce() {
  DocumentState state;
  Expect(state.Start(true).empty());
  Expect(state.CanQuit());
  ExpectKinds(Through(state, state.Quit()), {Kind::kQuit});

  const DocId doc = state.New().front().doc;
  Expect(state.CanQuit());
  ExpectKinds(Through(state, state.Quit()), {Kind::kQuit});
  Expect(state.Find(doc) != nullptr);
}

void TestQuitWaitsForAnEditedDocumentOrAShownWindow() {
  DocumentState state;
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

  const DialogId save = Through(state, state.SaveAs(doc)).front().dialog;
  Expect(!state.CanQuit());
  Expect(state.Escaped(save).size() == 1);

  Expect(DocumentState::Open("/a").size() == 1);
  const DialogId alert =
      state.ReadDone("/a", Refusal::kUnreadable).front().dialog;
  Expect(!state.CanQuit());
  Expect(state.Pressed(alert, AlertButton::kOk).size() == 1);
  Expect(state.CanQuit());
}

void TestQuitClosesEveryShownDialogBeforeItWalksTheEditedDocuments() {
  DocumentState state;
  const DocId edited = EditedFile(state, "/users/user/notes.txt", 10);
  const DocId other = state.New().front().doc;
  const DialogId open = state.OpenWindow().front().dialog;
  const DialogId save = Through(state, state.SaveAs(other)).front().dialog;
  Expect(DocumentState::Open("/a").size() == 1);
  const DialogId alert =
      state.ReadDone("/a", Refusal::kUnreadable).front().dialog;

  const Effects effects = Through(state, state.Quit());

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
  DocumentState state;
  const DocId first = EditedFile(state, "/users/user/a.txt", 10);
  const DocId unedited = state.New().front().doc;
  const DocId second = EditedFile(state, "/users/user/b.txt", 11);

  const Effects quit = Through(state, state.Quit());
  ExpectKinds(quit, {Kind::kShowAlert});
  Expect(quit.front().name == "a.txt");

  const Effects next =
      state.Pressed(quit.front().dialog, AlertButton::kDontSave);
  ExpectKinds(next,
              {Kind::kCloseDialog, Kind::kCloseDocument, Kind::kShowAlert});
  Expect(next[1].doc == first);
  Expect(next.back().name == "b.txt");

  const Effects last =
      state.Pressed(next.back().dialog, AlertButton::kDontSave);
  ExpectKinds(last, {Kind::kCloseDialog, Kind::kCloseDocument, Kind::kQuit});
  Expect(last[1].doc == second);
  Expect(state.Find(unedited) != nullptr);
}

void TestCancelEndsTheQuitAndNoLaterCloseQuits() {
  DocumentState state;
  const DocId first = FirstOfTwoEdited(state);
  const Effects quit = Through(state, state.Quit());

  ExpectKinds(state.Pressed(quit.front().dialog, AlertButton::kCancel),
              {Kind::kCloseDialog});

  // The walk isn't waiting: a close of another window ends nothing.
  const DocId third = state.New().front().doc;
  ExpectKinds(Through(state, state.Close(third)), {Kind::kCloseDocument});
  const DialogId alert = SaveChangesOf(state, first);
  ExpectKinds(state.Pressed(alert, AlertButton::kDontSave),
              {Kind::kCloseDialog, Kind::kCloseDocument});

  // A quit later walks again from the first edited document.
  const Effects again = Through(state, state.Quit());
  ExpectKinds(again, {Kind::kShowAlert});
  Expect(again.front().name == "b.txt");
}

void TestEscapeOnSaveChangesDuringAQuitEndsIt() {
  DocumentState state;
  Expect(FirstOfTwoEdited(state) != 0);
  const Effects quit = Through(state, state.Quit());

  ExpectKinds(state.Escaped(quit.front().dialog), {Kind::kCloseDialog});
  Expect(state.Alerts().empty());
}

void TestASaveThatFinishesContinuesTheQuit() {
  DocumentState state;
  const DocId first = FirstOfTwoEdited(state);
  const Effects quit = Through(state, state.Quit());
  ExpectKinds(state.Pressed(quit.front().dialog, AlertButton::kSave),
              {Kind::kCloseDialog, Kind::kWrite});

  const Effects written =
      state.Written(first, FileId{.device = 1, .inode = 10});

  ExpectKinds(written, {Kind::kCloseDocument, Kind::kShowAlert});
  Expect(written.back().name == "b.txt");
}

void TestASaveOfTheLastEditedDocumentThatFinishesQuits() {
  DocumentState state;
  const DocId doc = EditedUntitled(state);
  const DialogId window = QuitSaveWindow(state);
  Expect(state.SaveChosen(window, kFolder, "a.txt", false).size() == 2);

  const Effects written = state.Written(doc, FileId{.device = 1, .inode = 5});

  ExpectKinds(written, {Kind::kCloseDocument, Kind::kQuit});
}

void TestAFailedWriteEndsTheQuit() {
  DocumentState state;
  const DocId first = FirstOfTwoEdited(state);
  const Effects quit = Through(state, state.Quit());
  Expect(state.Pressed(quit.front().dialog, AlertButton::kSave).size() == 2);

  const Effects failed = state.Written(first, std::unexpected(ENOSPC));

  ExpectKinds(failed, {Kind::kShowAlert});
  Expect(failed.front().alert == AlertKind::kSaveFailed);
  ExpectKinds(state.Pressed(failed.front().dialog, AlertButton::kOk),
              {Kind::kCloseDialog});
  Expect(state.Alerts().empty());
  // A save of its own, later, quits nothing.
  ExpectKinds(Through(state, state.Save(first)), {Kind::kWrite});
  ExpectKinds(state.Written(first, FileId{.device = 1, .inode = 10}),
              {Kind::kRetitle});
}

void TestTheSaveWindowClosingDuringAQuitEndsIt() {
  DocumentState state;
  const DocId first = EditedUntitled(state);
  Expect(EditedFile(state, "/users/user/b.txt", 11) != 0);
  const DialogId window = QuitSaveWindow(state);

  ExpectKinds(state.Escaped(window), {Kind::kCloseDialog});

  Expect(state.Alerts().empty());
  Expect(state.Find(first) != nullptr);
}

void TestAnotherQuitDuringAQuitClosesItsDialogsAndWalksAgain() {
  DocumentState state;
  const DocId doc = EditedUntitled(state);
  const DialogId window = QuitSaveWindow(state);

  const Effects again = Through(state, state.Quit());

  ExpectKinds(again, {Kind::kCloseDialog, Kind::kShowAlert});
  Expect(again.front().dialog == window);
  Expect(again.back().alert == AlertKind::kSaveChanges);
  // The earlier pending save ended with its window: a write of its own, later,
  // doesn't close the document.
  Expect(state.Find(doc) != nullptr);
}

void TestQuitClosesAReplaceAlertWithoutShowingTheSaveWindowAgain() {
  DocumentState state;
  const DocId doc = EditedUntitled(state);
  const DialogId window = Through(state, state.SaveAs(doc)).front().dialog;
  const DialogId replace = ReplaceOf(state, window);

  const Effects quit = Through(state, state.Quit());

  ExpectKinds(quit, {Kind::kCloseDialog, Kind::kShowAlert});
  Expect(quit.front().dialog == replace);
  Expect(quit.back().alert == AlertKind::kSaveChanges);
}

void TestAGoneWindowTakesItsDialogsAndItsPendingWrite() {
  DocumentState state;
  const DocId doc = EditedUntitled(state);
  const DialogId window = Through(state, state.SaveAs(doc)).front().dialog;

  const Effects effects = state.Gone(doc);

  ExpectKinds(effects, {Kind::kCloseDialog});
  Expect(effects.front().dialog == window);
  Expect(state.Find(doc) == nullptr);
  Expect(state.Written(doc, FileId{.device = 1, .inode = 1}).empty());
}

void TestAGoneWindowDuringAQuitContinuesTheWalk() {
  DocumentState state;
  const DocId first = EditedFile(state, "/users/user/a.txt", 10);
  const DocId second = EditedFile(state, "/users/user/b.txt", 11);
  const Effects quit = Through(state, state.Quit());

  const Effects gone = state.Gone(first);
  ExpectKinds(gone, {Kind::kCloseDialog, Kind::kShowAlert});
  Expect(gone.front().dialog == quit.front().dialog);
  Expect(gone.back().name == "b.txt");

  const Effects last = state.Gone(second);
  ExpectKinds(last, {Kind::kCloseDialog, Kind::kQuit});
}

void TestAQuitWaitingForSaveChangesShowsNoSecondOne() {
  DocumentState state;
  const DocId edited = EditedFile(state, "/users/user/notes.txt", 10);
  const DocId other = state.New().front().doc;
  Expect(!Through(state, state.Quit()).empty());
  Expect(state.DialogOf(edited).has_value());

  // Another window goes while the alert waits: the quit goes on only when it
  // is answered.
  Expect(state.Gone(other).empty());
  Expect(state.Alerts().size() == 1);
}

void TestASaveWindowThatIsNotWaitedOnClosingKeepsTheQuitGoing() {
  DocumentState state;
  const DocId first = EditedFile(state, "/users/user/a.txt", 10);
  const DocId second = EditedFile(state, "/users/user/b.txt", 11);
  const Effects quit = Through(state, state.Quit());
  ExpectKinds(quit, {Kind::kShowAlert});
  const DialogId alert = quit.front().dialog;
  const DialogId window = Through(state, state.SaveAs(second)).front().dialog;

  ExpectKinds(state.Escaped(window), {Kind::kCloseDialog});
  const Effects next = state.Pressed(alert, AlertButton::kDontSave);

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
