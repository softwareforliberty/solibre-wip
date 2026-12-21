// Covers: files-app R8, R19, R20
//
// The places of the home folder and the Trash's folders: where each place is,
// and which paths show the Trash and the folder each shows.
#include <cstddef>
#include <string>

#include <solibre/file-operations/places.h>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"

namespace {

using solibre::fileoperations::kPlaces;
using solibre::fileoperations::PlacePath;
using solibre::fileoperations::Places;
using solibre::fileoperations::PlacesOf;
using solibre::fileoperations::ShowsTrash;
using solibre::fileoperations::TrashItems;
using solibre::fileoperations::TrashRecordsFolder;
using solibre::fileoperations::TrashShown;
using solibre::testing::Expect;

const std::string kHome = "/users/user";
const std::string kTrash = kHome + "/library/trash";

constexpr std::size_t kSeven = 7;

void TestThePlacesAreTheHomeFolderAndItsSixFolders() {
  const Places places = PlacesOf(kHome);

  Expect(places.home == kHome);
  Expect(places.trash == kTrash);
  Expect(kPlaces == kSeven);
  Expect(PlacePath(places, 0) == kHome);
  Expect(PlacePath(places, 2) == kHome + "/documents");
  Expect(PlacePath(places, kPlaces - 1) == kHome + "/videos");
}

void TestTheTrashHasItemsAndRecords() {
  const Places places = PlacesOf(kHome);

  Expect(TrashItems(places) == kTrash + "/items");
  Expect(TrashRecordsFolder(places) == kTrash + "/records");
}

void TestTheTrashFolderItsItemsAndWhatIsAtOrBelowItsRecordsShowTheTrash() {
  const Places places = PlacesOf(kHome);

  Expect(ShowsTrash(places, kTrash));
  Expect(ShowsTrash(places, kTrash + "/items"));
  Expect(ShowsTrash(places, kTrash + "/records"));
  Expect(ShowsTrash(places, kTrash + "/records/a.kdl"));
  Expect(ShowsTrash(places, kTrash + "/items/folder"));
  Expect(ShowsTrash(places, kTrash + "/items/folder/deep"));
}

void TestOtherPathsShowNoTrash() {
  const Places places = PlacesOf(kHome);

  Expect(!ShowsTrash(places, kHome));
  Expect(!ShowsTrash(places, kHome + "/library"));
  Expect(!ShowsTrash(places, kTrash + "y"));
  Expect(!ShowsTrash(places, kTrash + "/other"));
  Expect(!ShowsTrash(places, kHome + "/documents"));
}

void TestAPathAtTheTrashItsItemsOrItsRecordsShowsTheItems() {
  const Places places = PlacesOf(kHome);

  Expect(TrashShown(places, kTrash) == kTrash + "/items");
  Expect(TrashShown(places, kTrash + "/items") == kTrash + "/items");
  Expect(TrashShown(places, kTrash + "/records") == kTrash + "/items");
  Expect(TrashShown(places, kTrash + "/records/a.kdl") == kTrash + "/items");
}

void TestAPathBelowTheItemsShowsThatFolder() {
  const Places places = PlacesOf(kHome);

  Expect(TrashShown(places, kTrash + "/items/f") == kTrash + "/items/f");
  Expect(TrashShown(places, kTrash + "/items/f/g") == kTrash + "/items/f/g");
}

void TestAPathOutsideTheTrashShowsItself() {
  const Places places = PlacesOf(kHome);

  Expect(TrashShown(places, kHome + "/documents") == kHome + "/documents");
  Expect(TrashShown(places, kTrash + "/other") == kTrash + "/other");
}

}  // namespace

int main() {
  TestThePlacesAreTheHomeFolderAndItsSixFolders();
  TestTheTrashHasItemsAndRecords();
  TestTheTrashFolderItsItemsAndWhatIsAtOrBelowItsRecordsShowTheTrash();
  TestOtherPathsShowNoTrash();
  TestAPathAtTheTrashItsItemsOrItsRecordsShowsTheItems();
  TestAPathBelowTheItemsShowsThatFolder();
  TestAPathOutsideTheTrashShowsItself();
  return check_status();
}
