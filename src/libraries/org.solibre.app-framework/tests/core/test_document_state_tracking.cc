// Covers: file-tracking R8, R9, R10, R11, R12, R13, R20, R21
//
// A document follows its file: watched once opened or first saved, its title
// and Save window following a move, left edited and untracked by a delete or
// a move into the Trash, and asking where the file is before each save.
#include "core/document_state.h"

// jscpd:ignore-start
#include <cstdint>
#include <optional>
#include <string>

#include <solibre/app-framework/document_files.h>
#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../support/state_fixtures.h"
// jscpd:ignore-end

// The ids and inodes are the tests' own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

// jscpd:ignore-start (each test names the symbols it uses)
using solibre::appframework::FileId;
using solibre::appframework::detail::DocId;
using solibre::appframework::detail::DocumentState;
using solibre::appframework::detail::Effects;
using solibre::testing::Expect;

using solibre::appframework::detail::testing::ExpectKinds;
using solibre::appframework::detail::testing::Kind;
using solibre::appframework::detail::testing::OpenWith;
using solibre::appframework::detail::testing::Through;
// jscpd:ignore-end

const std::string kNotes = "/users/user/documents/notes.txt";

void TestAnOpenedFileIsWatchedAndPutFirstInTheRecentDocuments() {
  DocumentState state;
  Expect(state.Start(true).empty());

  const Effects effects =
      OpenWith(state, kNotes, FileId{.device = 1, .inode = 10});

  ExpectKinds(effects, {Kind::kShowDocument, Kind::kWatch, Kind::kRecentAdd});
  if (effects.size() != 3) {
    return;
  }
  Expect(effects[1].doc == effects[0].doc);
  Expect(effects[1].path == kNotes);
  Expect(effects[1].file == std::optional(FileId{.device = 1, .inode = 10}));
  Expect(effects[2].path == kNotes);
}

void TestADocumentIsTrackedOnlyOnceTheEdgeSaysItMadeTheWatch() {
  DocumentState state;
  Expect(state.Start(true).empty());
  const DocId doc =
      OpenWith(state, kNotes, FileId{.device = 1, .inode = 10}).front().doc;
  Expect(!state.Find(doc)->tracked);

  state.Tracked(doc, true);
  Expect(state.Find(doc)->tracked);

  state.Tracked(doc, false);
  Expect(!state.Find(doc)->tracked);
}

void TestAnUntitledDocumentIsNeverTracked() {
  DocumentState state;
  const DocId doc = state.Start(false).front().doc;

  state.Tracked(doc, true);

  Expect(!state.Find(doc)->tracked);
}

// Saves `doc` as `name` in `folder` through its Save window, which wasn't
// taken, and gives the effects of the write's end with the file `file`.
Effects SavedAs(DocumentState &state, DocId doc, const std::string &folder,
                const std::string &name, FileId file) {
  Effects shown = Through(state, state.SaveAs(doc));
  if (!shown.empty() && shown.front().kind == Kind::kLocate) {
    shown = state.Located(doc, {.path = state.Find(doc)->path});
  }
  ExpectKinds(shown, {Kind::kShowSave});
  const Effects chosen =
      state.SaveChosen(shown.front().dialog, folder, name, false);
  ExpectKinds(chosen, {Kind::kCloseDialog, Kind::kWrite});
  return state.Written(doc, file);
}

void TestTheFirstSaveOfAnUntitledDocumentWatchesAndRecordsItsFile() {
  DocumentState state;
  const DocId doc = state.Start(false).front().doc;
  Expect(!state.Edited(doc, true).empty());

  const Effects written = SavedAs(state, doc, "/users/user/documents", "a.txt",
                                  FileId{.device = 1, .inode = 20});

  ExpectKinds(written, {Kind::kRetitle, Kind::kWatch, Kind::kRecentAdd});
  if (written.size() != 3) {
    return;
  }
  Expect(written[1].doc == doc);
  Expect(written[1].path == "/users/user/documents/a.txt");
  Expect(written[1].file == std::optional(FileId{.device = 1, .inode = 20}));
  Expect(written[2].path == "/users/user/documents/a.txt");
}

// Opens `path` as the file with the inode and has the watch made.
DocId Tracked(DocumentState &state, const std::string &path,
              std::uint64_t inode) {
  const DocId doc =
      OpenWith(state, path, FileId{.device = 1, .inode = inode}).front().doc;
  state.Tracked(doc, true);
  return doc;
}

// A tracked document at `kNotes`, which Save asked where its file is.
DocId AskedToSave(DocumentState &state) {
  const DocId doc = Tracked(state, kNotes, 10);
  Expect(!state.Edited(doc, true).empty());
  ExpectKinds(Through(state, state.Save(doc)), {Kind::kLocate});
  return doc;
}

// A tracked document at `kNotes`, which Save As asked where its file is.
DocId AskedToSaveAs(DocumentState &state) {
  const DocId doc = Tracked(state, kNotes, 10);
  ExpectKinds(Through(state, state.SaveAs(doc)), {Kind::kLocate});
  return doc;
}

void TestASaveOfATrackedDocumentFollowsTheFileItWrote() {
  DocumentState state;
  const DocId doc = AskedToSave(state);
  ExpectKinds(state.Located(doc, {.path = kNotes}), {Kind::kWrite});

  const Effects written = state.Written(doc, FileId{.device = 1, .inode = 11});

  ExpectKinds(written, {Kind::kRetitle, Kind::kFollow});
  if (written.size() != 2) {
    return;
  }
  Expect(written[1].doc == doc);
  Expect(written[1].path == kNotes);
  Expect(state.Find(doc)->file ==
         std::optional(FileId{.device = 1, .inode = 11}));
}

void TestASaveAsOfATrackedDocumentFollowsTheNewFileAndRecordsIt() {
  DocumentState state;
  const DocId doc = Tracked(state, kNotes, 10);

  const Effects written = SavedAs(state, doc, "/users/user/documents",
                                  "copy.txt", FileId{.device = 1, .inode = 30});

  ExpectKinds(written, {Kind::kRetitle, Kind::kFollow, Kind::kRecentAdd});
  if (written.size() != 3) {
    return;
  }
  Expect(written[1].path == "/users/user/documents/copy.txt");
  Expect(written[2].path == "/users/user/documents/copy.txt");
}

void TestASaveToTheSameFileOfADocumentWhoseWatchFailedWatchesNothing() {
  DocumentState state;
  const DocId doc =
      OpenWith(state, kNotes, FileId{.device = 1, .inode = 10}).front().doc;
  Expect(!state.Edited(doc, true).empty());
  ExpectKinds(Through(state, state.Save(doc)), {Kind::kWrite});

  ExpectKinds(state.Written(doc, FileId{.device = 1, .inode = 11}),
              {Kind::kRetitle});
}

void TestClosingATrackedDocumentEndsItsWatch() {
  DocumentState state;
  const DocId doc = Tracked(state, kNotes, 10);

  const Effects closed = Through(state, state.Close(doc));

  ExpectKinds(closed, {Kind::kUnwatch, Kind::kCloseDocument});
  if (closed.size() != 2) {
    return;
  }
  Expect(closed[0].doc == doc);
}

void TestAWindowThatIsGoneEndsItsDocumentsWatch() {
  DocumentState state;
  const DocId doc = Tracked(state, kNotes, 10);

  const Effects gone = state.Gone(doc);

  ExpectKinds(gone, {Kind::kUnwatch});
  Expect(state.Find(doc) == nullptr);
}

void TestADocumentWithNoWatchHasNothingToEnd() {
  DocumentState state;
  const DocId doc =
      OpenWith(state, kNotes, FileId{.device = 1, .inode = 10}).front().doc;

  ExpectKinds(Through(state, state.Close(doc)), {Kind::kCloseDocument});
}

const std::string kRenamed = "/users/user/documents/renamed.txt";

void TestAMovedFileRetitlesItsDocumentAndMovesItsRecentEntry() {
  DocumentState state;
  const DocId doc = Tracked(state, kNotes, 10);

  const Effects moved = state.Moved(doc, kRenamed);

  ExpectKinds(moved, {Kind::kRetitle, Kind::kRecentMove});
  if (moved.size() != 2) {
    return;
  }
  Expect(moved[0].doc == doc);
  Expect(moved[0].name == "renamed.txt");
  Expect(moved[1].doc == doc);
  Expect(moved[1].previous == kNotes);
  Expect(moved[1].path == kRenamed);
  Expect(state.Find(doc)->path == kRenamed);
  Expect(state.Title(doc) == "renamed.txt");
}

void TestAMoveKeepsTheEditedMarkOfTheTitle() {
  DocumentState state;
  const DocId doc = Tracked(state, kNotes, 10);
  Expect(!state.Edited(doc, true).empty());

  const Effects moved = state.Moved(doc, kRenamed);

  ExpectKinds(moved, {Kind::kRetitle, Kind::kRecentMove});
  if (moved.empty()) {
    return;
  }
  Expect(moved.front().name == "renamed.txt \xE2\x80\x94 Edited");
  Expect(state.Find(doc)->edited);
}

void TestAMoveToAnotherFolderOfTheSameNameChangesNoTitle() {
  DocumentState state;
  const DocId doc = Tracked(state, kNotes, 10);

  const Effects moved = state.Moved(doc, "/users/user/archive/notes.txt");

  ExpectKinds(moved, {Kind::kRecentMove});
  Expect(state.Find(doc)->path == "/users/user/archive/notes.txt");
}

void TestTheSaveWindowAfterAMoveStartsFromTheNewPath() {
  DocumentState state;
  const DocId doc = Tracked(state, kNotes, 10);
  Expect(!state.Moved(doc, kRenamed).empty());
  ExpectKinds(Through(state, state.SaveAs(doc)), {Kind::kLocate});

  const Effects shown = state.Located(doc, {.path = kRenamed});

  ExpectKinds(shown, {Kind::kShowSave});
  if (shown.empty()) {
    return;
  }
  Expect(shown.front().path == kRenamed);
  Expect(shown.front().folder.empty());
  Expect(shown.front().name == "renamed.txt");
}

void TestAMoveOfADocumentWithNoWatchOrNoneIsIgnored() {
  DocumentState state;
  const DocId doc =
      OpenWith(state, kNotes, FileId{.device = 1, .inode = 10}).front().doc;

  Expect(state.Moved(doc, kRenamed).empty());
  Expect(state.Moved(99, kRenamed).empty());
  Expect(state.Find(doc)->path == kNotes);
}

void TestAMoveToTheSamePathChangesNothing() {
  DocumentState state;
  const DocId doc = Tracked(state, kNotes, 10);

  Expect(state.Moved(doc, kNotes).empty());
}

void TestADeletedFileLeavesTheDocumentOpenEditedAndUntracked() {
  DocumentState state;
  const DocId doc = Tracked(state, kNotes, 10);

  const Effects deleted = state.Deleted(doc);

  ExpectKinds(deleted, {Kind::kUnwatch, Kind::kRetitle, Kind::kRecentDrop});
  if (deleted.size() != 3) {
    return;
  }
  Expect(deleted[0].doc == doc);
  Expect(deleted[1].name == "notes.txt \xE2\x80\x94 Edited");
  Expect(deleted[2].path == kNotes);
  const solibre::appframework::detail::OpenDocument *document = state.Find(doc);
  Expect(document != nullptr && document->edited && document->deleted &&
         !document->tracked);
  Expect(document != nullptr && document->path == kNotes);
}

void TestADeletedFileOfAnEditedDocumentChangesNoTitle() {
  DocumentState state;
  const DocId doc = Tracked(state, kNotes, 10);
  Expect(!state.Edited(doc, true).empty());

  const Effects deleted = state.Deleted(doc);

  ExpectKinds(deleted, {Kind::kUnwatch, Kind::kRecentDrop});
}

void TestADeleteOfADocumentWithNoWatchOrNoneIsIgnored() {
  DocumentState state;
  const DocId doc =
      OpenWith(state, kNotes, FileId{.device = 1, .inode = 10}).front().doc;

  Expect(state.Deleted(doc).empty());
  Expect(state.Deleted(99).empty());
  Expect(!state.Find(doc)->deleted);
  Expect(!state.Find(doc)->edited);
}

void TestADeletedDocumentStaysEditedWhateverTheAppSays() {
  DocumentState state;
  const DocId doc = Tracked(state, kNotes, 10);
  Expect(!state.Deleted(doc).empty());

  Expect(state.Edited(doc, false).empty());

  Expect(state.Find(doc)->edited);
}

void TestAMoveIntoTheTrashIsADeletionKeepingTheLastPath() {
  DocumentState state;
  const DocId doc = Tracked(state, kNotes, 10);

  const Effects trashed = state.Moved(
      doc, "/users/user/library/trash/items/notes.txt", /*in_trash=*/true);

  ExpectKinds(trashed, {Kind::kUnwatch, Kind::kRetitle, Kind::kRecentDrop});
  Expect(state.Find(doc)->path == kNotes);
  Expect(state.Find(doc)->deleted);
}

void TestTheSaveOfADeletedDocumentAsksWhereStartingFromItsLastFolder() {
  DocumentState state;
  const DocId doc = Tracked(state, kNotes, 10);
  Expect(!state.Deleted(doc).empty());

  const Effects saved = Through(state, state.Save(doc));

  ExpectKinds(saved, {Kind::kShowSave});
  if (saved.empty()) {
    return;
  }
  Expect(saved.front().folder == "/users/user/documents");
  Expect(saved.front().name == "notes.txt");
}

void TestClosingADeletedDocumentShowsSaveChanges() {
  DocumentState state;
  const DocId doc = Tracked(state, kNotes, 10);
  Expect(!state.Deleted(doc).empty());

  const Effects closing = Through(state, state.Close(doc));

  ExpectKinds(closing, {Kind::kShowAlert});
  Expect(closing.front().alert ==
         solibre::appframework::detail::AlertKind::kSaveChanges);
}

void TestASaveAsOfADeletedDocumentGivesItAFileAgain() {
  DocumentState state;
  const DocId doc = Tracked(state, kNotes, 10);
  Expect(!state.Deleted(doc).empty());

  // The same name in the same folder: a file made anew.
  const Effects written =
      SavedAs(state, doc, "/users/user/documents", "notes.txt",
              FileId{.device = 1, .inode = 40});

  ExpectKinds(written, {Kind::kRetitle, Kind::kWatch, Kind::kRecentAdd});
  Expect(!state.Find(doc)->deleted);
  Expect(!state.Find(doc)->edited);
}

void TestASaveOfATrackedDocumentAsksWhereItsFileIsBeforeWriting() {
  DocumentState state;
  const DocId doc = Tracked(state, kNotes, 10);
  Expect(!state.Edited(doc, true).empty());

  const Effects asked = Through(state, state.Save(doc));

  ExpectKinds(asked, {Kind::kLocate});
  if (asked.empty()) {
    return;
  }
  Expect(asked.front().doc == doc);
  const Effects written = state.Located(doc, {.path = kNotes});
  ExpectKinds(written, {Kind::kWrite});
  if (written.empty()) {
    return;
  }
  Expect(written.front().path == kNotes);
  Expect(written.front().replace);
}

void TestASaveWritesToWhereTheFileHasMoved() {
  DocumentState state;
  const DocId doc = AskedToSave(state);

  const Effects written = state.Located(doc, {.path = kRenamed});

  ExpectKinds(written, {Kind::kRetitle, Kind::kRecentMove, Kind::kWrite});
  if (written.size() != 3) {
    return;
  }
  Expect(written[2].path == kRenamed);
  Expect(state.Find(doc)->path == kRenamed);
}

void TestASaveOfAFileWithNoNameLeftIsASaveAs() {
  DocumentState state;
  const DocId doc = AskedToSave(state);

  const Effects shown = state.Located(doc, {});

  // Edited already, so no new title.
  ExpectKinds(shown, {Kind::kUnwatch, Kind::kRecentDrop, Kind::kShowSave});
  Expect(state.Find(doc)->deleted);
}

void TestASaveOfAFileInTheTrashIsASaveAs() {
  DocumentState state;
  const DocId doc = AskedToSave(state);

  const Effects shown = state.Located(
      doc,
      {.path = "/users/user/library/trash/items/notes.txt", .in_trash = true});

  ExpectKinds(shown, {Kind::kUnwatch, Kind::kRecentDrop, Kind::kShowSave});
}

void TestASaveAsWindowOfATrackedDocumentAsksWhereItsFileIsFirst() {
  DocumentState state;
  const DocId doc = AskedToSaveAs(state);

  const Effects shown = state.Located(doc, {.path = kRenamed});

  ExpectKinds(shown, {Kind::kRetitle, Kind::kRecentMove, Kind::kShowSave});
  if (shown.size() != 3) {
    return;
  }
  Expect(shown[2].path == kRenamed);
  Expect(shown[2].name == "renamed.txt");
}

void TestTheSaveOfSaveChangesAsksWhereTheFileIsToo() {
  DocumentState state;
  const DocId doc = Tracked(state, kNotes, 10);
  Expect(!state.Edited(doc, true).empty());
  const Effects alert = Through(state, state.Close(doc));
  ExpectKinds(alert, {Kind::kShowAlert});
  if (alert.empty()) {
    return;
  }

  const Effects asked = state.Pressed(
      alert.front().dialog, solibre::appframework::detail::AlertButton::kSave);

  ExpectKinds(asked, {Kind::kCloseDialog, Kind::kLocate});
  const Effects written = state.Located(doc, {.path = kRenamed});
  ExpectKinds(written, {Kind::kRetitle, Kind::kRecentMove, Kind::kWrite});
}

void TestAnAnswerNothingWaitsForOnlyFollowsTheFile() {
  DocumentState state;
  const DocId doc = Tracked(state, kNotes, 10);

  ExpectKinds(state.Located(doc, {.path = kRenamed}),
              {Kind::kRetitle, Kind::kRecentMove});
  ExpectKinds(state.Located(doc, {.path = kRenamed}), {});
  Expect(state.Located(99, {.path = kRenamed}).empty());
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestASaveWritesToWhereTheFileHasMoved();
  TestASaveOfAFileWithNoNameLeftIsASaveAs();
  TestASaveOfAFileInTheTrashIsASaveAs();
  TestASaveAsWindowOfATrackedDocumentAsksWhereItsFileIsFirst();
  TestTheSaveOfSaveChangesAsksWhereTheFileIsToo();
  TestAnAnswerNothingWaitsForOnlyFollowsTheFile();
  TestASaveOfATrackedDocumentAsksWhereItsFileIsBeforeWriting();
  TestAMoveIntoTheTrashIsADeletionKeepingTheLastPath();
  TestTheSaveOfADeletedDocumentAsksWhereStartingFromItsLastFolder();
  TestClosingADeletedDocumentShowsSaveChanges();
  TestASaveAsOfADeletedDocumentGivesItAFileAgain();
  TestADeletedFileOfAnEditedDocumentChangesNoTitle();
  TestADeleteOfADocumentWithNoWatchOrNoneIsIgnored();
  TestADeletedDocumentStaysEditedWhateverTheAppSays();
  TestADeletedFileLeavesTheDocumentOpenEditedAndUntracked();
  TestAMoveKeepsTheEditedMarkOfTheTitle();
  TestAMoveToAnotherFolderOfTheSameNameChangesNoTitle();
  TestTheSaveWindowAfterAMoveStartsFromTheNewPath();
  TestAMoveOfADocumentWithNoWatchOrNoneIsIgnored();
  TestAMoveToTheSamePathChangesNothing();
  TestAMovedFileRetitlesItsDocumentAndMovesItsRecentEntry();
  TestClosingATrackedDocumentEndsItsWatch();
  TestAWindowThatIsGoneEndsItsDocumentsWatch();
  TestADocumentWithNoWatchHasNothingToEnd();
  TestASaveOfATrackedDocumentFollowsTheFileItWrote();
  TestASaveAsOfATrackedDocumentFollowsTheNewFileAndRecordsIt();
  TestASaveToTheSameFileOfADocumentWhoseWatchFailedWatchesNothing();
  TestTheFirstSaveOfAnUntitledDocumentWatchesAndRecordsItsFile();
  TestADocumentIsTrackedOnlyOnceTheEdgeSaysItMadeTheWatch();
  TestAnUntitledDocumentIsNeverTracked();
  TestAnOpenedFileIsWatchedAndPutFirstInTheRecentDocuments();
  return check_status();
}
