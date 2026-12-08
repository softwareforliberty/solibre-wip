// Covers: text-editor R24, R25, R26
//
// Saving and opening through windows: Save writes the document's file or acts
// as Save As; Save As and Open… show one window each, a second request
// raising it; the Save window's Save writes a new file or, after Replace,
// replaces one, Replace's Cancel showing the Save window again; a failed write
// shows Save failed; the document's file and title follow a save.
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

const std::string kNotes = "/users/user/notes.txt";
const std::string kFolder = "/users/user/documents";

std::vector<Kind> KindsOf(const Effects &effects) {
  std::vector<Kind> kinds;
  kinds.reserve(effects.size());
  for (const Effect &effect : effects) {
    kinds.push_back(effect.kind);
  }
  return kinds;
}

// A state with one document opened from `path` (inode 10), and its id.
DocId OpenedFile(EditorState &state, const std::string &path) {
  Expect(KindsOf(EditorState::Open(path)) == std::vector<Kind>{Kind::kRead});
  const Effects shown =
      state.ReadDone(path, ReadText{FileId{1, 10}, Ending::kCrLf});
  Expect(shown.size() == 1);
  return shown.empty() ? 0 : shown.front().doc;
}

// A state with one untitled document, and its id.
DocId Untitled(EditorState &state) {
  const Effects shown = state.Start(false);
  Expect(shown.size() == 1);
  return shown.empty() ? 0 : shown.front().doc;
}

void TestSaveWritesTheFileOfADocumentThatHasOne() {
  EditorState state;
  const DocId doc = OpenedFile(state, kNotes);

  const Effects effects = state.Save(doc);

  Expect(KindsOf(effects) == std::vector<Kind>{Kind::kWrite});
  Expect(effects.front().doc == doc);
  Expect(effects.front().path == kNotes);
  Expect(effects.front().replace);
}

void TestAWriteThatEndsClearsEditedAndKeepsTheFile() {
  EditorState state;
  const DocId doc = OpenedFile(state, kNotes);
  Expect(KindsOf(state.Edited(doc, true)) == std::vector<Kind>{Kind::kRetitle});
  Expect(state.Title(doc).ends_with("Edited"));
  Expect(KindsOf(state.Save(doc)) == std::vector<Kind>{Kind::kWrite});

  const Effects effects = state.Written(doc, FileId{1, 10});

  Expect(KindsOf(effects) == std::vector<Kind>{Kind::kRetitle});
  Expect(effects.front().name == "notes.txt");
  Expect(!state.Find(doc)->edited);
  Expect(state.Find(doc)->path == kNotes);
  Expect(state.Find(doc)->file == std::optional(FileId{1, 10}));
}

void TestEditedRetitlesOnlyWhenItChanges() {
  EditorState state;
  const DocId doc = OpenedFile(state, kNotes);

  Expect(state.Edited(doc, false).empty());
  const Effects edited = state.Edited(doc, true);
  Expect(KindsOf(edited) == std::vector<Kind>{Kind::kRetitle});
  Expect(edited.front().name == "notes.txt \xE2\x80\x94 Edited");
  Expect(state.Edited(doc, true).empty());
  Expect(KindsOf(state.Edited(doc, false)) ==
         std::vector<Kind>{Kind::kRetitle});
  Expect(state.Edited(99, true).empty());
}

void TestSaveOnAnUntitledDocumentActsAsSaveAs() {
  EditorState state;
  const DocId doc = Untitled(state);

  const Effects effects = state.Save(doc);

  Expect(KindsOf(effects) == std::vector<Kind>{Kind::kShowSave});
  Expect(effects.front().doc == doc);
  Expect(effects.front().name == "Untitled.txt");
  Expect(effects.front().path.empty());
  Expect(effects.front().folder.empty());
}

void TestSaveAsShowsTheSaveWindowWithTheFilesName() {
  EditorState state;
  const DocId doc = OpenedFile(state, kNotes);

  const Effects effects = state.SaveAs(doc);

  Expect(KindsOf(effects) == std::vector<Kind>{Kind::kShowSave});
  Expect(effects.front().name == "notes.txt");
  Expect(effects.front().path == kNotes);
  Expect(state.DialogOf(doc) == std::optional(effects.front().dialog));
}

void TestSaveAsOfABadNameStartsWithUntitledTxt() {
  EditorState state;
  Expect(KindsOf(EditorState::Open("/a/bad-\xFF")) ==
         std::vector<Kind>{Kind::kRead});
  const DocId doc =
      state.ReadDone("/a/bad-\xFF", ReadText{FileId{1, 3}, Ending::kLf})
          .front()
          .doc;

  Expect(state.SaveAs(doc).front().name == "Untitled.txt");
}

void TestASecondRequestWhileTheSaveWindowIsShownRaisesIt() {
  EditorState state;
  const DocId doc = OpenedFile(state, kNotes);
  const DialogId dialog = state.SaveAs(doc).front().dialog;

  const Effects again = state.SaveAs(doc);
  const Effects save = state.Save(doc);

  Expect(KindsOf(again) == std::vector<Kind>{Kind::kRaiseDialog});
  Expect(again.front().dialog == dialog);
  Expect(KindsOf(save) == std::vector<Kind>{Kind::kRaiseDialog});
  Expect(save.front().dialog == dialog);
}

void TestEachDocumentHasASaveWindowOfItsOwn() {
  EditorState state;
  const DocId first = OpenedFile(state, kNotes);
  Expect(KindsOf(EditorState::Open("/users/user/b.txt")) ==
         std::vector<Kind>{Kind::kRead});
  const DocId second =
      state.ReadDone("/users/user/b.txt", ReadText{FileId{1, 11}, Ending::kLf})
          .front()
          .doc;

  const Effects one = state.SaveAs(first);
  const Effects two = state.SaveAs(second);

  Expect(KindsOf(two) == std::vector<Kind>{Kind::kShowSave});
  Expect(one.front().dialog != two.front().dialog);
}

void TestTheSaveWindowsSaveWritesANewFileInTheChosenFolder() {
  EditorState state;
  const DocId doc = Untitled(state);
  const DialogId dialog = state.SaveAs(doc).front().dialog;

  const Effects effects = state.SaveChosen(dialog, kFolder, "draft.txt", false);

  Expect(KindsOf(effects) ==
         std::vector<Kind>{Kind::kCloseDialog, Kind::kWrite});
  Expect(effects.front().dialog == dialog);
  Expect(effects.back().doc == doc);
  Expect(effects.back().path == kFolder + "/draft.txt");
  Expect(!effects.back().replace);
  Expect(!state.DialogOf(doc));
}

void TestAFolderWithATrailingSlashIsJoinedOnce() {
  EditorState state;
  const DocId doc = Untitled(state);
  const DialogId dialog = state.SaveAs(doc).front().dialog;

  const Effects effects = state.SaveChosen(dialog, "/", "a.txt", false);

  Expect(effects.back().path == "/a.txt");
}

void TestTheFileAndTitleFollowASaveAs() {
  EditorState state;
  const DocId doc = Untitled(state);
  Expect(state.Title(doc) == "Untitled");
  const DialogId dialog = state.SaveAs(doc).front().dialog;
  Expect(state.SaveChosen(dialog, kFolder, "draft.txt", false).size() == 2);
  Expect(!state.Edited(doc, true).empty());

  const Effects effects = state.Written(doc, FileId{1, 55});

  Expect(KindsOf(effects) == std::vector<Kind>{Kind::kRetitle});
  Expect(effects.front().name == "draft.txt");
  Expect(state.Find(doc)->path == kFolder + "/draft.txt");
  Expect(state.Find(doc)->file == std::optional(FileId{1, 55}));
  Expect(!state.Find(doc)->edited);
}

void TestANewFileFreesItsUntitledNumber() {
  EditorState state;
  const DocId first = Untitled(state);
  const DocId second = state.New().front().doc;
  Expect(state.Title(second) == "Untitled 2");
  const DialogId dialog = state.SaveAs(first).front().dialog;
  Expect(state.SaveChosen(dialog, kFolder, "a.txt", false).size() == 2);
  Expect(state.Written(first, FileId{1, 5}).size() == 1);

  const Effects again = state.New();

  Expect(again.front().name == "Untitled");
}

void TestATakenNameShowsReplaceAndItsReplaceWrites() {
  EditorState state;
  const DocId doc = Untitled(state);
  const DialogId window = state.SaveAs(doc).front().dialog;

  const Effects taken = state.SaveChosen(window, kFolder, "draft.txt", true);

  Expect(KindsOf(taken) ==
         std::vector<Kind>{Kind::kCloseDialog, Kind::kShowAlert});
  const Effect &alert = taken.back();
  Expect(alert.alert == AlertKind::kReplace);
  Expect(alert.name == "draft.txt");
  Expect(state.DialogOf(doc) == std::optional(alert.dialog));

  const Effects replaced = state.Pressed(alert.dialog, Button::kReplace);

  Expect(KindsOf(replaced) ==
         std::vector<Kind>{Kind::kCloseDialog, Kind::kWrite});
  Expect(replaced.back().path == kFolder + "/draft.txt");
  Expect(replaced.back().replace);
  Expect(!state.DialogOf(doc));
}

void TestReplacesCancelShowsTheSaveWindowAgainAsItWas() {
  EditorState state;
  const DocId doc = OpenedFile(state, kNotes);
  const DialogId window = state.SaveAs(doc).front().dialog;
  const Effects taken = state.SaveChosen(window, kFolder, "typed.txt", true);

  const Effects cancelled = state.Pressed(taken.back().dialog, Button::kCancel);

  Expect(KindsOf(cancelled) ==
         std::vector<Kind>{Kind::kCloseDialog, Kind::kShowSave});
  Expect(cancelled.back().doc == doc);
  Expect(cancelled.back().folder == kFolder);
  Expect(cancelled.back().name == "typed.txt");
  Expect(state.DialogOf(doc) == std::optional(cancelled.back().dialog));
}

void TestEscapeOnReplaceIsItsCancel() {
  EditorState state;
  const DocId doc = Untitled(state);
  const DialogId window = state.SaveAs(doc).front().dialog;
  const Effects taken = state.SaveChosen(window, kFolder, "a.txt", true);

  const Effects escaped = state.Escaped(taken.back().dialog);

  Expect(KindsOf(escaped) ==
         std::vector<Kind>{Kind::kCloseDialog, Kind::kShowSave});
  Expect(escaped.back().name == "a.txt");
}

void TestEscapeOnTheSaveWindowClosesItAndWritesNothing() {
  EditorState state;
  const DocId doc = Untitled(state);
  const DialogId window = state.SaveAs(doc).front().dialog;

  const Effects escaped = state.Escaped(window);

  Expect(KindsOf(escaped) == std::vector<Kind>{Kind::kCloseDialog});
  Expect(!state.DialogOf(doc));
  Expect(KindsOf(state.SaveAs(doc)) == std::vector<Kind>{Kind::kShowSave});
}

void TestAFailedWriteShowsSaveFailedAndTheDocumentStaysEdited() {
  EditorState state;
  const DocId doc = OpenedFile(state, kNotes);
  Expect(!state.Edited(doc, true).empty());
  Expect(KindsOf(state.Save(doc)) == std::vector<Kind>{Kind::kWrite});

  const Effects effects = state.Written(doc, std::unexpected(ENOSPC));

  Expect(KindsOf(effects) == std::vector<Kind>{Kind::kShowAlert});
  Expect(effects.front().alert == AlertKind::kSaveFailed);
  Expect(effects.front().name == "notes.txt");
  Expect(effects.front().error == ENOSPC);
  Expect(state.Find(doc)->edited);
  Expect(state.DialogOf(doc) == std::optional(effects.front().dialog));
}

void TestAFailedSaveAsLeavesTheDocumentAsItWasAndNamesTheNewFile() {
  EditorState state;
  const DocId doc = Untitled(state);
  const DialogId window = state.SaveAs(doc).front().dialog;
  Expect(state.SaveChosen(window, kFolder, "draft.txt", false).size() == 2);

  const Effects effects = state.Written(doc, std::unexpected(EACCES));

  Expect(effects.front().name == "draft.txt");
  Expect(state.Find(doc)->path.empty());
  Expect(!state.Find(doc)->file);
  Expect(state.Title(doc) == "Untitled");
}

void TestSaveFailedsOkClosesItAndTheDocumentCanBeSavedAgain() {
  EditorState state;
  const DocId doc = OpenedFile(state, kNotes);
  Expect(KindsOf(state.Save(doc)) == std::vector<Kind>{Kind::kWrite});
  const DialogId alert =
      state.Written(doc, std::unexpected(EIO)).front().dialog;

  Expect(KindsOf(state.Save(doc)) == std::vector<Kind>{Kind::kRaiseDialog});
  const Effects closed = state.Pressed(alert, Button::kOk);

  Expect(KindsOf(closed) == std::vector<Kind>{Kind::kCloseDialog});
  Expect(!state.DialogOf(doc));
  Expect(KindsOf(state.Save(doc)) == std::vector<Kind>{Kind::kWrite});
}

void TestAWriteOfADocumentThatIsNoLongerOpenIsIgnored() {
  EditorState state;
  Expect(state.Written(99, FileId{1, 1}).empty());
  Expect(state.Written(99, std::unexpected(EIO)).empty());
}

void TestTheMenuSavesTheFocusedWindowAndIsDisabledWithNone() {
  EditorState state;
  Expect(state.Start(true).empty());
  Expect(!state.Menu().save);
  Expect(!state.Menu().save_as);

  const DocId doc = OpenedFile(state, kNotes);

  Expect(state.Menu().save);
  Expect(state.Menu().save_as);
  Expect(state.Find(doc) != nullptr);
}

void TestOpenShowsTheOpenWindowBeginningAtTheFocusedDocumentsFile() {
  EditorState state;
  Expect(state.Start(true).empty());

  const Effects none = state.OpenWindow();
  Expect(KindsOf(none) == std::vector<Kind>{Kind::kShowOpen});
  Expect(none.front().path.empty());
  Expect(state.Escaped(none.front().dialog).size() == 1);

  Expect(OpenedFile(state, kNotes) != 0);
  const Effects focused = state.OpenWindow();
  Expect(KindsOf(focused) == std::vector<Kind>{Kind::kShowOpen});
  Expect(focused.front().path == kNotes);
  Expect(state.OpenDialog() == std::optional(focused.front().dialog));
}

void TestASecondOpenRaisesTheOpenWindow() {
  EditorState state;
  Expect(state.Start(true).empty());
  const DialogId window = state.OpenWindow().front().dialog;

  const Effects again = state.OpenWindow();

  Expect(KindsOf(again) == std::vector<Kind>{Kind::kRaiseDialog});
  Expect(again.front().dialog == window);
}

void TestTheOpenWindowsOpenClosesItThenReadsThePath() {
  EditorState state;
  Expect(state.Start(true).empty());
  const DialogId window = state.OpenWindow().front().dialog;

  const Effects effects = state.OpenChosen(window, kNotes);

  Expect(KindsOf(effects) ==
         std::vector<Kind>{Kind::kCloseDialog, Kind::kRead});
  Expect(effects.back().path == kNotes);
  Expect(!state.OpenDialog());
}

void TestAnOpenOfAFailedPathShowsItsAlertWithTheOpenWindowClosed() {
  EditorState state;
  Expect(state.Start(true).empty());
  const DialogId window = state.OpenWindow().front().dialog;
  Expect(state.OpenChosen(window, kNotes).size() == 2);

  const Effects effects = state.ReadDone(kNotes, NotText{});

  Expect(KindsOf(effects) == std::vector<Kind>{Kind::kShowAlert});
  Expect(!state.OpenDialog());
}

void TestEscapeOnTheOpenWindowClosesIt() {
  EditorState state;
  Expect(state.Start(true).empty());
  const DialogId window = state.OpenWindow().front().dialog;

  const Effects escaped = state.Escaped(window);

  Expect(KindsOf(escaped) == std::vector<Kind>{Kind::kCloseDialog});
  Expect(!state.OpenDialog());
  Expect(KindsOf(state.OpenWindow()) == std::vector<Kind>{Kind::kShowOpen});
}

void TestAChoiceOfAWindowThatIsNotShownIsIgnored() {
  EditorState state;
  Expect(state.Start(true).empty());

  Expect(state.OpenChosen(7, kNotes).empty());
  Expect(state.SaveChosen(7, kFolder, "a", false).empty());
}

// Opens `path` as the file with `inode`, and gives its id.
DocId OpenedAs(EditorState &state, const std::string &path,
               std::uint64_t inode) {
  const Effects shown =
      state.ReadDone(path, ReadText{FileId{1, inode}, Ending::kLf});
  Expect(shown.size() == 1);
  return shown.empty() ? 0 : shown.front().doc;
}

void TestEachDocumentsWriteIsItsOwn() {
  EditorState state;
  const DocId first = OpenedAs(state, kNotes, 10);
  const DocId second = OpenedAs(state, "/users/user/other.txt", 11);
  Expect(!state.Edited(first, true).empty());
  Expect(!state.Edited(second, true).empty());
  Expect(KindsOf(state.Save(first)) == std::vector<Kind>{Kind::kWrite});
  Expect(KindsOf(state.Save(second)) == std::vector<Kind>{Kind::kWrite});
  // A second Save of the first replaces its pending write, and keeps the
  // second's.
  Expect(KindsOf(state.Save(first)) == std::vector<Kind>{Kind::kWrite});

  Expect(KindsOf(state.Written(second, FileId{1, 11})) ==
         std::vector<Kind>{Kind::kRetitle});
  Expect(state.Find(second)->path == "/users/user/other.txt");
  Expect(KindsOf(state.Written(first, FileId{1, 10})) ==
         std::vector<Kind>{Kind::kRetitle});
  Expect(state.Find(first)->path == kNotes);
  Expect(state.Written(first, FileId{1, 10}).empty());
}

void TestDialogsAreGivenConsecutiveIds() {
  EditorState state;
  const DocId first = OpenedAs(state, kNotes, 10);
  const DocId second = OpenedAs(state, "/users/user/other.txt", 11);
  const DialogId one = state.SaveAs(first).front().dialog;
  const DialogId two = state.SaveAs(second).front().dialog;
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
  TestSaveOnAnUntitledDocumentActsAsSaveAs();
  TestSaveAsShowsTheSaveWindowWithTheFilesName();
  TestSaveAsOfABadNameStartsWithUntitledTxt();
  TestASecondRequestWhileTheSaveWindowIsShownRaisesIt();
  TestEachDocumentHasASaveWindowOfItsOwn();
  TestTheSaveWindowsSaveWritesANewFileInTheChosenFolder();
  TestAFolderWithATrailingSlashIsJoinedOnce();
  TestTheFileAndTitleFollowASaveAs();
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
