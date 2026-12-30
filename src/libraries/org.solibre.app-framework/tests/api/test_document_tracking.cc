// Covers: file-tracking R8, R9, R10, R11, R12, R13, R20, R21, R24, R26, Q1
//
// A document follows its file through the public API, over a fake watcher and
// a fake recent store: the watch an open makes, a move that retitles, a
// deletion that leaves the document edited, a save that goes to the file's
// current path, and the recent list kept as documents open, move and are
// deleted. Three cases run the controller's own watcher over real files.
#include <sys/stat.h>

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <string>
#include <utility>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../../tests/support/cxx/scratch_tree.h"
#include "../support/documents_rig.h"
#include "protocol/app.h"
#include "solibre/app-framework/document.h"
#include "solibre/app-framework/document_files.h"
#include "solibre/file-operations/watcher.h"

// The numbers are ids and inodes.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace app = solibre::display::protocol::app;
using solibre::appframework::DocumentOptions;
using solibre::appframework::FileId;
using solibre::appframework::testing::ChooserRecord;
using solibre::appframework::testing::DocumentRig;
using solibre::appframework::testing::FakeChooser;
using solibre::fileoperations::WatchReport;
using solibre::fileoperations::WatchStart;
using solibre::testing::Expect;
using solibre::testing::RunTreeCases;
using solibre::testing::ScratchTree;

using Paths = std::vector<std::string>;
using Turns = std::vector<DocumentRig::Turn>;

const std::string kNotes = "/users/user/notes.txt";
const std::string kOther = "/users/user/other.txt";
const std::string kMoved = "/users/user/renamed.txt";
const std::string kFolderMoved = "/users/user/documents/notes.txt";
const std::string kInTrash = "/users/user/library/trash/notes.txt";
const std::string kTrashed = "/users/user/library/trash/old.txt";
const std::string kEdited = " \xE2\x80\x94 Edited";
const std::string kChangedStart =
    "\xE2\x80\x9Cnotes.txt\xE2\x80\x9D was modified";
// The Untitled document the start makes is the first; the notes are the
// second, in the window of that number.
constexpr std::uint32_t kDocument = 2;
constexpr std::uint32_t kWindow = 2;
// The File menu's Save.
constexpr std::uint32_t kSave = 6;

DocumentOptions Options() {
  DocumentOptions options;
  options.edit_menu = true;
  return options;
}

// Reports, as the watcher would, what happened to the document's file.
void Report(DocumentRig &rig, WatchReport::Kind kind,
            const std::string &path = "") {
  if (kind == WatchReport::Kind::kMoved) {
    // The file is where the report says, for what asks the watcher for it.
    rig.watcher.fake.paths[kDocument] = path;
  }
  rig.watcher.Report({.key = kDocument, .kind = kind, .path = path});
}

// The latest Save or Open window shown, or a blank record when none was.
ChooserRecord LastChooser(const DocumentRig &rig) {
  return rig.choosers.records.empty() ? ChooserRecord{}
                                      : rig.choosers.records.back();
}

// Starts the rig, opens `path` in a first turn, then runs `turns`, and expects
// a clean end.
void OpenThen(DocumentRig &rig, const std::string &path, Turns turns) {
  rig.files.existing.insert(path);
  rig.files.existing.insert(kOther);
  rig.files.existing.insert(kMoved);
  rig.files.existing.insert(kFolderMoved);
  rig.files.contents[kOther] = "other";
  Expect(rig.controller.Start().has_value());
  turns.insert(turns.begin(),
               DocumentRig::Turn{.act = nullptr, .sent = {app::Open{path}}});
  Expect(rig.Turns(std::move(turns)) == 1);
}

// The same for the notes, holding `hello`.
void OpenNotesThen(DocumentRig &rig, Turns turns) {
  rig.files.contents[kNotes] = "hello";
  OpenThen(rig, kNotes, std::move(turns));
}

// What the loop does once a report is made, which the watcher's descriptor
// wakes it for one turn later.
Turns Reported(std::function<void()> report) {
  return {{.act = std::move(report), .sent = {}},
          {.act = nullptr, .sent = {}},
          {.act = nullptr, .sent = {}}};
}

// The same, then File > Save.
Turns ReportedThenSave(std::function<void()> report) {
  Turns turns = Reported(std::move(report));
  turns.push_back({.act = nullptr, .sent = {app::Picked{kSave}}});
  turns.push_back({.act = nullptr, .sent = {}});
  turns.push_back({.act = nullptr, .sent = {}});
  return turns;
}

// The notes edited and `before` done, then File > Save.
Turns EditedThenSave(DocumentRig &rig, std::function<void()> before = {}) {
  return {{.act =
               [&rig, before = std::move(before)] {
                 rig.log.alive.at(1)->Edit(true);
                 if (before) {
                   before();
                 }
               },
           .sent = {}},
          {.act = nullptr, .sent = {app::Picked{kSave}}},
          {.act = nullptr, .sent = {}},
          {.act = nullptr, .sent = {}}};
}

void TestAnOpenedFileIsWatchedUnderItsIdentity() {
  DocumentRig rig(Options());

  OpenNotesThen(rig, {{.act = nullptr, .sent = {}}});

  Expect(rig.watcher.fake.watched.size() == 1);
  Expect(rig.watcher.fake.watched.contains(kDocument));
  Expect(rig.watcher.fake.watched[kDocument] == kNotes);
  Expect(rig.watcher.identities[kDocument].device == 1);
}

void TestAnOpenedFileJoinsTheRecentDocuments() {
  DocumentRig rig(Options());

  OpenNotesThen(rig, {{.act = nullptr, .sent = {}}});

  Expect(rig.recent.held == (Paths{kNotes}));
}

void TestAnUntitledDocumentIsNotWatchedNorRecent() {
  DocumentRig rig(Options());
  Expect(rig.controller.Start().has_value());

  Expect(rig.harness.Run() == 1);

  Expect(rig.watcher.fake.watched.empty());
  Expect(rig.recent.held.empty());
  Expect(rig.recent.stores == 0);
}

void TestAFileThatCantBeWatchedLeavesTheDocumentUntracked() {
  DocumentRig rig(Options());
  rig.watcher.fake.refusing = 28;

  OpenNotesThen(rig,
                Reported([&] { Report(rig, WatchReport::Kind::kChanged); }));

  // Open as usual, still a recent document, and a Changed it gets is
  // ignored: no alert.
  Expect(rig.WindowTitles().back() == "notes.txt");
  Expect(rig.recent.held == (Paths{kNotes}));
  Expect(!rig.SaidTextStartingWith(kChangedStart));
}

void TestAWatchThatFindsAnotherFileActsAsChanged() {
  DocumentRig rig(Options());
  rig.watcher.fake.start = WatchStart::kChanged;

  OpenNotesThen(rig,
                {{.act = nullptr, .sent = {}}, {.act = nullptr, .sent = {}}});

  Expect(rig.SaidTextStartingWith(kChangedStart));
}

void TestAChangedReportShowsTheChangedAlert() {
  DocumentRig rig(Options());

  OpenNotesThen(rig,
                Reported([&] { Report(rig, WatchReport::Kind::kChanged); }));

  Expect(rig.SaidTextStartingWith(kChangedStart));
}

void TestAMovedFileRetitlesTheWindowAndTheRecentEntry() {
  DocumentRig rig(Options());

  OpenNotesThen(
      rig, Reported([&] { Report(rig, WatchReport::Kind::kMoved, kMoved); }));

  Expect(rig.TitleOf(kWindow) == "renamed.txt");
  Expect(rig.recent.held == (Paths{kMoved}));
}

void TestAFileMovedIntoTheTrashActsAsDeleted() {
  DocumentRig rig(Options());

  OpenNotesThen(
      rig, Reported([&] { Report(rig, WatchReport::Kind::kMoved, kInTrash); }));

  Expect(rig.TitleOf(kWindow) == "notes.txt" + kEdited);
  Expect(rig.recent.held.empty());
  Expect(rig.watcher.fake.ended == (std::vector<std::uint64_t>{kDocument}));
}

void TestADeletedFileLeavesTheDocumentEditedAndUnwatched() {
  DocumentRig rig(Options());

  OpenNotesThen(rig,
                Reported([&] { Report(rig, WatchReport::Kind::kDeleted); }));

  Expect(rig.TitleOf(kWindow) == "notes.txt" + kEdited);
  Expect(rig.watcher.fake.ended == (std::vector<std::uint64_t>{kDocument}));
  Expect(rig.recent.held.empty());
}

// R11: the Save window of a deleted document begins in the file's last
// folder when that exists below home, else where the app's window begins.
// The Save window File > Save shows once `path`, opened, is deleted.
ChooserRecord SaveWindowOfDeleted(DocumentRig &rig, const std::string &path) {
  rig.files.contents[path] = "text";
  OpenThen(rig, path,
           ReportedThenSave([&] { Report(rig, WatchReport::Kind::kDeleted); }));
  return LastChooser(rig);
}

void TestASaveOfADeletedFileBeginsInItsLastFolderWhenThereIsOne() {
  DocumentRig rig(Options());
  rig.files.existing.insert("/users/user");

  const ChooserRecord window = SaveWindowOfDeleted(rig, kNotes);

  Expect(window.kind == "save");
  Expect(window.folder == "/users/user");
  Expect(window.name == "notes.txt");
  Expect(rig.files.saved.empty());
}

void TestASaveOfADeletedFileIgnoresALastFolderThatIsGone() {
  DocumentRig rig(Options());

  const ChooserRecord window = SaveWindowOfDeleted(rig, kNotes);

  Expect(window.kind == "save");
  Expect(window.folder.empty());
}

void TestASaveOfADeletedFileIgnoresALastFolderInTheTrash() {
  DocumentRig rig(Options());
  rig.files.existing.insert("/users/user/library/trash");

  const ChooserRecord window = SaveWindowOfDeleted(rig, kTrashed);

  Expect(window.kind == "save");
  Expect(window.folder.empty());
}

// R10: the file's path is asked before the save, and the save writes there.
void TestSaveWritesToTheFilesCurrentPathAfterARename() {
  DocumentRig rig(Options());

  OpenNotesThen(rig, EditedThenSave(rig, [&] {
                  rig.watcher.fake.paths[kDocument] = kMoved;
                }));

  Expect(rig.files.saved.size() == 1);
  Expect(rig.files.saved.size() == 1 && rig.files.saved.front().path == kMoved);
  Expect(rig.TitleOf(kWindow) == "renamed.txt");
}

void TestSaveWritesToTheFilesCurrentPathAfterAFolderRename() {
  DocumentRig rig(Options());

  OpenNotesThen(rig, EditedThenSave(rig, [&] {
                  rig.watcher.fake.paths[kDocument] = kFolderMoved;
                }));

  Expect(rig.files.saved.size() == 1);
  Expect(rig.files.saved.size() == 1 &&
         rig.files.saved.front().path == kFolderMoved);
}

// R10, R13: a file whose folder was trashed is never written into the Trash:
// the Save window shows, and the recent entry goes.
void TestSaveOfAFileWhoseFolderWasTrashedAsksWhere() {
  DocumentRig rig(Options());

  OpenNotesThen(rig, EditedThenSave(rig, [&] {
                  rig.watcher.fake.paths[kDocument] = kInTrash;
                }));

  Expect(rig.files.saved.empty());
  Expect(LastChooser(rig).kind == "save");
  Expect(rig.recent.held.empty());
}

// R12: a save of the document's own file is followed by its watch.
void TestTheWatchFollowsTheFileASaveWrote() {
  DocumentRig rig(Options());

  OpenNotesThen(rig, EditedThenSave(rig));

  Expect(rig.watcher.fake.followed == (std::vector<std::uint64_t>{kDocument}));
}

// R20: a file first saved by Save As is watched from then on.
void TestAFileSavedForTheFirstTimeIsWatchedAndRecent() {
  DocumentRig rig(Options());
  rig.choosers.shown = [](FakeChooser &chooser) {
    chooser.Later(
        [&chooser] { chooser.UserSaves("/users/user", "fresh.txt"); });
  };
  Expect(rig.controller.Start().has_value());

  Expect(
      rig.Turns({{.act = [&] { rig.log.alive.at(0)->Edit(true); }, .sent = {}},
                 {.act = nullptr, .sent = {app::Picked{kSave}}},
                 {.act = nullptr, .sent = {}},
                 {.act = nullptr, .sent = {}},
                 {.act = nullptr, .sent = {}}}) == 1);

  Expect(rig.watcher.fake.watched.size() == 1);
  Expect(rig.watcher.fake.watched.contains(1));
  Expect(rig.recent.held == (Paths{"/users/user/fresh.txt"}));
}

// R10, R26: where each tracked document's file is comes before the recent
// documents are written.
void TestAFolderRenameIsFollowedInTheRecentListAnOpenWrites() {
  DocumentRig rig(Options());

  OpenNotesThen(
      rig, {{.act = [&] { rig.watcher.fake.paths[kDocument] = kFolderMoved; },
             .sent = {app::Open{kOther}}},
            {.act = nullptr, .sent = {}}});

  Expect(rig.recent.held == (Paths{kOther, kFolderMoved}));
}

// R26: the list is written only when it differs from what was written.
void TestAnUnchangedListIsNotWrittenAgain() {
  DocumentRig rig(Options());

  OpenNotesThen(rig, EditedThenSave(rig));

  Expect(rig.files.saved.size() == 1);
  Expect(rig.recent.stores == 1);
}

// R26: a failed write shows nothing, and is tried again with the next change.
void TestAListThatCantBeWrittenIsWrittenWithTheNextChange() {
  DocumentRig rig(Options());
  rig.recent.fail = true;

  OpenNotesThen(rig, {{.act = [&] { rig.recent.fail = false; },
                       .sent = {app::Open{kOther}}},
                      {.act = nullptr, .sent = {}}});

  Expect(rig.recent.held == (Paths{kOther, kNotes}));
}

// R24, R26: what the list holds that names nothing is dropped as the app
// starts, and the list written.
void TestTheListIsLoadedLessWhatNamesNothing() {
  DocumentRig rig(Options());
  rig.recent.held = {kNotes, "/users/user/gone.txt", kOther};
  rig.files.existing.insert(kNotes);
  rig.files.existing.insert(kOther);

  Expect(rig.controller.Start().has_value());
  Expect(rig.harness.Run() == 1);

  Expect(rig.recent.held == (Paths{kNotes, kOther}));
}

void TestAListThatKeepsEveryEntryIsNotWrittenAtStart() {
  DocumentRig rig(Options());
  rig.recent.held = {kNotes};
  rig.files.existing.insert(kNotes);

  Expect(rig.controller.Start().has_value());
  Expect(rig.harness.Run() == 1);

  Expect(rig.recent.stores == 0);
}

// Q1: over the system's own watcher, which the controller opens when it is
// given none, what another process does to a file shows in the document while
// the loop is idle.
void OpenARealFileThen(DocumentRig &rig, const std::string &path,
                       std::function<void()> other_process) {
  struct stat info {};
  Expect(::stat(path.c_str(), &info) == 0);
  rig.files.contents[path] = "hello";
  rig.files.existing.insert(path);
  rig.files.identities[path] =
      FileId{.device = info.st_dev, .inode = info.st_ino};
  Expect(rig.controller.Start().has_value());
  Expect(rig.Turns({{.act = nullptr, .sent = {app::Open{path}}},
                    {.act = nullptr, .sent = {}},
                    {.act = std::move(other_process), .sent = {}},
                    {.act = nullptr, .sent = {}},
                    {.act = nullptr, .sent = {}},
                    {.act = nullptr, .sent = {}}}) == 1);
}

// Opens the scratch tree's `a.txt` over the controller's own watcher, and
// has another process do `other_process` to it.
void OpenTreeFileThen(DocumentRig &rig, const ScratchTree &tree,
                      const std::function<void(const std::string &)> &other) {
  tree.File("a.txt");
  const std::string path = tree.Root() + "/a.txt";
  OpenARealFileThen(rig, path, [&] { other(path); });
}

void TestARenameByAnotherProcessRetitlesTheWindow(const ScratchTree &tree) {
  DocumentRig rig(Options(), true);

  OpenTreeFileThen(rig, tree, [&](const std::string &path) {
    std::filesystem::rename(path, tree.Root() + "/b.txt");
  });

  Expect(rig.TitleOf(kWindow) == "b.txt");
}

void TestARemovalByAnotherProcessLeavesTheDocumentEdited(
    const ScratchTree &tree) {
  DocumentRig rig(Options(), true);

  OpenTreeFileThen(rig, tree, [](const std::string &path) {
    std::filesystem::remove(path);
  });

  Expect(rig.TitleOf(kWindow) == "a.txt" + kEdited);
}

void TestAWriteByAnotherProcessShowsTheChangedAlert(const ScratchTree &tree) {
  DocumentRig rig(Options(), true);

  OpenTreeFileThen(rig, tree, [](const std::string &path) {
    std::ofstream(path) << "changed";
  });

  Expect(
      rig.SaidTextStartingWith("\xE2\x80\x9C"
                               "a.txt\xE2\x80\x9D was modified"));
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main(int argc, char **argv) {
  TestAnOpenedFileIsWatchedUnderItsIdentity();
  TestAnOpenedFileJoinsTheRecentDocuments();
  TestAnUntitledDocumentIsNotWatchedNorRecent();
  TestAFileThatCantBeWatchedLeavesTheDocumentUntracked();
  TestAWatchThatFindsAnotherFileActsAsChanged();
  TestAChangedReportShowsTheChangedAlert();
  TestAMovedFileRetitlesTheWindowAndTheRecentEntry();
  TestAFileMovedIntoTheTrashActsAsDeleted();
  TestADeletedFileLeavesTheDocumentEditedAndUnwatched();
  TestASaveOfADeletedFileBeginsInItsLastFolderWhenThereIsOne();
  TestASaveOfADeletedFileIgnoresALastFolderThatIsGone();
  TestASaveOfADeletedFileIgnoresALastFolderInTheTrash();
  TestSaveWritesToTheFilesCurrentPathAfterARename();
  TestSaveWritesToTheFilesCurrentPathAfterAFolderRename();
  TestSaveOfAFileWhoseFolderWasTrashedAsksWhere();
  TestTheWatchFollowsTheFileASaveWrote();
  TestAFileSavedForTheFirstTimeIsWatchedAndRecent();
  TestAFolderRenameIsFollowedInTheRecentListAnOpenWrites();
  TestAnUnchangedListIsNotWrittenAgain();
  TestAListThatCantBeWrittenIsWrittenWithTheNextChange();
  TestTheListIsLoadedLessWhatNamesNothing();
  TestAListThatKeepsEveryEntryIsNotWrittenAtStart();
  RunTreeCases(argc, argv,
               {TestARenameByAnotherProcessRetitlesTheWindow,
                TestARemovalByAnotherProcessLeavesTheDocumentEdited,
                TestAWriteByAnotherProcessShowsTheChangedAlert});
  return check_status();
}
