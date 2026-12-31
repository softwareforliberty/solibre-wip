// Covers: files-app R7, R8, R9, R10, R13; files-whole-filesystem R15, R16
//
// Move to Trash, Put Back and Empty Trash: the folders and the record the Trash
// is made of, a name that is taken there, each refusal and failure, and the
// undo of a Move to Trash.
// jscpd:ignore-start (a file names the headers it uses, as the include check
// asks)
#include <cerrno>
#include <cstddef>
#include <string>
#include <vector>

#include <solibre/file-operations/failure.h>
#include <solibre/file-operations/operations.h>
#include <solibre/file-operations/ports.h>
#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../support/world.h"
// jscpd:ignore-end

// The limits are the spec's own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::fileoperations::Failure;
using solibre::fileoperations::Kind;
using solibre::fileoperations::Outcome;
using solibre::fileoperations::Reason;
using solibre::fileoperations::fakes::kHome;
using solibre::fileoperations::fakes::kItems;
using solibre::fileoperations::fakes::kRecords;
using solibre::fileoperations::fakes::kTrashFolder;
using solibre::fileoperations::fakes::World;
using solibre::testing::Expect;

using Strings = std::vector<std::string>;

Failure Refused(Reason reason, const std::string &name, int error = 0,
                std::size_t count = 0) {
  return {.reason = reason, .name = name, .error = error, .count = count};
}

// A document in the home folder, which the test then trashes.
std::string Document(World &world, const std::string &name) {
  const std::string path = World::InHome(name);
  world.files.Add(path, Kind::kDocument);
  return path;
}

void TestMoveToTrashMovesTheEntryIntoTheTrashAndWritesItsRecord() {
  World world;
  world.clock.utc = 1000;
  const std::string path = Document(world, "a.txt");

  const Outcome outcome = world.operations.MoveToTrash(path);

  Expect(!outcome.failure);
  Expect(!world.files.Has(path));
  Expect(world.files.Has(kItems + "/a.txt"));
  Expect(world.records.origins.at("a.txt") == path);
  Expect(world.records.time == 1000);
  Expect(outcome.changed == Strings{kHome, kItems});
  Expect(!outcome.select);
  Expect(!outcome.trashed_folder);
  Expect(world.undo.Title() == "Undo Move to Trash");
}

void TestTheTrashsFoldersAreMadePrivateAndOnlyOnce() {
  World world;
  static_cast<void>(world.operations.MoveToTrash(Document(world, "a")));
  Expect(world.files.nodes.at(kTrashFolder).mode == 0700U);
  Expect(world.files.nodes.at(kItems).mode == 0700U);
  Expect(world.files.Has(kRecords));

  const Outcome outcome = world.operations.MoveToTrash(Document(world, "b"));

  Expect(!outcome.failure);
  Expect(world.files.Has(kItems + "/b"));
}

void TestAFolderMovedToTheTrashIsGivenForItsFollowers() {
  World world;
  const std::string path = World::InHome("folder");
  world.files.Add(path, Kind::kFolder);
  world.files.Add(path + "/inside", Kind::kDocument);

  const Outcome outcome = world.operations.MoveToTrash(path);

  Expect(outcome.trashed_folder == path);
  Expect(world.files.Has(kItems + "/folder/inside"));
}

void TestANameTakenInTheTrashGetsANumber() {
  World world;
  static_cast<void>(world.operations.MoveToTrash(Document(world, "a.txt")));
  const std::string path = Document(world, "a.txt");

  static_cast<void>(world.operations.MoveToTrash(path));

  Expect(world.files.Has(kItems + "/a 2.txt"));
  Expect(world.records.origins.at("a 2.txt") == path);
}

void TestANameWhoseRecordIsLeftBehindIsTakenToo() {
  World world;
  world.records.unreadable.insert("a.txt");

  static_cast<void>(world.operations.MoveToTrash(Document(world, "a.txt")));

  Expect(world.files.Has(kItems + "/a 2.txt"));
  Expect(world.records.origins.contains("a 2.txt"));
}

void TestALongNameIsCutForTheTrash() {
  World world;
  const std::string name(255, 'x');

  static_cast<void>(world.operations.MoveToTrash(Document(world, name)));

  Expect(world.files.Has(kItems + "/" + std::string(251, 'x')));
}

void TestAPathThatIsNotUtf8GetsNoRecord() {
  World world;
  const std::string path = Document(world, "bad\xff");

  const Outcome outcome = world.operations.MoveToTrash(path);

  Expect(!outcome.failure);
  Expect(world.files.Has(kItems + "/bad\xff"));
  Expect(world.records.origins.empty());
}

void TestAFailedMoveRemovesTheRecordAndMovesNothing() {
  World world;
  const std::string path = Document(world, "a.txt");
  world.files.failing["Move"] = EXDEV;

  const Outcome outcome = world.operations.MoveToTrash(path);

  Expect(outcome.failure == Refused(Reason::kMoveToTrash, "a.txt", EXDEV));
  Expect(world.files.Has(path));
  Expect(world.records.origins.empty());
  Expect(outcome.changed.empty());
  Expect(!world.undo.CanUndo());
}

void TestAFailedRecordMovesNothing() {
  World world;
  const std::string path = Document(world, "a.txt");
  world.records.failing_write = ENOSPC;

  const Outcome outcome = world.operations.MoveToTrash(path);

  Expect(outcome.failure == Refused(Reason::kMoveToTrash, "a.txt", ENOSPC));
  Expect(world.files.Has(path));
  Expect(!world.files.Has(kItems + "/a.txt"));
}

void TestAFailureToMakeTheTrashMovesNothing() {
  World world;
  const std::string path = Document(world, "a.txt");
  world.files.failing["MakeFolder"] = EACCES;

  const Outcome outcome = world.operations.MoveToTrash(path);

  Expect(outcome.failure == Refused(Reason::kMoveToTrash, "a.txt", EACCES));
  Expect(world.files.Has(path));
}

void TestAnEntryThatIsGoneCannotBeTrashed() {
  World world;

  const Outcome outcome =
      world.operations.MoveToTrash(World::InHome("gone.txt"));

  Expect(outcome.failure == Refused(Reason::kMoveToTrash, "gone.txt", ENOENT));
}

void TestAProtectedEntryOrOneInTheTrashIsNotMoved() {
  World world;
  world.files.AddFolders(kItems);
  world.files.Add(kItems + "/a", Kind::kDocument);

  for (const std::string &path :
       {World::InHome("desktop"), World::InHome("library"), kTrashFolder,
        kItems + "/a"}) {
    const Outcome outcome = world.operations.MoveToTrash(path);
    Expect(outcome.failure.has_value());
    Expect(world.files.Has(path));
  }
  Expect(!world.undo.CanUndo());
}

void TestPutBackMovesTheEntryToItsRecordsPathAndDeletesTheRecord() {
  World world;
  const std::string path = Document(world, "a.txt");
  static_cast<void>(world.operations.MoveToTrash(path));

  const Outcome outcome = world.operations.PutBack("a.txt");

  Expect(!outcome.failure);
  Expect(world.files.Has(path));
  Expect(!world.files.Has(kItems + "/a.txt"));
  Expect(world.records.origins.empty());
  Expect(outcome.changed == Strings{kHome, kItems});
  Expect(outcome.select == "a.txt");
}

// A document outside the home folder, which the test then trashes.
const std::string kDataDocument = "/data/x";

void AddDocumentInData(World &world) {
  world.files.AddFolders("/data");
  world.files.Add(kDataDocument, Kind::kDocument);
}

// Covers: files-whole-filesystem R16
void TestAnEntryOutsideTheHomeFolderIsTrashedAndPutBack() {
  World world;
  AddDocumentInData(world);
  const std::string &path = kDataDocument;

  const Outcome trashed = world.operations.MoveToTrash(path);

  Expect(!trashed.failure);
  Expect(!world.files.Has(path));
  Expect(world.files.Has(kItems + "/x"));
  Expect(world.records.origins.at("x") == path);
  Expect(trashed.changed == Strings{"/data", kItems});

  const Outcome put_back = world.operations.PutBack("x");

  Expect(!put_back.failure);
  Expect(world.files.Has(path));
  Expect(world.records.origins.empty());
}

// Covers: files-whole-filesystem R16
void TestMoveToTrashOutsideTheHomeFolderIsUndone() {
  World world;
  AddDocumentInData(world);
  static_cast<void>(world.operations.MoveToTrash(kDataDocument));

  const Outcome outcome = world.undo.Undo();

  Expect(!outcome.failure);
  Expect(world.files.Has(kDataDocument));
  Expect(!world.undo.CanUndo());
}

// Covers: files-whole-filesystem R15
void TestAMoveToTrashAcrossFilesystemsFailsAndLeavesNoRecord() {
  World world;
  AddDocumentInData(world);
  world.files.failing["Move"] = EXDEV;

  const Outcome outcome = world.operations.MoveToTrash(kDataDocument);

  Expect(outcome.failure == Refused(Reason::kMoveToTrash, "x", EXDEV));
  Expect(world.files.Has(kDataDocument));
  Expect(world.records.origins.empty());
}

void TestPutBackRefusesWhenItsFolderIsGone() {
  World world;
  world.files.Add(World::InHome("folder"), Kind::kFolder);
  const std::string path = World::InHome("folder/a.txt");
  world.files.Add(path, Kind::kDocument);
  static_cast<void>(world.operations.MoveToTrash(path));
  world.files.nodes.erase(World::InHome("folder"));

  const Outcome outcome = world.operations.PutBack("a.txt");

  Expect(outcome.failure == Refused(Reason::kPutBackNoFolder, "a.txt"));
  Expect(world.files.Has(kItems + "/a.txt"));
  Expect(world.records.origins.contains("a.txt"));
}

void TestPutBackRefusesWhenItsNameIsTaken() {
  World world;
  const std::string path = Document(world, "a.txt");
  static_cast<void>(world.operations.MoveToTrash(path));
  world.files.Add(path, Kind::kDocument);

  const Outcome outcome = world.operations.PutBack("a.txt");

  Expect(outcome.failure == Refused(Reason::kPutBackTaken, "a.txt"));
  Expect(world.files.Has(kItems + "/a.txt"));
}

void TestPutBackRefusesAnEntryWithNoUsableRecord() {
  World world;
  world.files.AddFolders(kItems);
  world.files.Add(kItems + "/a", Kind::kDocument);
  world.files.Add(kItems + "/b", Kind::kDocument);
  world.records.origins["b"] = kItems + "/x";

  Expect(world.operations.PutBack("a").failure ==
         Refused(Reason::kPutBack, "a", ENOENT));
  Expect(world.operations.PutBack("b").failure ==
         Refused(Reason::kPutBack, "b", ENOENT));
}

void TestPutBackThatFailsKeepsTheRecord() {
  World world;
  const std::string path = Document(world, "a.txt");
  static_cast<void>(world.operations.MoveToTrash(path));
  world.files.failing["Move"] = EACCES;

  const Outcome outcome = world.operations.PutBack("a.txt");

  Expect(outcome.failure == Refused(Reason::kPutBack, "a.txt", EACCES));
  Expect(world.records.origins.contains("a.txt"));
}

void TestCanPutBackNeedsAValidRecord() {
  World world;
  world.records.origins["good"] = World::InHome("good");
  world.records.origins["bad"] = kItems + "/x";
  world.records.unreadable.insert("unreadable");

  Expect(world.operations.CanPutBack("good"));
  Expect(!world.operations.CanPutBack("bad"));
  Expect(!world.operations.CanPutBack("unreadable"));
  Expect(!world.operations.CanPutBack("none"));
}

void TestTheTrashHoldsWhileItHasAnEntry() {
  World world;
  Expect(!world.operations.TrashHolds());
  world.files.AddFolders(kItems);
  Expect(!world.operations.TrashHolds());
  world.files.Add(kItems + "/a", Kind::kDocument);

  Expect(world.operations.TrashHolds());
}

void TestEmptyTrashDeletesEveryEntryAndItsRecord() {
  World world;
  static_cast<void>(world.operations.MoveToTrash(Document(world, "a")));
  static_cast<void>(world.operations.MoveToTrash(Document(world, "b")));
  world.records.origins["orphan"] = World::InHome("orphan");

  const Outcome outcome = world.operations.EmptyTrash();

  Expect(!outcome.failure);
  Expect(world.files.Below(kItems).empty());
  Expect(world.records.origins.size() == 1);
  Expect(world.records.origins.contains("orphan"));
  Expect(outcome.changed == Strings{kItems});
}

void TestEmptyTrashKeepsTheEntryItCannotDeleteAndItsRecord() {
  World world;
  static_cast<void>(world.operations.MoveToTrash(Document(world, "a")));
  static_cast<void>(world.operations.MoveToTrash(Document(world, "b")));
  world.files.failing["RemoveTree:a"] = EACCES;

  const Outcome outcome = world.operations.EmptyTrash();

  Expect(outcome.failure == Refused(Reason::kEmptyTrash, "", 0, 1));
  Expect(world.files.Has(kItems + "/a"));
  Expect(!world.files.Has(kItems + "/b"));
  Expect(world.records.origins.contains("a"));
  Expect(!world.records.origins.contains("b"));
  Expect(outcome.changed == Strings{kItems});
}

void TestEmptyTrashOfATrashThatIsNotThereIsAnEmptyOne() {
  World world;

  const Outcome outcome = world.operations.EmptyTrash();

  Expect(!outcome.failure);
}

void TestEmptyTrashThatCannotReadTheTrashCountsOneFailure() {
  World world;
  world.files.AddFolders(kItems);
  world.files.failing["Names"] = EACCES;

  const Outcome outcome = world.operations.EmptyTrash();

  Expect(outcome.failure == Refused(Reason::kEmptyTrash, "", 0, 1));
}

// Covers: files-app R8: the user's `library` folder may not exist when the
// first entry is moved to the Trash, and Files makes it with the Trash.
void TestMoveToTrashMakesTheLibraryFolderWhenItIsMissing() {
  World world;
  world.files.nodes.erase(solibre::fileoperations::fakes::kLibrary);
  const std::string path = Document(world, "a.txt");

  const Outcome outcome = world.operations.MoveToTrash(path);

  Expect(!outcome.failure);
  Expect(world.files.Has(kItems + "/a.txt"));
}

void TestMoveToTrashIsUndoneByPuttingTheEntryBack() {
  World world;
  const std::string path = Document(world, "a.txt");
  static_cast<void>(world.operations.MoveToTrash(path));

  const Outcome outcome = world.undo.Undo();

  Expect(!outcome.failure);
  Expect(world.files.Has(path));
  Expect(outcome.changed == Strings{kHome, kItems});
  Expect(outcome.select == "a.txt");
  Expect(!world.undo.CanUndo());
}

// jscpd:ignore-start (a case set up as the one it follows)
void TestUndoOfMoveToTrashFollowsAPutBackRefusal() {
  World world;
  const std::string path = Document(world, "a.txt");
  static_cast<void>(world.operations.MoveToTrash(path));
  world.files.Add(path, Kind::kDocument);

  const Outcome outcome = world.undo.Undo();

  Expect(outcome.failure == Refused(Reason::kPutBackTaken, "a.txt"));
  Expect(!world.undo.CanUndo());
}
// jscpd:ignore-end

void TestUndoOfMoveToTrashRefusesAnEntryThatIsAnotherNow() {
  World world;
  static_cast<void>(world.operations.MoveToTrash(Document(world, "a.txt")));
  world.files.Add(kItems + "/a.txt", Kind::kDocument);

  const Outcome outcome = world.undo.Undo();

  Expect(outcome.failure == Refused(Reason::kUndoChanged, "a.txt"));
  Expect(outcome.changed == Strings{kItems});
  Expect(world.files.Has(kItems + "/a.txt"));
}

void TestUndoOfMoveToTrashRefusesAfterTheTrashIsEmptied() {
  World world;
  static_cast<void>(world.operations.MoveToTrash(Document(world, "a.txt")));
  static_cast<void>(world.operations.EmptyTrash());

  const Outcome outcome = world.undo.Undo();

  Expect(outcome.failure == Refused(Reason::kUndoChanged, "a.txt"));
  Expect(outcome.changed == Strings{kItems});
  Expect(!world.undo.CanUndo());
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestMoveToTrashMovesTheEntryIntoTheTrashAndWritesItsRecord();
  TestTheTrashsFoldersAreMadePrivateAndOnlyOnce();
  TestAFolderMovedToTheTrashIsGivenForItsFollowers();
  TestANameTakenInTheTrashGetsANumber();
  TestANameWhoseRecordIsLeftBehindIsTakenToo();
  TestALongNameIsCutForTheTrash();
  TestAPathThatIsNotUtf8GetsNoRecord();
  TestAFailedMoveRemovesTheRecordAndMovesNothing();
  TestAFailedRecordMovesNothing();
  TestAFailureToMakeTheTrashMovesNothing();
  TestAnEntryThatIsGoneCannotBeTrashed();
  TestAProtectedEntryOrOneInTheTrashIsNotMoved();
  TestPutBackMovesTheEntryToItsRecordsPathAndDeletesTheRecord();
  TestAnEntryOutsideTheHomeFolderIsTrashedAndPutBack();
  TestMoveToTrashOutsideTheHomeFolderIsUndone();
  TestAMoveToTrashAcrossFilesystemsFailsAndLeavesNoRecord();
  TestPutBackRefusesWhenItsFolderIsGone();
  TestPutBackRefusesWhenItsNameIsTaken();
  TestPutBackRefusesAnEntryWithNoUsableRecord();
  TestPutBackThatFailsKeepsTheRecord();
  TestCanPutBackNeedsAValidRecord();
  TestTheTrashHoldsWhileItHasAnEntry();
  TestEmptyTrashDeletesEveryEntryAndItsRecord();
  TestEmptyTrashKeepsTheEntryItCannotDeleteAndItsRecord();
  TestEmptyTrashOfATrashThatIsNotThereIsAnEmptyOne();
  TestEmptyTrashThatCannotReadTheTrashCountsOneFailure();
  TestMoveToTrashMakesTheLibraryFolderWhenItIsMissing();
  TestMoveToTrashIsUndoneByPuttingTheEntryBack();
  TestUndoOfMoveToTrashFollowsAPutBackRefusal();
  TestUndoOfMoveToTrashRefusesAnEntryThatIsAnotherNow();
  TestUndoOfMoveToTrashRefusesAfterTheTrashIsEmptied();
  return check_status();
}
