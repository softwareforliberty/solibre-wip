// Covers: grid-editor-follow-ups R24
//
// The public cut: a text cut at a byte limit on a character boundary.
// jscpd:ignore-start (each file names the headers it uses, as the include check
// asks)
#include <solibre/toolkit/text_cut.h>

#include <string_view>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
// jscpd:ignore-end

// The numbers are byte limits.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

// jscpd:ignore-start (each test file names the names it uses)
using solibre::testing::Expect;
using solibre::toolkit::CutAtCharacter;
// jscpd:ignore-end

// é is two bytes, € three and 😀 four.
constexpr std::string_view kTwo = "\xC3\xA9";
constexpr std::string_view kThree = "\xE2\x82\xAC";
constexpr std::string_view kFour = "\xF0\x9F\x98\x80";

void TestATextUnderTheLimitIsKeptWhole() {
  Expect(CutAtCharacter("abc", 5) == "abc");
  Expect(CutAtCharacter("", 5).empty());
}

void TestATextAtTheLimitIsKeptWhole() {
  Expect(CutAtCharacter("abc", 3) == "abc");
  Expect(CutAtCharacter(kThree, 3) == kThree);
}

void TestATextOverTheLimitIsCutAtIt() {
  Expect(CutAtCharacter("abcdef", 4) == "abcd");
}

void TestALimitOfZeroGivesAnEmptyText() {
  Expect(CutAtCharacter("abc", 0).empty());
  Expect(CutAtCharacter(kTwo, 0).empty());
}

void TestACutThatWouldSplitATwoByteCharacterBacksUpToItsStart() {
  Expect(CutAtCharacter("a\xC3\xA9", 2) == "a");
  Expect(CutAtCharacter("a\xC3\xA9", 3) == "a\xC3\xA9");
}

void TestACutThatWouldSplitAThreeByteCharacterBacksUpToItsStart() {
  Expect(CutAtCharacter("ab\xE2\x82\xAC", 3) == "ab");
  Expect(CutAtCharacter("ab\xE2\x82\xAC", 4) == "ab");
  Expect(CutAtCharacter("ab\xE2\x82\xAC", 5) == "ab\xE2\x82\xAC");
}

void TestACutThatWouldSplitAFourByteCharacterBacksUpToItsStart() {
  Expect(CutAtCharacter("a\xF0\x9F\x98\x80", 2) == "a");
  Expect(CutAtCharacter("a\xF0\x9F\x98\x80", 3) == "a");
  Expect(CutAtCharacter("a\xF0\x9F\x98\x80", 4) == "a");
  Expect(CutAtCharacter("a\xF0\x9F\x98\x80", 5) == "a\xF0\x9F\x98\x80");
}

void TestACharacterLongerThanTheLimitLeavesNothing() {
  Expect(CutAtCharacter(kTwo, 1).empty());
  Expect(CutAtCharacter(kThree, 2).empty());
  Expect(CutAtCharacter(kFour, 3).empty());
}

void TestARunOfContinuationBytesAtTheCutBacksUpToTheFirstOtherByte() {
  // Five continuation bytes after "ab": the cut backs up over them to the "b"
  // that they follow, and ends before it, since the "b" starts their character.
  constexpr std::string_view kRun = "ab\x80\x80\x80\x80\x80";
  Expect(CutAtCharacter(kRun, 4) == "a");
  Expect(CutAtCharacter(kRun, 3) == "a");
}

void TestARunOfContinuationBytesFromTheStartLeavesNothing() {
  Expect(CutAtCharacter("\x80\x80\x80\x80", 2).empty());
}

void TestAStrayLeadByteJustBeforeTheCutIsKept() {
  // The byte at the limit is a lead byte, not a continuation: the cut is
  // there, though the text before it ends in a lead byte.
  constexpr std::string_view kStray = "ab\xE2\xE2\x82\xAC";
  Expect(CutAtCharacter(kStray, 3) == "ab\xE2");
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestATextUnderTheLimitIsKeptWhole();
  TestATextAtTheLimitIsKeptWhole();
  TestATextOverTheLimitIsCutAtIt();
  TestALimitOfZeroGivesAnEmptyText();
  TestACutThatWouldSplitATwoByteCharacterBacksUpToItsStart();
  TestACutThatWouldSplitAThreeByteCharacterBacksUpToItsStart();
  TestACutThatWouldSplitAFourByteCharacterBacksUpToItsStart();
  TestACharacterLongerThanTheLimitLeavesNothing();
  TestARunOfContinuationBytesAtTheCutBacksUpToTheFirstOtherByte();
  TestARunOfContinuationBytesFromTheStartLeavesNothing();
  TestAStrayLeadByteJustBeforeTheCutIsKept();
  return check_status();
}
