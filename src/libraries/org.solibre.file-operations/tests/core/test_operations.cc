// Covers: files-app R3, R5, R6, R12, R13
//
// New Folder and Rename: what each makes, the outcome it gives, how each fails,
// the name's rules, and the one undo step of each and when it refuses.
// jscpd:ignore-start (a file names the headers it uses, as the include check
// asks)
#include <solibre/file-operations/operations.h>

#include <cerrno>
#include <string>
#include <vector>

#include <solibre/file-operations/entry_names.h>
#include <solibre/file-operations/failure.h>
#include <solibre/file-operations/ports.h>
#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../support/fakes.h"
#include "../support/world.h"
// jscpd:ignore-end

// The limits are the spec's own, and a test reads what it has just made.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,bugprone-unchecked-optional-access,readability-magic-numbers)
namespace {

using solibre::fileoperations::Failure;
using solibre::fileoperations::Kind;
using solibre::fileoperations::NameRule;
using solibre::fileoperations::Outcome;
using solibre::fileoperations::Reason;
namespace fakes = solibre::fileoperations::fakes;
using solibre::fileoperations::fakes::kHome;
using solibre::fileoperations::fakes::World;
using solibre::testing::Expect;

using Strings = std::vector<std::string>;

const std::string kUntitled = "untitled folder";

Failure Refused(Reason reason, const std::string &name, int error = 0) {
  return {.reason = reason, .name = name, .error = error};
}

void TestNewFolderMakesTheFolderAndSelectsIt() {
  World world;

  const Outcome outcome = world.operations.NewFolder(kHome);

  Expect(world.files.Has(World::InHome(kUntitled)));
  Expect(outcome.changed == Strings{kHome});
  Expect(outcome.select == kUntitled);
  Expect(!outcome.failure);
  Expect(!outcome.renamed);
  Expect(!outcome.trashed_folder);
}

void TestNewFolderNumbersAFolderThatIsTaken() {
  World world;
  world.files.Add(World::InHome(kUntitled), Kind::kDocument);
  world.files.Add(World::InHome(kUntitled + " 2"), Kind::kFolder);

  const Outcome outcome = world.operations.NewFolder(kHome);

  Expect(outcome.select == kUntitled + " 3");
  Expect(world.files.Has(World::InHome(kUntitled + " 3")));
}

void TestNewFolderMakesAFolderOfTheSharedMode() {
  World world;

  static_cast<void>(world.operations.NewFolder(kHome));

  Expect(world.files.calls.back() == "MakeFolder " + World::InHome(kUntitled));
  Expect(world.files.nodes.at(World::InHome(kUntitled)).mode ==
         fakes::kFolderMode);
}

void TestNewFolderThatFailsGivesItsFailureAndKeepsTheStep() {
  World world;
  world.files.failing["MakeFolder"] = EACCES;

  const Outcome outcome = world.operations.NewFolder(kHome);

  Expect(outcome.failure == Refused(Reason::kMakeFolder, kUntitled, EACCES));
  Expect(outcome.changed.empty());
  Expect(!outcome.select);
  Expect(!world.undo.CanUndo());
}

// Covers: files-app R12: a new folder that can't be described offers no undo,
// not the undo of the operation before.
void TestANewFolderThatCannotBeDescribedOffersNoUndoOfTheOperationBefore() {
  World world;
  Expect(!world.operations.NewFolder(kHome).failure);
  Expect(world.undo.CanUndo());
  world.files.failing["Describe"] = EIO;

  Expect(!world.operations.NewFolder(kHome).failure);

  Expect(!world.undo.CanUndo());
}

void TestWithNoStepTheUndoItemIsPlain() {
  const World world;

  Expect(world.undo.Title() == "Undo");
  Expect(!world.undo.CanUndo());
}

void TestNewFolderIsUndoneByRemovingItWhileEmpty() {
  World world;
  const std::string name = *world.operations.NewFolder(kHome).select;
  Expect(world.undo.Title() == "Undo New Folder");
  Expect(world.undo.CanUndo());

  const Outcome outcome = world.undo.Undo();

  Expect(!outcome.failure);
  Expect(outcome.changed == Strings{kHome});
  Expect(!world.files.Has(World::InHome(name)));
  Expect(world.undo.Title() == "Undo");
}

void TestUndoOfNewFolderRefusesAFolderThatHoldsSomething() {
  World world;
  const std::string name = *world.operations.NewFolder(kHome).select;
  world.files.Add(World::InHome(name) + "/a", Kind::kDocument);

  const Outcome outcome = world.undo.Undo();

  Expect(outcome.failure == Refused(Reason::kUndoChanged, name));
  Expect(outcome.changed == Strings{kHome});
  Expect(world.files.Has(World::InHome(name)));
  Expect(!world.undo.CanUndo());
}

// jscpd:ignore-start (a case set up as the one beside it)
void TestUndoOfNewFolderRefusesAFolderThatIsAnotherNow() {
  World world;
  const std::string name = *world.operations.NewFolder(kHome).select;
  world.files.Add(World::InHome(name), Kind::kFolder);

  const Outcome outcome = world.undo.Undo();

  Expect(outcome.failure == Refused(Reason::kUndoChanged, name));
  Expect(outcome.changed == Strings{kHome});
  Expect(world.files.Has(World::InHome(name)));
  Expect(!world.undo.CanUndo());
}
// jscpd:ignore-end

void TestUndoOfNewFolderRefusesAFolderThatIsGone() {
  World world;
  const std::string name = *world.operations.NewFolder(kHome).select;
  world.files.nodes.erase(World::InHome(name));

  const Outcome outcome = world.undo.Undo();

  Expect(outcome.failure == Refused(Reason::kUndoChanged, name));
  Expect(outcome.changed == Strings{kHome});
}

void TestUndoOfNewFolderRefusesWhenTheRemovalFails() {
  World world;
  const std::string name = *world.operations.NewFolder(kHome).select;
  world.files.failing["RemoveEmptyFolder"] = EBUSY;

  const Outcome outcome = world.undo.Undo();

  Expect(outcome.failure == Refused(Reason::kUndoChanged, name));
  Expect(outcome.changed == Strings{kHome});
  Expect(!world.undo.CanUndo());
}

void TestUndoWithNoStepDoesNothing() {
  World world;

  const Outcome outcome = world.undo.Undo();

  Expect(!outcome.failure);
  Expect(outcome.changed.empty());
  Expect(!outcome.select);
}

void TestCheckNameGivesTheFirstRuleABrokenNameBreaks() {
  World world;
  world.files.Add(World::InHome("taken"), Kind::kDocument);

  Expect(world.operations.CheckName(kHome, "a", "") == NameRule::kEmpty);
  Expect(world.operations.CheckName(kHome, "a", "b/c") == NameRule::kSlash);
  Expect(world.operations.CheckName(kHome, "a", "..") == NameRule::kDot);
  Expect(world.operations.CheckName(kHome, "a", std::string(256, 'x')) ==
         NameRule::kTooLong);
  Expect(world.operations.CheckName(kHome, "a", "taken") == NameRule::kTaken);
  Expect(!world.operations.CheckName(kHome, "a", "free"));
}

void TestCheckNameAcceptsTheEntrysOwnName() {
  World world;
  world.files.Add(World::InHome("a"), Kind::kDocument);

  Expect(!world.operations.CheckName(kHome, "a", "a"));
}

void TestRenameMovesTheEntryAndSelectsIt() {
  World world;
  world.files.Add(World::InHome("a.txt"), Kind::kDocument);

  const Outcome outcome = world.operations.Rename(kHome, "a.txt", "b.txt");

  Expect(!world.files.Has(World::InHome("a.txt")));
  Expect(world.files.Has(World::InHome("b.txt")));
  Expect(outcome.changed == Strings{kHome});
  Expect(outcome.select == "b.txt");
  Expect(!outcome.failure);
  Expect(!outcome.renamed);
  Expect(world.undo.Title() == "Undo Rename");
}

void TestRenamingAFolderGivesItsOldAndNewPaths() {
  World world;
  world.files.Add(World::InHome("old"), Kind::kFolder);

  const Outcome outcome = world.operations.Rename(kHome, "old", "new");

  Expect(outcome.renamed.has_value());
  Expect(outcome.renamed->from == World::InHome("old"));
  Expect(outcome.renamed->to == World::InHome("new"));
}

void TestRenamingToTheOldNameChangesNothing() {
  World world;
  world.files.Add(World::InHome("a"), Kind::kDocument);

  const Outcome outcome = world.operations.Rename(kHome, "a", "a");

  Expect(!outcome.failure);
  Expect(outcome.changed.empty());
  Expect(!outcome.select);
  Expect(!world.undo.CanUndo());
}

void TestRenameNeverReplacesAnEntry() {
  World world;
  world.files.Add(World::InHome("a"), Kind::kDocument);
  world.files.Add(World::InHome("b"), Kind::kDocument);

  const Outcome outcome = world.operations.Rename(kHome, "a", "b");

  Expect(outcome.failure == Refused(Reason::kRename, "a", EEXIST));
  Expect(world.files.Has(World::InHome("a")));
}

void TestRenameThatFailsGivesItsFailureAndKeepsTheStep() {
  World world;
  world.files.Add(World::InHome("a"), Kind::kDocument);
  world.files.failing["Move"] = EACCES;

  const Outcome outcome = world.operations.Rename(kHome, "a", "b");

  Expect(outcome.failure == Refused(Reason::kRename, "a", EACCES));
  Expect(outcome.changed.empty());
  Expect(!world.undo.CanUndo());
}

void TestRenameOfAnEntryThatIsGoneFails() {
  World world;

  const Outcome outcome = world.operations.Rename(kHome, "gone", "b");

  Expect(outcome.failure == Refused(Reason::kRename, "gone", ENOENT));
}

void TestRenameToANameThatBreaksARuleMovesNothing() {
  World world;
  world.files.Add(World::InHome("a"), Kind::kDocument);

  const Outcome outcome = world.operations.Rename(kHome, "a", "x/y");

  Expect(outcome.failure == Refused(Reason::kRename, "a", EINVAL));
  Expect(world.files.Has(World::InHome("a")));
  Expect(world.files.calls.empty());
}

void TestRenameIsUndoneByRenamingBackWhileTheOldNameIsFree() {
  World world;
  world.files.Add(World::InHome("old"), Kind::kFolder);
  static_cast<void>(world.operations.Rename(kHome, "old", "new"));

  const Outcome outcome = world.undo.Undo();

  Expect(!outcome.failure);
  Expect(world.files.Has(World::InHome("old")));
  Expect(!world.files.Has(World::InHome("new")));
  Expect(outcome.changed == Strings{kHome});
  Expect(outcome.select == "old");
  Expect(outcome.renamed.has_value());
  Expect(outcome.renamed->from == World::InHome("new"));
  Expect(outcome.renamed->to == World::InHome("old"));
  Expect(!world.undo.CanUndo());
}

// jscpd:ignore-start (cases that refuse an undo of the same rename)
void TestUndoOfRenameRefusesWhenTheOldNameIsTaken() {
  World world;
  world.files.Add(World::InHome("old"), Kind::kDocument);
  static_cast<void>(world.operations.Rename(kHome, "old", "new"));
  world.files.Add(World::InHome("old"), Kind::kDocument);

  const Outcome outcome = world.undo.Undo();

  Expect(outcome.failure == Refused(Reason::kUndoChanged, "new"));
  Expect(outcome.changed == Strings{kHome});
  Expect(world.files.Has(World::InHome("new")));
  Expect(!world.undo.CanUndo());
}

void TestUndoOfRenameRefusesAnEntryThatIsAnotherNow() {
  World world;
  world.files.Add(World::InHome("old"), Kind::kDocument);
  static_cast<void>(world.operations.Rename(kHome, "old", "new"));
  world.files.Add(World::InHome("new"), Kind::kDocument);

  const Outcome outcome = world.undo.Undo();

  Expect(outcome.failure == Refused(Reason::kUndoChanged, "new"));
  Expect(outcome.changed == Strings{kHome});
  Expect(!world.files.Has(World::InHome("old")));
}
// jscpd:ignore-end

void TestUndoOfRenameRefusesWhenTheMoveFails() {
  World world;
  world.files.Add(World::InHome("old"), Kind::kDocument);
  static_cast<void>(world.operations.Rename(kHome, "old", "new"));
  world.files.failing["Move"] = EACCES;

  const Outcome outcome = world.undo.Undo();

  Expect(outcome.failure == Refused(Reason::kUndoChanged, "new"));
  Expect(outcome.changed == Strings{kHome});
  Expect(!world.undo.CanUndo());
}

void TestTheLastOperationIsTheOneThatIsUndone() {
  World world;
  world.files.Add(World::InHome("a"), Kind::kDocument);
  static_cast<void>(world.operations.NewFolder(kHome));
  Expect(world.undo.Title() == "Undo New Folder");

  static_cast<void>(world.operations.Rename(kHome, "a", "b"));

  Expect(world.undo.Title() == "Undo Rename");
  static_cast<void>(world.undo.Undo());
  Expect(world.files.Has(World::InHome("a")));
  Expect(world.files.Has(World::InHome(kUntitled)));
  Expect(!world.undo.CanUndo());
}

void TestDisplayNamesInFailuresAreCutAndPrintable() {
  World world;
  const std::string bad =
      "bad\xff"
      "name";
  world.files.Add(World::InHome(bad), Kind::kDocument);

  const Outcome outcome = world.operations.Rename(kHome, bad, "x/y");

  Expect(outcome.failure == Refused(Reason::kRename,
                                    "bad\xef\xbf\xbd"
                                    "name",
                                    EINVAL));
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,bugprone-unchecked-optional-access,readability-magic-numbers)

int main() {
  TestNewFolderMakesTheFolderAndSelectsIt();
  TestNewFolderNumbersAFolderThatIsTaken();
  TestNewFolderMakesAFolderOfTheSharedMode();
  TestNewFolderThatFailsGivesItsFailureAndKeepsTheStep();
  TestANewFolderThatCannotBeDescribedOffersNoUndoOfTheOperationBefore();
  TestWithNoStepTheUndoItemIsPlain();
  TestNewFolderIsUndoneByRemovingItWhileEmpty();
  TestUndoOfNewFolderRefusesAFolderThatHoldsSomething();
  TestUndoOfNewFolderRefusesAFolderThatIsAnotherNow();
  TestUndoOfNewFolderRefusesAFolderThatIsGone();
  TestUndoOfNewFolderRefusesWhenTheRemovalFails();
  TestUndoWithNoStepDoesNothing();
  TestCheckNameGivesTheFirstRuleABrokenNameBreaks();
  TestCheckNameAcceptsTheEntrysOwnName();
  TestRenameMovesTheEntryAndSelectsIt();
  TestRenamingAFolderGivesItsOldAndNewPaths();
  TestRenamingToTheOldNameChangesNothing();
  TestRenameNeverReplacesAnEntry();
  TestRenameThatFailsGivesItsFailureAndKeepsTheStep();
  TestRenameOfAnEntryThatIsGoneFails();
  TestRenameToANameThatBreaksARuleMovesNothing();
  TestRenameIsUndoneByRenamingBackWhileTheOldNameIsFree();
  TestUndoOfRenameRefusesWhenTheOldNameIsTaken();
  TestUndoOfRenameRefusesAnEntryThatIsAnotherNow();
  TestUndoOfRenameRefusesWhenTheMoveFails();
  TestTheLastOperationIsTheOneThatIsUndone();
  TestDisplayNamesInFailuresAreCutAndPrintable();
  return check_status();
}
