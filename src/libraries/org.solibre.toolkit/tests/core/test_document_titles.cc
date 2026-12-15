// Covers: text-editor R20, spreadsheet R52
//
// What names a document window: its file's display name as Files shows it, or
// `Untitled` and a number, the lowest that no open untitled window has, and
// ` — Edited` while it is edited.
#include "../../core/document_titles.h"

#include <array>
#include <string>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
// jscpd:ignore-start (a copy of Text Editor's code, until the shared-file-parts
// adoption run makes Text Editor use this one)

// The sizes are the spec's own: a name over 128 bytes is cut at 125.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::testing::Expect;
using solibre::toolkit::detail::LowestFreeUntitled;
using solibre::toolkit::detail::NameOf;
using solibre::toolkit::detail::TitleOf;

const std::string kEdited = " \xE2\x80\x94 Edited";

void TestAFileIsNamedByItsLastSegment() {
  Expect(NameOf("/users/user/notes.txt", 1) == "notes.txt");
  Expect(NameOf("/notes.txt", 1) == "notes.txt");
  Expect(NameOf("notes.txt", 1) == "notes.txt");
  Expect(NameOf("/users/user/a b.md", 7) == "a b.md");
}

void TestAFilesNameIsShownAsFilesShowsIt() {
  Expect(NameOf("/users/user/bad-\xFF-name", 1) == "bad-\xEF\xBF\xBD-name");
  const std::string long_name(200, 'a');
  Expect(NameOf("/users/user/" + long_name, 1) ==
         std::string(125, 'a') + "\xE2\x80\xA6");
}

void TestAnUntitledDocumentIsNamedByItsNumber() {
  Expect(NameOf("", 1) == "Untitled");
  Expect(NameOf("", 2) == "Untitled 2");
  Expect(NameOf("", 12) == "Untitled 12");
}

void TestAFileWinsOverTheUntitledNumber() {
  Expect(NameOf("/a/b.txt", 3) == "b.txt");
}

void TestAnEditedDocumentsTitleEndsInEdited() {
  Expect(TitleOf("/a/b.txt", 1, false) == "b.txt");
  Expect(TitleOf("/a/b.txt", 1, true) == "b.txt" + kEdited);
  Expect(TitleOf("", 1, false) == "Untitled");
  Expect(TitleOf("", 2, true) == "Untitled 2" + kEdited);
}

void TestTheLowestUntitledNumberNoOpenWindowHasIsUsed() {
  Expect(LowestFreeUntitled({}) == 1);
  Expect(LowestFreeUntitled(std::vector<int>{1}) == 2);
  Expect(LowestFreeUntitled(std::vector<int>{2, 3}) == 1);
  Expect(LowestFreeUntitled(std::vector<int>{1, 3}) == 2);
  Expect(LowestFreeUntitled(std::vector<int>{1, 2, 3}) == 4);
  Expect(LowestFreeUntitled(std::vector<int>{3, 1, 2}) == 4);
}

void TestRepeatsAndNumbersBelowOneAreIgnored() {
  Expect(LowestFreeUntitled(std::vector<int>{1, 1, 2, 2}) == 3);
  Expect(LowestFreeUntitled(std::vector<int>{0, -4}) == 1);
  Expect(LowestFreeUntitled(std::array<int, 3>{1, 0, 2}) == 3);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestAFileIsNamedByItsLastSegment();
  TestAFilesNameIsShownAsFilesShowsIt();
  TestAnUntitledDocumentIsNamedByItsNumber();
  TestAFileWinsOverTheUntitledNumber();
  TestAnEditedDocumentsTitleEndsInEdited();
  TestTheLowestUntitledNumberNoOpenWindowHasIsUsed();
  TestRepeatsAndNumbersBelowOneAreIgnored();
  return check_status();
}
// jscpd:ignore-end
