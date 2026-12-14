// Covers: config-service R24, R28, R76
//
// What to do with one entry of a config's path: every row of the spec's Owners
// and modes against what `fstatat` found.
#include "service/core/repair.h"

#include <array>

#include "../../../../../../tests/support/check.h"

// The ids and modes are the spec's own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::config::AfterFailedCopy;
using solibre::config::Decide;
using solibre::config::EntryFacts;
using solibre::config::EntryKind;
using solibre::config::EntryRule;
using solibre::config::kRepairRounds;
using solibre::config::Owner;
using solibre::config::Repair;

constexpr Owner kConfig{.uid = 103, .gid = 103};
constexpr EntryRule kFolder{.kind = EntryKind::kFolder, .mode = 0755};
constexpr EntryRule kFile{.kind = EntryKind::kFile, .mode = 0644};

EntryFacts Facts(EntryKind kind, unsigned uid, unsigned gid, unsigned mode) {
  return EntryFacts{.kind = kind, .uid = uid, .gid = gid, .mode = mode};
}

Repair Of(const EntryFacts &facts, const EntryRule &rule,
          bool reserved = false) {
  return Decide(facts, rule, kConfig, reserved);
}

void TestAMissingEntryIsCreated() {
  CHECK(Of(EntryFacts{}, kFolder) == Repair::kCreate);
  CHECK(Of(EntryFacts{}, kFile) == Repair::kCreate);
}

void TestAnEntryOfTheRightKindOwnerAndModeIsLeftAlone() {
  CHECK(Of(Facts(EntryKind::kFolder, 103, 103, 0755), kFolder) ==
        Repair::kNone);
  CHECK(Of(Facts(EntryKind::kFile, 103, 103, 0644), kFile) == Repair::kNone);
}

void TestAnEntryOfTheWrongKindIsMovedAsideAndMadeAgain() {
  CHECK(Of(Facts(EntryKind::kFile, 103, 103, 0644), kFolder) ==
        Repair::kMoveAsideThenCreate);
  CHECK(Of(Facts(EntryKind::kFolder, 103, 103, 0755), kFile) ==
        Repair::kMoveAsideThenCreate);
  CHECK(Of(Facts(EntryKind::kOther, 103, 103, 0777), kFolder) ==
        Repair::kMoveAsideThenCreate);
  CHECK(Of(Facts(EntryKind::kOther, 103, 103, 0777), kFile) ==
        Repair::kMoveAsideThenCreate);
}

void TestTheWrongKindWinsOverTheWrongOwner() {
  CHECK(Of(Facts(EntryKind::kOther, 0, 0, 0777), kFile) ==
        Repair::kMoveAsideThenCreate);
}

void TestARightlyOwnedEntryWithAWrongModeHasItsModeFixed() {
  for (const unsigned mode : {0U, 0700U, 0777U, 0644U, 04755U}) {
    CHECK(Of(Facts(EntryKind::kFolder, 103, 103, mode), kFolder) ==
          Repair::kChmod);
  }
  for (const unsigned mode : {0U, 0600U, 0666U, 0755U, 04644U}) {
    CHECK(Of(Facts(EntryKind::kFile, 103, 103, mode), kFile) == Repair::kChmod);
  }
}

void TestAnEntryWithAWrongOwnerOrGroupIsReplacedByACopy() {
  for (const auto &[uid, gid] : std::array<std::array<unsigned, 2>, 4>{
           {{0, 103}, {103, 0}, {0, 0}, {4242, 4242}}}) {
    CHECK(Of(Facts(EntryKind::kFolder, uid, gid, 0755), kFolder) ==
          Repair::kReplaceByCopy);
    CHECK(Of(Facts(EntryKind::kFile, uid, gid, 0644), kFile) ==
          Repair::kReplaceByCopy);
  }
}

void TestAWrongOwnerAndAWrongModeIsOneReplacement() {
  CHECK(Of(Facts(EntryKind::kFolder, 0, 0, 0700), kFolder) ==
        Repair::kReplaceByCopy);
}

void TestAReservedAppFolderAnotherOwnsIsLeftAsItIs() {
  CHECK(Of(Facts(EntryKind::kFolder, 0, 0, 0755), kFolder, true) ==
        Repair::kLeave);
  CHECK(Of(Facts(EntryKind::kFolder, 0, 103, 0700), kFolder, true) ==
        Repair::kLeave);
  CHECK(Of(Facts(EntryKind::kFolder, 100, 100, 0), kFolder, true) ==
        Repair::kLeave);
}

void TestAReservedAppFolderConfigOwnsIsRepairedAsAnyOther() {
  CHECK(Of(EntryFacts{}, kFolder, true) == Repair::kCreate);
  CHECK(Of(Facts(EntryKind::kFolder, 103, 103, 0755), kFolder, true) ==
        Repair::kNone);
  CHECK(Of(Facts(EntryKind::kFolder, 103, 103, 0700), kFolder, true) ==
        Repair::kChmod);
  CHECK(Of(Facts(EntryKind::kFile, 0, 0, 0644), kFolder, true) ==
        Repair::kMoveAsideThenCreate);
}

void TestAFailedCopyBecomesAMoveAsideAndARebuild() {
  CHECK(AfterFailedCopy(Repair::kReplaceByCopy) ==
        Repair::kMoveAsideThenCreate);
}

void TestAFailedCopyLeavesEveryOtherRepairAsItWas() {
  for (const Repair repair : {Repair::kNone, Repair::kCreate, Repair::kChmod,
                              Repair::kMoveAsideThenCreate, Repair::kLeave}) {
    CHECK(AfterFailedCopy(repair) == repair);
  }
}

void TestAnEntryIsRepairedInFewRoundsButEnoughForACopyThatFails() {
  // A copy, its move aside and rebuild, and one more for what the walk finds.
  CHECK(kRepairRounds >= 3);
  CHECK(kRepairRounds <= 4);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestAMissingEntryIsCreated();
  TestAnEntryOfTheRightKindOwnerAndModeIsLeftAlone();
  TestAnEntryOfTheWrongKindIsMovedAsideAndMadeAgain();
  TestTheWrongKindWinsOverTheWrongOwner();
  TestARightlyOwnedEntryWithAWrongModeHasItsModeFixed();
  TestAnEntryWithAWrongOwnerOrGroupIsReplacedByACopy();
  TestAWrongOwnerAndAWrongModeIsOneReplacement();
  TestAReservedAppFolderAnotherOwnsIsLeftAsItIs();
  TestAReservedAppFolderConfigOwnsIsRepairedAsAnyOther();
  TestAFailedCopyBecomesAMoveAsideAndARebuild();
  TestAFailedCopyLeavesEveryOtherRepairAsItWas();
  TestAnEntryIsRepairedInFewRoundsButEnoughForACopyThatFails();
  return check_status();
}
