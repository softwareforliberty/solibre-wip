// Covers: files-app R11, R13
//
// Duplicate: the copy's name, what it copies, the limits and the kinds it
// refuses, how it fails, and its undo, which moves the copy to the Trash.
#include <cerrno>
#include <string>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "browse/core/files_ports.h"
#include "core/failure.h"
#include "core/operations.h"
#include "world.h"

// The limits are the spec's own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

// jscpd:ignore-start (the usings and the refusal of a test of the operations)
using solibre::files::Failure;
using solibre::files::Kind;
using solibre::files::Outcome;
using solibre::files::Reason;
using solibre::files::fakes::kHome;
using solibre::files::fakes::kItems;
using solibre::files::fakes::kTrashFolder;
using solibre::files::fakes::World;
using solibre::testing::Expect;

using Strings = std::vector<std::string>;

Failure Refused(Reason reason, const std::string &name, int error = 0) {
  return {.reason = reason, .name = name, .error = error};
}
// jscpd:ignore-end

void TestDuplicateCopiesADocumentAsItsNameWithCopyAdded() {
  World world;
  const std::string path = World::InHome("notes.txt");
  world.files.Add(path, Kind::kDocument, 10);

  const Outcome outcome = world.operations.Duplicate(path);

  Expect(!outcome.failure);
  Expect(world.files.Has(World::InHome("notes copy.txt")));
  Expect(world.files.Has(path));
  Expect(outcome.changed == Strings{kHome});
  Expect(outcome.select == "notes copy.txt");
  Expect(world.operations.UndoTitle() == "Undo Duplicate");
}

void TestADuplicateOfADuplicateIsNumbered() {
  World world;
  const std::string path = World::InHome("notes.txt");
  world.files.Add(path, Kind::kDocument);
  world.files.Add(World::InHome("notes copy.txt"), Kind::kDocument);

  const Outcome outcome = world.operations.Duplicate(path);

  Expect(outcome.select == "notes copy 2.txt");
}

void TestDuplicateCopiesAFolderWithItsContents() {
  World world;
  world.files.Add(World::InHome("Photos"), Kind::kFolder);
  world.files.Add(World::InHome("Photos/a.png"), Kind::kDocument, 5);

  const Outcome outcome = world.operations.Duplicate(World::InHome("Photos"));

  Expect(outcome.select == "Photos copy");
  Expect(world.files.Has(World::InHome("Photos copy/a.png")));
}

void TestDuplicateCopiesALinkAsALink() {
  World world;
  world.files.Add(World::InHome("link"), Kind::kLink);

  const Outcome outcome = world.operations.Duplicate(World::InHome("link"));

  Expect(!outcome.failure);
  Expect(world.files.nodes.at(World::InHome("link copy")).kind == Kind::kLink);
}

void TestDuplicateRefusesAnEntryOfAnotherKind() {
  World world;
  world.files.Add(World::InHome("pipe"), Kind::kOther);

  const Outcome outcome = world.operations.Duplicate(World::InHome("pipe"));

  Expect(outcome.failure == Refused(Reason::kSpecialFile, "pipe"));
  Expect(!world.files.Has(World::InHome("pipe copy")));
  Expect(!world.operations.CanUndo());
}

void TestDuplicateRefusesAFolderHoldingASpecialFile() {
  World world;
  world.files.Add(World::InHome("folder"), Kind::kFolder);
  world.files.Add(World::InHome("folder/pipe"), Kind::kOther);

  const Outcome outcome = world.operations.Duplicate(World::InHome("folder"));

  Expect(outcome.failure == Refused(Reason::kSpecialFile, "folder"));
  Expect(!world.files.Has(World::InHome("folder copy")));
}

void TestDuplicateRefusesMoreThan1000Entries() {
  World world;
  world.files.Add(World::InHome("big"), Kind::kFolder);
  for (int each = 0; each < 1000; ++each) {
    world.files.Add(World::InHome("big/" + std::to_string(each)),
                    Kind::kDocument);
  }

  const Outcome outcome = world.operations.Duplicate(World::InHome("big"));

  Expect(outcome.failure == Refused(Reason::kTooBig, "big"));
  Expect(!world.files.Has(World::InHome("big copy")));
}

// jscpd:ignore-start (a boundary case set up as the one beside it)
void TestDuplicateCopiesExactly1000Entries() {
  World world;
  world.files.Add(World::InHome("big"), Kind::kFolder);
  for (int each = 0; each < 999; ++each) {
    world.files.Add(World::InHome("big/" + std::to_string(each)),
                    Kind::kDocument);
  }

  const Outcome outcome = world.operations.Duplicate(World::InHome("big"));

  Expect(!outcome.failure);
}
// jscpd:ignore-end

void TestDuplicateRefusesOver64MegabytesOfDocuments() {
  World world;
  world.files.Add(World::InHome("a"), Kind::kDocument, 64'000'001);
  world.files.Add(World::InHome("b"), Kind::kDocument, 64'000'000);

  Expect(world.operations.Duplicate(World::InHome("a")).failure ==
         Refused(Reason::kTooBig, "a"));
  Expect(!world.operations.Duplicate(World::InHome("b")).failure);
}

void TestDuplicateThatFailsLeavesNothingAndKeepsTheStep() {
  World world;
  world.files.Add(World::InHome("a"), Kind::kDocument);
  world.files.failing["Copy"] = ENOSPC;

  const Outcome outcome = world.operations.Duplicate(World::InHome("a"));

  Expect(outcome.failure == Refused(Reason::kDuplicate, "a", ENOSPC));
  Expect(outcome.changed.empty());
  Expect(!world.operations.CanUndo());
}

// Covers: files-app R12: a copy that can't be described offers no undo, not
// the undo of the operation before.
void TestADuplicateThatCannotBeDescribedOffersNoUndoOfTheOperationBefore() {
  World world;
  world.files.Add(World::InHome("a"), Kind::kDocument);
  Expect(!world.operations.NewFolder(kHome).failure);
  Expect(world.operations.CanUndo());
  // The source is described once, then the copy.
  world.files.passes["Describe"] = 1;
  world.files.failing["Describe"] = EIO;

  Expect(!world.operations.Duplicate(World::InHome("a")).failure);

  Expect(!world.operations.CanUndo());
}

void TestDuplicateThatCannotReadTheEntryFails() {
  World world;
  world.files.Add(World::InHome("a"), Kind::kDocument);
  world.files.failing["Survey"] = EACCES;
  world.files.Add(World::InHome("b"), Kind::kDocument);

  Expect(world.operations.Duplicate(World::InHome("a")).failure ==
         Refused(Reason::kDuplicate, "a", EACCES));
  Expect(world.operations.Duplicate(World::InHome("gone")).failure ==
         Refused(Reason::kDuplicate, "gone", ENOENT));
}

void TestDuplicateLeavesAnEntryOfTheTrashAlone() {
  World world;
  world.files.AddFolders(kItems);
  world.files.Add(kItems + "/a", Kind::kDocument);

  const Outcome outcome = world.operations.Duplicate(kItems + "/a");

  Expect(outcome.failure == Refused(Reason::kDuplicate, "a", EPERM));
  Expect(world.files.Below(kItems).size() == 1);
}

void TestDuplicateIsUndoneByMovingTheCopyToTheTrash() {
  World world;
  const std::string path = World::InHome("a.txt");
  world.files.Add(path, Kind::kDocument);
  static_cast<void>(world.operations.Duplicate(path));

  const Outcome outcome = world.operations.Undo();

  Expect(!outcome.failure);
  Expect(!world.files.Has(World::InHome("a copy.txt")));
  Expect(world.files.Has(kItems + "/a copy.txt"));
  Expect(world.files.Has(path));
  Expect(outcome.changed == Strings{kHome, kItems});
  Expect(!outcome.select);
  Expect(!world.operations.CanUndo());
  Expect(world.files.Has(kTrashFolder));
}

void TestUndoOfDuplicateRefusesACopyThatIsAnotherNow() {
  World world;
  const std::string path = World::InHome("a.txt");
  world.files.Add(path, Kind::kDocument);
  static_cast<void>(world.operations.Duplicate(path));
  world.files.Add(World::InHome("a copy.txt"), Kind::kDocument);

  const Outcome outcome = world.operations.Undo();

  Expect(outcome.failure == Refused(Reason::kUndoChanged, "a copy.txt"));
  Expect(outcome.changed == (std::vector<std::string>{kHome, kItems}));
  Expect(world.files.Has(World::InHome("a copy.txt")));
  Expect(!world.operations.CanUndo());
}

// jscpd:ignore-start (a case set up as the one before it)
void TestUndoOfDuplicateThatCannotTrashTheCopyRefuses() {
  World world;
  const std::string path = World::InHome("a.txt");
  world.files.Add(path, Kind::kDocument);
  static_cast<void>(world.operations.Duplicate(path));
  world.files.failing["Move"] = EACCES;

  const Outcome outcome = world.operations.Undo();

  Expect(outcome.failure ==
         Refused(Reason::kMoveToTrash, "a copy.txt", EACCES));
  Expect(!world.operations.CanUndo());
}
// jscpd:ignore-end

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestDuplicateCopiesADocumentAsItsNameWithCopyAdded();
  TestADuplicateOfADuplicateIsNumbered();
  TestDuplicateCopiesAFolderWithItsContents();
  TestDuplicateCopiesALinkAsALink();
  TestDuplicateRefusesAnEntryOfAnotherKind();
  TestDuplicateRefusesAFolderHoldingASpecialFile();
  TestDuplicateRefusesMoreThan1000Entries();
  TestDuplicateCopiesExactly1000Entries();
  TestDuplicateRefusesOver64MegabytesOfDocuments();
  TestDuplicateThatFailsLeavesNothingAndKeepsTheStep();
  TestADuplicateThatCannotBeDescribedOffersNoUndoOfTheOperationBefore();
  TestDuplicateThatCannotReadTheEntryFails();
  TestDuplicateLeavesAnEntryOfTheTrashAlone();
  TestDuplicateIsUndoneByMovingTheCopyToTheTrash();
  TestUndoOfDuplicateRefusesACopyThatIsAnotherNow();
  TestUndoOfDuplicateThatCannotTrashTheCopyRefuses();
  return check_status();
}
