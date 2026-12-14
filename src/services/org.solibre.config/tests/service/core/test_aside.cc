// Covers: config-service R19, R24, R27, R28
//
// The names of moved-aside entries, and which of them are pruned.
#include "service/core/aside.h"

#include <algorithm>
#include <set>
#include <string>
#include <vector>

#include "../../../../../../tests/support/check.h"
#include "core/names.h"

// The times and the counts are the spec's own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::config::AsideName;
using solibre::config::IsAppId;
using solibre::config::Prune;

using Names = std::vector<std::string>;

Names Sorted(Names names) {
  std::ranges::sort(names);
  return names;
}

void TestANameIsTheNameThenBrokenAndTheUtcTime() {
  CHECK(AsideName("org.example", 0, {}) ==
        "org.example.broken-19700101T000000Z");
  CHECK(AsideName("settings.kdl", 1700000000, {}) ==
        "settings.kdl.broken-20231114T221320Z");
}

void TestTheTimeKeepsLeapDaysAndYearEnds() {
  CHECK(AsideName("a", 951782400, {}) == "a.broken-20000229T000000Z");
  CHECK(AsideName("a", 951868799, {}) == "a.broken-20000229T235959Z");
  CHECK(AsideName("a", 1230767999, {}) == "a.broken-20081231T235959Z");
  CHECK(AsideName("a", 4102444800, {}) == "a.broken-21000101T000000Z");
}

void TestATimeBeforeTheEpochIsStillATime() {
  CHECK(AsideName("a", -1, {}) == "a.broken-19691231T235959Z");
}

void TestATakenNameGetsOnePastTheHighestNumberTaken() {
  const std::string first = "a.broken-19700101T000000Z";
  CHECK(AsideName("a", 0, {first}) == first + "-2");
  CHECK(AsideName("a", 0, {first, first + "-2"}) == first + "-3");
  // A gap is never filled, so the names keep their order in time.
  CHECK(AsideName("a", 0, {first, first + "-3"}) == first + "-4");
  CHECK(AsideName("a", 0, {first + "-2"}) == first + "-3");
  CHECK(AsideName("a", 0, {first + "-9"}) == first + "-10");
  CHECK(AsideName("a", 0, {first + "-99", first + "-100"}) == first + "-101");
}

void TestTheNewestOfFiveMovesInOneSecondIsKept() {
  std::set<std::string> held;
  std::string newest;
  for (int move = 0; move < 5; ++move) {
    newest = AsideName("a", 0, held);
    held.insert(newest);
    for (const std::string &old : Prune("a", {held.begin(), held.end()})) {
      held.erase(old);
    }
  }
  CHECK(held.size() == 3);
  CHECK(held.contains(newest));
  CHECK(newest == "a.broken-19700101T000000Z-5");
}

void TestANameTakenAtAnotherTimeDoesNotCount() {
  CHECK(AsideName("a", 0, {"a.broken-19700101T000001Z"}) ==
        "a.broken-19700101T000000Z");
  CHECK(AsideName("a", 0, {"b.broken-19700101T000000Z"}) ==
        "a.broken-19700101T000000Z");
}

void TestNoMoreThanThreeCopiesAreNeverPruned() {
  CHECK(Prune("a", {}).empty());
  CHECK(Prune("a", {"a.broken-20260101T000000Z"}).empty());
  CHECK(Prune("a", {"a.broken-20260101T000000Z", "a.broken-20260102T000000Z",
                    "a.broken-20260103T000000Z"})
            .empty());
}

void TestTheOldestCopiesPastTheNewestThreeArePruned() {
  const Names entries = {
      "a.broken-20260103T000000Z", "a.broken-20260101T000000Z",
      "a.broken-20260105T000000Z", "a.broken-20260102T000000Z",
      "a.broken-20260104T000000Z"};
  CHECK(Sorted(Prune("a", entries)) ==
        (Names{"a.broken-20260101T000000Z", "a.broken-20260102T000000Z"}));
}

void TestACopyWithANumberIsNewerThanOneWithoutAtTheSameTime() {
  const Names entries = {
      "a.broken-20260101T000000Z", "a.broken-20260101T000000Z-3",
      "a.broken-20260101T000000Z-2", "a.broken-20260102T000000Z"};
  CHECK(Prune("a", entries) == (Names{"a.broken-20260101T000000Z"}));
}

void TestNumbersAreComparedAsNumbers() {
  const Names entries = {
      "a.broken-20260101T000000Z-9", "a.broken-20260101T000000Z-10",
      "a.broken-20260101T000000Z-11", "a.broken-20260101T000000Z-2"};
  CHECK(Prune("a", entries) == (Names{"a.broken-20260101T000000Z-2"}));
}

void TestANumberOfAnyLengthIsANumber() {
  const Names entries = {"a.broken-20260101T000000Z-99999999999999999999",
                         "a.broken-20260101T000000Z-10",
                         "a.broken-20260101T000000Z-9",
                         "a.broken-20260101T000000Z-2"};
  CHECK(Prune("a", entries) == (Names{"a.broken-20260101T000000Z-2"}));
}

void TestOnlyTheCopiesOfTheNameAreCounted() {
  const Names entries = {
      "a.broken-20260101T000000Z", "b.broken-20260102T000000Z",
      "b.broken-20260103T000000Z", "b.broken-20260104T000000Z",
      "b.broken-20260105T000000Z", "a",
      "ab.broken-20260106T000000Z"};
  CHECK(Prune("a", entries).empty());
  CHECK(Prune("b", entries) == (Names{"b.broken-20260102T000000Z"}));
}

void TestAnAppIdCloseToTheAsideShapeIsNeverPruned() {
  const Names near_misses = {"org.example.broken-1",
                             "org.example.broken-2026111",
                             "org.example.broken-20261115t101010z",
                             "org.example.broken-20261115T101010z",
                             "org.example.broken-20261115t101010Z",
                             "org.example.broken-20261115T10101Z",
                             "org.example.broken-20261115T1010100Z",
                             "org.example.broken-2026111aT101010Z",
                             "org.example.broken-20261115X101010Z",
                             "org.example.broken-20261115T101010Z-1",
                             "org.example.broken-20261115T101010Z-0",
                             "org.example.broken-20261115T101010Z-02",
                             "org.example.broken-20261115T101010Z-",
                             "org.example.broken-20261115T101010Z-x",
                             "org.example.broken-20261115T101010Z-2x",
                             "org.example.broken-20261115T101010Z-2-3",
                             "org.example.broken-20261115T101010Z.bak",
                             "org.example.broken20261115T101010Z",
                             "xorg.example.broken-20261115T101010Z"};
  Names entries = near_misses;
  for (const char *real : {"org.example.broken-20260101T000000Z",
                           "org.example.broken-20260102T000000Z",
                           "org.example.broken-20260103T000000Z",
                           "org.example.broken-20260104T000000Z"}) {
    entries.emplace_back(real);
  }
  CHECK(Prune("org.example", entries) ==
        (Names{"org.example.broken-20260101T000000Z"}));
  // Pruned or not, what it keeps is whole: no near miss is ever named.
  CHECK(Prune("org.example", near_misses).empty());
}

void TestNoMovedAsideNameIsAValidAppId() {
  CHECK(!IsAppId(AsideName("org.example", 1700000000, {})));
  CHECK(!IsAppId(AsideName("org.example", 1700000000,
                           {"org.example.broken-20231114T221320Z"})));
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestANameIsTheNameThenBrokenAndTheUtcTime();
  TestTheTimeKeepsLeapDaysAndYearEnds();
  TestATimeBeforeTheEpochIsStillATime();
  TestATakenNameGetsOnePastTheHighestNumberTaken();
  TestTheNewestOfFiveMovesInOneSecondIsKept();
  TestANameTakenAtAnotherTimeDoesNotCount();
  TestNoMoreThanThreeCopiesAreNeverPruned();
  TestTheOldestCopiesPastTheNewestThreeArePruned();
  TestACopyWithANumberIsNewerThanOneWithoutAtTheSameTime();
  TestNumbersAreComparedAsNumbers();
  TestANumberOfAnyLengthIsANumber();
  TestOnlyTheCopiesOfTheNameAreCounted();
  TestAnAppIdCloseToTheAsideShapeIsNeverPruned();
  TestNoMovedAsideNameIsAValidAppId();
  return check_status();
}
