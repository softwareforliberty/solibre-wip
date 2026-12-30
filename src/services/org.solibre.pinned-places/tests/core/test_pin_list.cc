// Covers: pinned-folders R1, R2, R3, R4, R9, R49
//
// The pin path and the list rules, which the service and the client library
// share.
#include "core/pin_list.h"

#include <cstddef>
#include <expected>
#include <string>
#include <utility>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "core/pin_types.h"

// The limits are the spec's, in bytes and pins.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::pinned_places::Apply;
using solibre::pinned_places::Clean;
using solibre::pinned_places::Cleaned;
using solibre::pinned_places::DropRequest;
using solibre::pinned_places::FollowRequest;
using solibre::pinned_places::IsPinPath;
using solibre::pinned_places::kMostPinBytes;
using solibre::pinned_places::kMostPins;
using solibre::pinned_places::List;
using solibre::pinned_places::PinRequest;
using solibre::pinned_places::Refusal;
using solibre::pinned_places::Request;
using solibre::pinned_places::UnpinRequest;

// What a request gave and what it left of the list.
struct Outcome {
  std::expected<bool, Refusal> result;
  List list;
};

Outcome Run(const Request &request, List list) {
  const std::expected<bool, Refusal> result = Apply(request, list);
  return {.result = result, .list = std::move(list)};
}

Outcome Pin(const std::string &path, const List &list) {
  return Run(PinRequest{path}, list);
}

Outcome Unpin(const std::string &path, const List &list) {
  return Run(UnpinRequest{path}, list);
}

// A list of `count` different pins.
List Pins(std::size_t count) {
  List list;
  for (std::size_t i = 0; i < count; ++i) {
    list.push_back("/p" + std::to_string(i));
  }
  return list;
}

Outcome Follow(const std::string &from, const std::string &to,
               const List &list) {
  return Run(FollowRequest{.from = from, .to = to}, list);
}

Outcome Drop(const std::string &path, const List &list) {
  return Run(DropRequest{path}, list);
}

bool Refused(const Outcome &outcome, Refusal why) {
  return outcome.result == std::unexpected(why);
}

void TestAPinPathIsSegmentsJoinedBySlashesFromTheRoot() {
  CHECK(IsPinPath("/users/user/Notes"));
  CHECK(IsPinPath("/a"));
  CHECK(IsPinPath("/a/b/c"));
  CHECK(IsPinPath("/..."));
  CHECK(IsPinPath("/a/.b/c.d"));
}

void TestAPathNotFromTheRootIsNotAPinPath() {
  CHECK(!IsPinPath(""));
  CHECK(!IsPinPath("/"));
  CHECK(!IsPinPath("notes"));
  CHECK(!IsPinPath("a/b"));
}

void TestAnEmptyOrDotComponentIsNotAPinPath() {
  CHECK(!IsPinPath("/a//b"));
  CHECK(!IsPinPath("/a/"));
  CHECK(!IsPinPath("//a"));
  CHECK(!IsPinPath("/a/../b"));
  CHECK(!IsPinPath("/a/./b"));
  CHECK(!IsPinPath("/."));
  CHECK(!IsPinPath("/.."));
}

void TestAPinPathHoldsAtMost1024Bytes() {
  const std::string longest = "/" + std::string(1023, 'a');
  CHECK(IsPinPath(longest));
  CHECK(!IsPinPath(longest + "a"));
}

void TestAPinPathIsValidUtf8() {
  CHECK(IsPinPath("/caf\xC3\xA9"));
  CHECK(IsPinPath("/\xF0\x9F\x93\x81"));
  CHECK(!IsPinPath("/\x80"));
  CHECK(!IsPinPath("/\xC3"));
  CHECK(!IsPinPath("/\xC0\xAF"));
  CHECK(!IsPinPath("/\xED\xA0\x80"));
  CHECK(!IsPinPath("/\xF4\x90\x80\x80"));
  CHECK(!IsPinPath("/\xE0\x80\x80"));
}

void TestAPinPathTakesTheEdgesOfOneAndTwoByteSequences() {
  CHECK(IsPinPath("/\x7F"));
  CHECK(IsPinPath("/\xC2\x80"));
  CHECK(IsPinPath("/\xDF\xBF"));
}

void TestAPinPathTakesTheEdgesOfThreeByteSequences() {
  CHECK(IsPinPath("/\xE0\xA0\x80"));
  CHECK(IsPinPath("/\xEC\xBF\xBF"));
  CHECK(IsPinPath("/\xED\x9F\xBF"));
  CHECK(IsPinPath("/\xEF\xBF\xBF"));
}

void TestAPinPathTakesTheEdgesOfFourByteSequences() {
  CHECK(IsPinPath("/\xF0\x90\x80\x80"));
  CHECK(IsPinPath("/\xF4\x8F\xBF\xBF"));
  CHECK(!IsPinPath("/\xF5\x80\x80\x80"));
}

void TestAPinPathNeedsEveryContinuationOfASequence() {
  CHECK(!IsPinPath("/\xE2\x82x"));
  CHECK(!IsPinPath("/\xF0\x9F\x93x"));
  CHECK(!IsPinPath("/\xE2\x82"));
}

void TestPinAppendsAPath() {
  const Outcome outcome = Pin("/c", {"/a", "/b"});
  CHECK(outcome.result == true);
  CHECK((outcome.list == List{"/a", "/b", "/c"}));
}

void TestPinOfAPinnedPathChangesNothing() {
  const Outcome outcome = Pin("/a", {"/a", "/b"});
  CHECK(outcome.result == false);
  CHECK((outcome.list == List{"/a", "/b"}));
}

void TestPinRefusesAnInvalidPathAndLeavesTheList() {
  const Outcome outcome = Pin("/a/../b", {"/a"});
  CHECK(Refused(outcome, Refusal::kInvalidPath));
  CHECK((outcome.list == List{"/a"}));
}

void TestPinTakesTheSixteenthPathAndRefusesTheSeventeenth() {
  const Outcome sixteenth = Pin("/new", Pins(kMostPins - 1));
  CHECK(sixteenth.result == true);
  CHECK(sixteenth.list.size() == kMostPins);

  const Outcome seventeenth = Pin("/more", sixteenth.list);
  CHECK(Refused(seventeenth, Refusal::kFull));
  CHECK(seventeenth.list == sixteenth.list);
}

void TestPinOfAPinnedPathIsDoneWhenTheListIsFull() {
  const Outcome outcome = Pin("/p3", Pins(kMostPins));
  CHECK(outcome.result == false);
}

void TestAnInvalidPathIsRefusedAsInvalidWhenTheListIsFull() {
  CHECK(Refused(Pin("notes", Pins(kMostPins)), Refusal::kInvalidPath));
}

void TestPinAcceptsAPathWhoseFolderIsGone() {
  // The service reads text only and never looks at the file system (R49).
  const Outcome outcome = Pin("/gone/for/good", {});
  CHECK(outcome.result == true);
  CHECK((outcome.list == List{"/gone/for/good"}));
}

void TestUnpinRemovesAPathAndKeepsTheOrderOfTheOthers() {
  const Outcome outcome = Unpin("/b", {"/a", "/b", "/c"});
  CHECK(outcome.result == true);
  CHECK((outcome.list == List{"/a", "/c"}));
}

void TestUnpinOfAPathNotPinnedChangesNothing() {
  const Outcome outcome = Unpin("/x", {"/a"});
  CHECK(outcome.result == false);
  CHECK((outcome.list == List{"/a"}));
}

void TestUnpinRefusesAnInvalidPath() {
  const Outcome outcome = Unpin("/a/", {"/a"});
  CHECK(Refused(outcome, Refusal::kInvalidPath));
  CHECK((outcome.list == List{"/a"}));
}

void TestFollowRenamesEachPinAtOrBelowTheOldPathInPlace() {
  const Outcome outcome = Follow("/h/a", "/h/z", {"/h/a", "/h/a/b", "/h/c"});
  CHECK(outcome.result == true);
  CHECK((outcome.list == List{"/h/z", "/h/z/b", "/h/c"}));
}

void TestFollowLeavesAPinThatOnlyStartsWithTheOldPath() {
  const Outcome outcome = Follow("/h/a", "/h/z", {"/h/ab", "/h/a/b"});
  CHECK(outcome.result == true);
  CHECK((outcome.list == List{"/h/ab", "/h/z/b"}));
}

void TestFollowWithNoPinAtOrBelowTheOldPathChangesNothing() {
  const Outcome outcome = Follow("/x", "/y", {"/a", "/b"});
  CHECK(outcome.result == false);
  CHECK((outcome.list == List{"/a", "/b"}));
}

void TestFollowToTheSamePathChangesNothing() {
  const Outcome outcome = Follow("/a", "/a", {"/a", "/a/b"});
  CHECK(outcome.result == false);
  CHECK((outcome.list == List{"/a", "/a/b"}));
}

void TestFollowRefusesAnInvalidOldOrNewPath() {
  const List list{"/a"};
  const Outcome old_path = Follow("a", "/z", list);
  CHECK(Refused(old_path, Refusal::kInvalidPath));
  CHECK(old_path.list == list);
  const Outcome new_path = Follow("/a", "/z/", list);
  CHECK(Refused(new_path, Refusal::kInvalidPath));
  CHECK(new_path.list == list);
}

void TestFollowRemovesAPinThatGrowsPast1024Bytes() {
  const std::string to = "/" + std::string(kMostPinBytes - 3, 'z');
  const Outcome outcome = Follow("/a", to, {"/a", "/a/bc", "/other"});
  CHECK(outcome.result == true);
  CHECK((outcome.list == List{to, "/other"}));
}

void TestFollowKeepsAPinThatGrowsToExactly1024Bytes() {
  const std::string to = "/" + std::string(kMostPinBytes - 3, 'z');
  const Outcome outcome = Follow("/a", to, {"/a/b"});
  CHECK(outcome.result == true);
  CHECK((outcome.list == List{to + "/b"}));
}

void TestFollowKeepsTheFirstOfPinsThatBecomeEqual() {
  const Outcome outcome = Follow("/a", "/b", {"/a", "/c", "/b", "/b/d"});
  CHECK(outcome.result == true);
  CHECK((outcome.list == List{"/b", "/c", "/b/d"}));
}

void TestDropRemovesEachPinAtOrBelowThePath() {
  const Outcome outcome = Drop("/h/a", {"/h/a", "/h/ab", "/h/a/b", "/h/c"});
  CHECK(outcome.result == true);
  CHECK((outcome.list == List{"/h/ab", "/h/c"}));
}

void TestDropWithNoPinAtOrBelowThePathChangesNothing() {
  const Outcome outcome = Drop("/x", {"/a"});
  CHECK(outcome.result == false);
  CHECK((outcome.list == List{"/a"}));
}

void TestDropRefusesAnInvalidPath() {
  const Outcome outcome = Drop("/", {"/a"});
  CHECK(Refused(outcome, Refusal::kInvalidPath));
  CHECK((outcome.list == List{"/a"}));
}

void TestCleanKeepsAListThatKeepsTheRules() {
  const Cleaned cleaned = Clean({"/a", "/b/c", "/d"});
  CHECK((cleaned.list == List{"/a", "/b/c", "/d"}));
  CHECK(cleaned.dropped == 0);
}

void TestCleanDropsEachValueThatIsNotAPinPath() {
  const Cleaned cleaned = Clean({"/a", "b", "", "/c/", "/d"});
  CHECK((cleaned.list == List{"/a", "/d"}));
  CHECK(cleaned.dropped == 3);
}

void TestCleanDropsEachLaterDuplicateAndKeepsTheOrder() {
  const Cleaned cleaned = Clean({"/b", "/a", "/b", "/c", "/a"});
  CHECK((cleaned.list == List{"/b", "/a", "/c"}));
  CHECK(cleaned.dropped == 2);
}

void TestCleanDropsPinsPastTheSixteenth() {
  const Cleaned cleaned = Clean(Pins(kMostPins + 2));
  CHECK(cleaned.list == Pins(kMostPins));
  CHECK(cleaned.dropped == 2);
}

void TestCleanOfNothingIsAnEmptyList() {
  const Cleaned cleaned = Clean({});
  CHECK(cleaned.list.empty());
  CHECK(cleaned.dropped == 0);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestAPinPathIsSegmentsJoinedBySlashesFromTheRoot();
  TestAPathNotFromTheRootIsNotAPinPath();
  TestAnEmptyOrDotComponentIsNotAPinPath();
  TestAPinPathHoldsAtMost1024Bytes();
  TestAPinPathIsValidUtf8();
  TestAPinPathTakesTheEdgesOfOneAndTwoByteSequences();
  TestAPinPathTakesTheEdgesOfThreeByteSequences();
  TestAPinPathTakesTheEdgesOfFourByteSequences();
  TestAPinPathNeedsEveryContinuationOfASequence();
  TestPinAppendsAPath();
  TestPinOfAPinnedPathChangesNothing();
  TestPinRefusesAnInvalidPathAndLeavesTheList();
  TestPinTakesTheSixteenthPathAndRefusesTheSeventeenth();
  TestPinOfAPinnedPathIsDoneWhenTheListIsFull();
  TestAnInvalidPathIsRefusedAsInvalidWhenTheListIsFull();
  TestPinAcceptsAPathWhoseFolderIsGone();
  TestUnpinRemovesAPathAndKeepsTheOrderOfTheOthers();
  TestUnpinOfAPathNotPinnedChangesNothing();
  TestUnpinRefusesAnInvalidPath();
  TestFollowRenamesEachPinAtOrBelowTheOldPathInPlace();
  TestFollowLeavesAPinThatOnlyStartsWithTheOldPath();
  TestFollowWithNoPinAtOrBelowTheOldPathChangesNothing();
  TestFollowToTheSamePathChangesNothing();
  TestFollowRefusesAnInvalidOldOrNewPath();
  TestFollowRemovesAPinThatGrowsPast1024Bytes();
  TestFollowKeepsAPinThatGrowsToExactly1024Bytes();
  TestFollowKeepsTheFirstOfPinsThatBecomeEqual();
  TestDropRemovesEachPinAtOrBelowThePath();
  TestDropWithNoPinAtOrBelowThePathChangesNothing();
  TestDropRefusesAnInvalidPath();
  TestCleanKeepsAListThatKeepsTheRules();
  TestCleanDropsEachValueThatIsNotAPinPath();
  TestCleanDropsEachLaterDuplicateAndKeepsTheOrder();
  TestCleanDropsPinsPastTheSixteenth();
  TestCleanOfNothingIsAnEmptyList();
  return check_status();
}
