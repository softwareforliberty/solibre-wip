// Covers: file-tracking R20, R21, R22, R24, R25
//
// The app's recent documents: newest first, at most 10, what never enters,
// what a move, a drop, a clear and the check for missing files do, and the
// text of each menu item.
#include "../../core/recent_documents.h"

#include <string>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"

// The counts are the spec's own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::appframework::detail::RecentDocuments;
using solibre::testing::Expect;

using Paths = std::vector<std::string>;

void TestAddPutsTheNewestFirst() {
  RecentDocuments recent;

  Expect(recent.Add("/users/user/a.txt"));
  Expect(recent.Add("/users/user/b.txt"));

  Expect(recent.Paths() == (Paths{"/users/user/b.txt", "/users/user/a.txt"}));
}

void TestAddDropsAnOlderEntryOfTheSamePath() {
  RecentDocuments recent;
  Expect(recent.Add("/users/user/a.txt"));
  Expect(recent.Add("/users/user/b.txt"));

  Expect(recent.Add("/users/user/a.txt"));

  Expect(recent.Paths() == (Paths{"/users/user/a.txt", "/users/user/b.txt"}));
}

void TestAnEleventhEntryDropsTheOldest() {
  RecentDocuments recent;
  for (int i = 1; i <= 10; ++i) {
    Expect(recent.Add("/users/user/" + std::to_string(i)));
  }
  Expect(recent.Paths().size() == 10);

  Expect(recent.Add("/users/user/11"));

  Expect(recent.Paths().size() == 10);
  Expect(recent.Paths().front() == "/users/user/11");
  Expect(recent.Paths().back() == "/users/user/2");
}

void TestAPathThatIsNotValidUtf8NeverEnters() {
  RecentDocuments recent;
  Expect(recent.Add("/users/user/a.txt"));

  Expect(!recent.Add("/users/user/bad-\xFF-name"));

  Expect(recent.Paths() == (Paths{"/users/user/a.txt"}));
}

void TestAnUntitledDocumentNeverEnters() {
  RecentDocuments recent;

  Expect(!recent.Add(""));

  Expect(recent.Paths().empty());
}

RecentDocuments Three() {
  RecentDocuments recent;
  Expect(recent.Add("/users/user/c.txt"));
  Expect(recent.Add("/users/user/b.txt"));
  Expect(recent.Add("/users/user/a.txt"));
  return recent;
}

void TestMoveGivesAnEntryTheNewPathInPlace() {
  RecentDocuments recent = Three();

  Expect(recent.Move("/users/user/b.txt", "/users/user/x/b2.txt"));

  Expect(recent.Paths() == (Paths{"/users/user/a.txt", "/users/user/x/b2.txt",
                                  "/users/user/c.txt"}));
}

void TestMoveDropsAnotherEntryOfTheNewPath() {
  RecentDocuments recent = Three();

  Expect(recent.Move("/users/user/a.txt", "/users/user/c.txt"));

  Expect(recent.Paths() == (Paths{"/users/user/c.txt", "/users/user/b.txt"}));
}

void TestMoveToAPathThatIsNotValidUtf8DropsTheEntry() {
  RecentDocuments recent = Three();

  Expect(recent.Move("/users/user/b.txt", "/users/user/bad-\xFF-name"));

  Expect(recent.Paths() == (Paths{"/users/user/a.txt", "/users/user/c.txt"}));
}

void TestMoveOfAnEntryThatIsNotThereChangesNothing() {
  RecentDocuments recent = Three();

  Expect(!recent.Move("/users/user/zzz.txt", "/users/user/y.txt"));

  Expect(recent.Paths() == (Paths{"/users/user/a.txt", "/users/user/b.txt",
                                  "/users/user/c.txt"}));
}

void TestDropRemovesTheEntryOfAPath() {
  RecentDocuments recent = Three();

  Expect(recent.Drop("/users/user/b.txt"));
  Expect(!recent.Drop("/users/user/b.txt"));

  Expect(recent.Paths() == (Paths{"/users/user/a.txt", "/users/user/c.txt"}));
}

void TestClearEmptiesTheList() {
  RecentDocuments recent = Three();

  Expect(recent.Clear());
  Expect(!recent.Clear());

  Expect(recent.Paths().empty());
}

void TestKeepExistingDropsEntriesThatNameNothing() {
  RecentDocuments recent = Three();

  const bool dropped = recent.KeepExisting(
      [](const std::string &path) { return path != "/users/user/b.txt"; });

  Expect(dropped);
  Expect(recent.Paths() == (Paths{"/users/user/a.txt", "/users/user/c.txt"}));
  Expect(!recent.KeepExisting([](const std::string &) { return true; }));
}

void TestAnItemReadsItsFilesDisplayName() {
  RecentDocuments recent;
  Expect(recent.Add("/users/user/notes.txt"));
  Expect(recent.Add("/users/user/b.md"));

  Expect(recent.Titles() == (Paths{"b.md", "notes.txt"}));
}

void TestTwoEntriesOfOneNameEachAddTheirFolder() {
  RecentDocuments recent;
  Expect(recent.Add("/users/user/a/notes.txt"));
  Expect(recent.Add("/users/user/b.md"));
  Expect(recent.Add("/users/user/b/notes.txt"));

  Expect(recent.Titles() == (Paths{"notes.txt \xE2\x80\x94 b", "b.md",
                                   "notes.txt \xE2\x80\x94 a"}));
}

void TestAnItemOverSixtyFourBytesIsCutToSixtyOneAndAnEllipsis() {
  const std::string ellipsis = "\xE2\x80\xA6";
  RecentDocuments exact;
  Expect(exact.Add("/users/user/" + std::string(64, 'a')));
  RecentDocuments over;
  Expect(over.Add("/users/user/" + std::string(65, 'a')));

  Expect(exact.Titles() == (Paths{std::string(64, 'a')}));
  Expect(over.Titles() == (Paths{std::string(61, 'a') + ellipsis}));
}

void TestTheCutFallsOnACharacterBoundary() {
  // Each é is 2 bytes: 61 bytes would end inside the 31st.
  std::string name;
  for (int i = 0; i < 40; ++i) {
    name += "\xC3\xA9";
  }
  RecentDocuments recent;
  Expect(recent.Add("/users/user/" + name));

  std::string expected;
  for (int i = 0; i < 30; ++i) {
    expected += "\xC3\xA9";
  }
  Expect(recent.Titles() == (Paths{expected + "\xE2\x80\xA6"}));
}

void TestAFolderEndedItemIsCutToo() {
  const std::string name(40, 'n');
  RecentDocuments recent;
  Expect(recent.Add("/users/user/" + std::string(30, 'f') + "/" + name));
  Expect(recent.Add("/users/user/" + std::string(30, 'g') + "/" + name));

  const Paths titles = recent.Titles();

  Expect(titles.size() == 2);
  Expect(titles.front().size() == 64);
  Expect(titles.front().ends_with("\xE2\x80\xA6"));
}

void TestAFileAtTheRootNamesTheRootAsItsFolder() {
  RecentDocuments recent;
  Expect(recent.Add("/notes.txt"));
  Expect(recent.Add("/users/user/notes.txt"));

  Expect(recent.Titles() ==
         (Paths{"notes.txt \xE2\x80\x94 user", "notes.txt \xE2\x80\x94 /"}));
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestAFileAtTheRootNamesTheRootAsItsFolder();
  TestAnItemOverSixtyFourBytesIsCutToSixtyOneAndAnEllipsis();
  TestTheCutFallsOnACharacterBoundary();
  TestAFolderEndedItemIsCutToo();
  TestTwoEntriesOfOneNameEachAddTheirFolder();
  TestAnItemReadsItsFilesDisplayName();
  TestKeepExistingDropsEntriesThatNameNothing();
  TestClearEmptiesTheList();
  TestDropRemovesTheEntryOfAPath();
  TestMoveToAPathThatIsNotValidUtf8DropsTheEntry();
  TestMoveOfAnEntryThatIsNotThereChangesNothing();
  TestMoveDropsAnotherEntryOfTheNewPath();
  TestAddPutsTheNewestFirst();
  TestAddDropsAnOlderEntryOfTheSamePath();
  TestAnEleventhEntryDropsTheOldest();
  TestAPathThatIsNotValidUtf8NeverEnters();
  TestAnUntitledDocumentNeverEnters();
  TestMoveGivesAnEntryTheNewPathInPlace();
  return check_status();
}
