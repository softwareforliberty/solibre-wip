// Covers: text-editor R27, R28, R39
//
// Closing and quitting: closing an edited window shows Save changes, whose
// Save, Don't Save and Cancel act as R27 says; every way a Save doesn't finish
// ends the pending save and the quit; a quit closes the shown dialogs and
// alerts first, then walks the edited documents, and never leaves itself
// waiting.
#include "core/editor_state.h"

#include <cerrno>
#include <cstdint>
#include <expected>
#include <optional>
#include <string>
#include <vector>

#include "../../support/check.h"
#include "../../support/cxx/expect.h"
#include "core/document_text.h"
#include "core/editor_ports.h"

// The ids and numbers are the tests' own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::testing::Expect;
using solibre::texteditor::AlertKind;
using solibre::texteditor::Button;
using solibre::texteditor::DialogId;
using solibre::texteditor::DocId;
using solibre::texteditor::EditorState;
using solibre::texteditor::Effect;
using solibre::texteditor::Effects;
using solibre::texteditor::Ending;
using solibre::texteditor::FileId;
using solibre::texteditor::NotText;
using solibre::texteditor::ReadText;

using Kind = Effect::Kind;

const std::string kFolder = "/users/user/documents";

std::vector<Kind> KindsOf(const Effects &effects) {
  std::vector<Kind> kinds;
  kinds.reserve(effects.size());
  for (const Effect &effect : effects) {
    kinds.push_back(effect.kind);
  }
  return kinds;
}

// Opens the file at `path` as inode `inode`, edited, and gives its id.
DocId EditedFile(EditorState &state, const std::string &path,
                 std::uint64_t inode) {
  Expect(KindsOf(EditorState::Open(path)) == std::vector<Kind>{Kind::kRead});
  const Effects shown =
      state.ReadDone(path, ReadText{FileId{1, inode}, Ending::kLf});
  Expect(shown.size() == 1);
  const DocId doc = shown.empty() ? 0 : shown.front().doc;
  Expect(!state.Edited(doc, true).empty());
  return doc;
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
  Expect(KindsOf(effects) == std::vector<Kind>{Kind::kShowAlert});
  Expect(effects.front().alert == AlertKind::kSaveChanges);
  return effects.front().dialog;
}

void TestAnUneditedWindowClosesAtOnce() {
  EditorState state;
  const DocId doc = state.New().front().doc;

  const Effects effects = state.Close(doc);

  Expect(KindsOf(effects) == std::vector<Kind>{Kind::kCloseDocument});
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

  Expect(KindsOf(effects) == std::vector<Kind>{Kind::kShowAlert});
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

  Expect(KindsOf(again) == std::vector<Kind>{Kind::kRaiseDialog});
  Expect(again.front().dialog == alert);
}

void TestAWindowWithASaveWindowRaisesItInsteadOfClosing() {
  EditorState state;
  const DocId doc = EditedFile(state, "/users/user/notes.txt", 10);
  const DialogId window = state.SaveAs(doc).front().dialog;

  const Effects effects = state.Close(doc);

  Expect(KindsOf(effects) == std::vector<Kind>{Kind::kRaiseDialog});
  Expect(effects.front().dialog == window);
  Expect(state.Find(doc) != nullptr);
}

void TestDontSaveClosesTheAlertThenTheWindow() {
  EditorState state;
  const DocId doc = EditedFile(state, "/users/user/notes.txt", 10);
  const DialogId alert = SaveChangesOf(state, doc);

  const Effects effects = state.Pressed(alert, Button::kDontSave);

  Expect(KindsOf(effects) ==
         std::vector<Kind>{Kind::kCloseDialog, Kind::kCloseDocument});
  Expect(effects.back().doc == doc);
  Expect(state.Find(doc) == nullptr);
  Expect(state.Alerts().empty());
}

void TestCancelAndEscapeKeepTheWindow() {
  EditorState state;
  const DocId doc = EditedFile(state, "/users/user/notes.txt", 10);
  const DialogId alert = SaveChangesOf(state, doc);

  Expect(KindsOf(state.Pressed(alert, Button::kCancel)) ==
         std::vector<Kind>{Kind::kCloseDialog});
  Expect(state.Find(doc) != nullptr);
  Expect(!state.DialogOf(doc));

  const DialogId again = SaveChangesOf(state, doc);
  Expect(KindsOf(state.Escaped(again)) ==
         std::vector<Kind>{Kind::kCloseDialog});
  Expect(state.Find(doc) != nullptr);
}

void TestSaveWritesTheFileThenClosesTheWindow() {
  EditorState state;
  const DocId doc = EditedFile(state, "/users/user/notes.txt", 10);
  const DialogId alert = SaveChangesOf(state, doc);

  const Effects pressed = state.Pressed(alert, Button::kSave);

  Expect(KindsOf(pressed) ==
         std::vector<Kind>{Kind::kCloseDialog, Kind::kWrite});
  Expect(pressed.back().path == "/users/user/notes.txt");
  Expect(state.Find(doc) != nullptr);

  const Effects written = state.Written(doc, FileId{1, 10});

  Expect(KindsOf(written) == std::vector<Kind>{Kind::kCloseDocument});
  Expect(state.Find(doc) == nullptr);
}

void TestSaveOnAnUntitledDocumentShowsTheSaveWindowInItsPlace() {
  EditorState state;
  const DocId doc = EditedUntitled(state);
  const DialogId alert = SaveChangesOf(state, doc);

  const Effects pressed = state.Pressed(alert, Button::kSave);

  Expect(KindsOf(pressed) ==
         std::vector<Kind>{Kind::kCloseDialog, Kind::kShowSave});
  const DialogId window = pressed.back().dialog;
  Expect(state.DialogOf(doc) == std::optional(window));

  Expect(KindsOf(state.SaveChosen(window, kFolder, "a.txt", false)) ==
         std::vector<Kind>{Kind::kCloseDialog, Kind::kWrite});
  Expect(KindsOf(state.Written(doc, FileId{1, 5})) ==
         std::vector<Kind>{Kind::kCloseDocument});
  Expect(state.Find(doc) == nullptr);
}

void TestAFailedWriteKeepsTheWindowAndEndsThePendingSave() {
  EditorState state;
  const DocId doc = EditedFile(state, "/users/user/notes.txt", 10);
  const DialogId alert = SaveChangesOf(state, doc);
  Expect(state.Pressed(alert, Button::kSave).size() == 2);

  const Effects failed = state.Written(doc, std::unexpected(EIO));

  Expect(KindsOf(failed) == std::vector<Kind>{Kind::kShowAlert});
  Expect(failed.front().alert == AlertKind::kSaveFailed);
  Expect(state.Find(doc) != nullptr);
  Expect(state.Find(doc)->edited);
  Expect(KindsOf(state.Pressed(failed.front().dialog, Button::kOk)) ==
         std::vector<Kind>{Kind::kCloseDialog});

  // A save of its own, later, doesn't close the window.
  Expect(KindsOf(state.Save(doc)) == std::vector<Kind>{Kind::kWrite});
  Expect(KindsOf(state.Written(doc, FileId{1, 10})) ==
         std::vector<Kind>{Kind::kRetitle});
  Expect(state.Find(doc) != nullptr);
}

void TestEveryWayTheSaveWindowClosesEndsThePendingSave() {
  EditorState state;
  const DocId doc = EditedUntitled(state);
  const DialogId alert = SaveChangesOf(state, doc);
  const DialogId window = state.Pressed(alert, Button::kSave).back().dialog;

  // Escape, Cancel, the close button and Super+W all reach the state as this.
  Expect(KindsOf(state.Escaped(window)) ==
         std::vector<Kind>{Kind::kCloseDialog});
  Expect(state.Find(doc) != nullptr);

  const DialogId again = state.SaveAs(doc).front().dialog;
  Expect(state.SaveChosen(again, kFolder, "a.txt", false).size() == 2);
  Expect(KindsOf(state.Written(doc, FileId{1, 5})) ==
         std::vector<Kind>{Kind::kRetitle});
  Expect(state.Find(doc) != nullptr);
}

void TestReplaceKeepsThePendingSaveAndItsCancelShowsTheWindowAgain() {
  EditorState state;
  const DocId doc = EditedUntitled(state);
  const DialogId alert = SaveChangesOf(state, doc);
  const DialogId window = state.Pressed(alert, Button::kSave).back().dialog;
  const DialogId replace =
      state.SaveChosen(window, kFolder, "a.txt", true).back().dialog;

  const Effects cancelled = state.Pressed(replace, Button::kCancel);
  Expect(KindsOf(cancelled) ==
         std::vector<Kind>{Kind::kCloseDialog, Kind::kShowSave});
  const DialogId again = cancelled.back().dialog;
  const DialogId replace_again =
      state.SaveChosen(again, kFolder, "a.txt", true).back().dialog;

  Expect(KindsOf(state.Pressed(replace_again, Button::kReplace)) ==
         std::vector<Kind>{Kind::kCloseDialog, Kind::kWrite});
  Expect(KindsOf(state.Written(doc, FileId{1, 5})) ==
         std::vector<Kind>{Kind::kCloseDocument});
}

void TestReplacesCancelThenTheSaveWindowsEscapeEndsThePendingSave() {
  EditorState state;
  const DocId doc = EditedUntitled(state);
  const DialogId alert = SaveChangesOf(state, doc);
  const DialogId window = state.Pressed(alert, Button::kSave).back().dialog;
  const DialogId replace =
      state.SaveChosen(window, kFolder, "a.txt", true).back().dialog;
  const DialogId again = state.Escaped(replace).back().dialog;

  Expect(KindsOf(state.Escaped(again)) ==
         std::vector<Kind>{Kind::kCloseDialog});

  Expect(
      state
          .SaveChosen(state.SaveAs(doc).front().dialog, kFolder, "a.txt", false)
          .size() == 2);
  Expect(KindsOf(state.Written(doc, FileId{1, 5})) ==
         std::vector<Kind>{Kind::kRetitle});
  Expect(state.Find(doc) != nullptr);
}

void TestQuitWithNothingToLoseQuitsAtOnce() {
  EditorState state;
  Expect(state.Start(true).empty());
  Expect(state.CanQuit());
  Expect(KindsOf(state.Quit()) == std::vector<Kind>{Kind::kQuit});

  const DocId doc = state.New().front().doc;
  Expect(state.CanQuit());
  Expect(KindsOf(state.Quit()) == std::vector<Kind>{Kind::kQuit});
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

  Expect(KindsOf(effects) ==
         std::vector<Kind>{Kind::kCloseDialog, Kind::kCloseDialog,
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
  Expect(KindsOf(quit) == std::vector<Kind>{Kind::kShowAlert});
  Expect(quit.front().name == "a.txt");

  const Effects next = state.Pressed(quit.front().dialog, Button::kDontSave);
  Expect(KindsOf(next) == std::vector<Kind>{Kind::kCloseDialog,
                                            Kind::kCloseDocument,
                                            Kind::kShowAlert});
  Expect(next[1].doc == first);
  Expect(next.back().name == "b.txt");

  const Effects last = state.Pressed(next.back().dialog, Button::kDontSave);
  Expect(KindsOf(last) == std::vector<Kind>{Kind::kCloseDialog,
                                            Kind::kCloseDocument, Kind::kQuit});
  Expect(last[1].doc == second);
  Expect(state.Find(unedited) != nullptr);
}

void TestCancelEndsTheQuitAndNoLaterCloseQuits() {
  EditorState state;
  const DocId first = EditedFile(state, "/users/user/a.txt", 10);
  Expect(EditedFile(state, "/users/user/b.txt", 11) != 0);
  const Effects quit = state.Quit();

  Expect(KindsOf(state.Pressed(quit.front().dialog, Button::kCancel)) ==
         std::vector<Kind>{Kind::kCloseDialog});

  // The walk isn't waiting: a close of another window ends nothing.
  const DocId third = state.New().front().doc;
  Expect(KindsOf(state.Close(third)) ==
         std::vector<Kind>{Kind::kCloseDocument});
  const DialogId alert = SaveChangesOf(state, first);
  Expect(KindsOf(state.Pressed(alert, Button::kDontSave)) ==
         std::vector<Kind>{Kind::kCloseDialog, Kind::kCloseDocument});

  // A quit later walks again from the first edited document.
  const Effects again = state.Quit();
  Expect(KindsOf(again) == std::vector<Kind>{Kind::kShowAlert});
  Expect(again.front().name == "b.txt");
}

void TestEscapeOnSaveChangesDuringAQuitEndsIt() {
  EditorState state;
  Expect(EditedFile(state, "/users/user/a.txt", 10) != 0);
  Expect(EditedFile(state, "/users/user/b.txt", 11) != 0);
  const Effects quit = state.Quit();

  Expect(KindsOf(state.Escaped(quit.front().dialog)) ==
         std::vector<Kind>{Kind::kCloseDialog});
  Expect(state.Alerts().empty());
}

void TestASaveThatFinishesContinuesTheQuit() {
  EditorState state;
  const DocId first = EditedFile(state, "/users/user/a.txt", 10);
  Expect(EditedFile(state, "/users/user/b.txt", 11) != 0);
  const Effects quit = state.Quit();
  Expect(KindsOf(state.Pressed(quit.front().dialog, Button::kSave)) ==
         std::vector<Kind>{Kind::kCloseDialog, Kind::kWrite});

  const Effects written = state.Written(first, FileId{1, 10});

  Expect(KindsOf(written) ==
         std::vector<Kind>{Kind::kCloseDocument, Kind::kShowAlert});
  Expect(written.back().name == "b.txt");
}

void TestASaveOfTheLastEditedDocumentThatFinishesQuits() {
  EditorState state;
  const DocId doc = EditedUntitled(state);
  const Effects quit = state.Quit();
  const DialogId window =
      state.Pressed(quit.front().dialog, Button::kSave).back().dialog;
  Expect(state.SaveChosen(window, kFolder, "a.txt", false).size() == 2);

  const Effects written = state.Written(doc, FileId{1, 5});

  Expect(KindsOf(written) ==
         std::vector<Kind>{Kind::kCloseDocument, Kind::kQuit});
}

void TestAFailedWriteEndsTheQuit() {
  EditorState state;
  const DocId first = EditedFile(state, "/users/user/a.txt", 10);
  Expect(EditedFile(state, "/users/user/b.txt", 11) != 0);
  const Effects quit = state.Quit();
  Expect(state.Pressed(quit.front().dialog, Button::kSave).size() == 2);

  const Effects failed = state.Written(first, std::unexpected(ENOSPC));

  Expect(KindsOf(failed) == std::vector<Kind>{Kind::kShowAlert});
  Expect(failed.front().alert == AlertKind::kSaveFailed);
  Expect(KindsOf(state.Pressed(failed.front().dialog, Button::kOk)) ==
         std::vector<Kind>{Kind::kCloseDialog});
  Expect(state.Alerts().empty());
  // A save of its own, later, quits nothing.
  Expect(KindsOf(state.Save(first)) == std::vector<Kind>{Kind::kWrite});
  Expect(KindsOf(state.Written(first, FileId{1, 10})) ==
         std::vector<Kind>{Kind::kRetitle});
}

void TestTheSaveWindowClosingDuringAQuitEndsIt() {
  EditorState state;
  const DocId first = EditedUntitled(state);
  Expect(EditedFile(state, "/users/user/b.txt", 11) != 0);
  const Effects quit = state.Quit();
  const DialogId window =
      state.Pressed(quit.front().dialog, Button::kSave).back().dialog;

  Expect(KindsOf(state.Escaped(window)) ==
         std::vector<Kind>{Kind::kCloseDialog});

  Expect(state.Alerts().empty());
  Expect(state.Find(first) != nullptr);
}

void TestAnotherQuitDuringAQuitClosesItsDialogsAndWalksAgain() {
  EditorState state;
  const DocId doc = EditedUntitled(state);
  const Effects quit = state.Quit();
  const DialogId window =
      state.Pressed(quit.front().dialog, Button::kSave).back().dialog;

  const Effects again = state.Quit();

  Expect(KindsOf(again) ==
         std::vector<Kind>{Kind::kCloseDialog, Kind::kShowAlert});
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
  const DialogId replace =
      state.SaveChosen(window, kFolder, "a.txt", true).back().dialog;

  const Effects quit = state.Quit();

  Expect(KindsOf(quit) ==
         std::vector<Kind>{Kind::kCloseDialog, Kind::kShowAlert});
  Expect(quit.front().dialog == replace);
  Expect(quit.back().alert == AlertKind::kSaveChanges);
}

void TestAGoneWindowTakesItsDialogsAndItsPendingWrite() {
  EditorState state;
  const DocId doc = EditedUntitled(state);
  const DialogId window = state.SaveAs(doc).front().dialog;

  const Effects effects = state.Gone(doc);

  Expect(KindsOf(effects) == std::vector<Kind>{Kind::kCloseDialog});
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
  Expect(KindsOf(gone) ==
         std::vector<Kind>{Kind::kCloseDialog, Kind::kShowAlert});
  Expect(gone.front().dialog == quit.front().dialog);
  Expect(gone.back().name == "b.txt");

  const Effects last = state.Gone(second);
  Expect(KindsOf(last) == std::vector<Kind>{Kind::kCloseDialog, Kind::kQuit});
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
  Expect(KindsOf(quit) == std::vector<Kind>{Kind::kShowAlert});
  const DialogId alert = quit.front().dialog;
  const DialogId window = state.SaveAs(second).front().dialog;

  Expect(KindsOf(state.Escaped(window)) ==
         std::vector<Kind>{Kind::kCloseDialog});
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
