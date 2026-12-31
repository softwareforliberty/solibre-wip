// Covers: files-app R4, R7, R9, Trash folder
//
// The entries Rename and Move to Trash leave alone, and what a Trash record's
// origin must be to be put back to.
#include <solibre/file-operations/trash.h>

#include <string>

#include <solibre/file-operations/places.h>
#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"

// The limit is the spec's own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::fileoperations::IsProtected;
using solibre::fileoperations::IsTrashEntry;
using solibre::fileoperations::PlacesOf;
using solibre::fileoperations::ValidOrigin;
using solibre::testing::Expect;

const solibre::fileoperations::Places kPlaces = PlacesOf("/users/user");

void TestTheSixPlaceFoldersAreProtected() {
  for (const char *place :
       {"desktop", "documents", "downloads", "music", "pictures", "videos"}) {
    Expect(IsProtected(kPlaces, std::string("/users/user/") + place));
  }
}

void TestTheLibraryAndEveryFolderOfTheTrashsPathAreProtected() {
  Expect(IsProtected(kPlaces, "/users/user/library"));
  Expect(IsProtected(kPlaces, "/users/user/library/trash"));
  Expect(IsProtected(kPlaces, "/users/user"));
  Expect(IsProtected(kPlaces, "/users"));
}

void TestOtherEntriesAreNotProtected() {
  Expect(!IsProtected(kPlaces, "/users/user/notes.txt"));
  Expect(!IsProtected(kPlaces, "/users/user/desktop/notes.txt"));
  Expect(!IsProtected(kPlaces, "/users/user/documents2"));
  Expect(!IsProtected(kPlaces, "/users/user/library/trash/items"));
  Expect(!IsProtected(kPlaces, "/users/user/library/other"));
}

void TestAnOriginInTheHomeFolderIsValid() {
  Expect(ValidOrigin(kPlaces, "/users/user/notes.txt"));
  Expect(ValidOrigin(kPlaces, "/users/user/documents/a/b c.txt"));
}

void TestAnOriginMustBeAnAbsolutePlainPath() {
  Expect(!ValidOrigin(kPlaces, ""));
  Expect(!ValidOrigin(kPlaces, "notes.txt"));
  Expect(!ValidOrigin(kPlaces, "users/user/notes.txt"));
  Expect(!ValidOrigin(kPlaces, "/"));
  Expect(!ValidOrigin(kPlaces, "/users/user/"));
}

// Covers: files-whole-filesystem R16
void TestAnOriginOutsideTheHomeFolderIsValid() {
  Expect(ValidOrigin(kPlaces, "/data/x"));
  Expect(ValidOrigin(kPlaces, "/users/user"));
  Expect(ValidOrigin(kPlaces, "/users/other/notes.txt"));
  Expect(ValidOrigin(kPlaces, "/etc/passwd"));
}

void TestAnOriginInTheTrashFolderIsNotValid() {
  Expect(!ValidOrigin(kPlaces, "/users/user/library/trash"));
  Expect(!ValidOrigin(kPlaces, "/users/user/library/trash/items/a"));
  Expect(!ValidOrigin(kPlaces, "/users/user/library/trash/records/a.kdl"));
  Expect(ValidOrigin(kPlaces, "/users/user/library/trashy"));
  Expect(ValidOrigin(kPlaces, "/users/user/library/other"));
}

void TestAnOriginWithAnEmptyDotOrDotDotSegmentIsNotValid() {
  Expect(!ValidOrigin(kPlaces, "/users/user//a"));
  Expect(!ValidOrigin(kPlaces, "/users/user/a//b"));
  Expect(!ValidOrigin(kPlaces, "/users/user/./a"));
  Expect(!ValidOrigin(kPlaces, "/users/user/a/.."));
  Expect(!ValidOrigin(kPlaces, "/users/user/a/../b"));
  Expect(!ValidOrigin(kPlaces, "/users/user/a/"));
  Expect(ValidOrigin(kPlaces, "/users/user/..a"));
  Expect(ValidOrigin(kPlaces, "/users/user/a./b"));
}

void TestAnOriginIsAtMost1024Bytes() {
  const std::string prefix = "/users/user/";
  const std::string longest = prefix + std::string(1024 - prefix.size(), 'a');

  Expect(longest.size() == 1024);
  Expect(ValidOrigin(kPlaces, longest));
  Expect(!ValidOrigin(kPlaces, longest + "a"));
}

// Covers: files-app R9: Put Back takes an entry directly in the Trash's items,
// not one inside a folder that was trashed.
void TestATrashEntryIsDirectlyInTheTrashsItems() {
  const std::string items = "/users/user/library/trash/items";
  Expect(IsTrashEntry(kPlaces, items + "/a.txt"));
  Expect(!IsTrashEntry(kPlaces, items + "/docs/a.txt"));
  Expect(!IsTrashEntry(kPlaces, items));
  Expect(!IsTrashEntry(kPlaces, "/users/user/a.txt"));
  Expect(!IsTrashEntry(kPlaces, "/users/user/library/trash/records/a.kdl"));
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestTheSixPlaceFoldersAreProtected();
  TestTheLibraryAndEveryFolderOfTheTrashsPathAreProtected();
  TestOtherEntriesAreNotProtected();
  TestAnOriginInTheHomeFolderIsValid();
  TestAnOriginMustBeAnAbsolutePlainPath();
  TestAnOriginOutsideTheHomeFolderIsValid();
  TestAnOriginInTheTrashFolderIsNotValid();
  TestAnOriginWithAnEmptyDotOrDotDotSegmentIsNotValid();
  TestAnOriginIsAtMost1024Bytes();
  TestATrashEntryIsDirectlyInTheTrashsItems();
  return check_status();
}
