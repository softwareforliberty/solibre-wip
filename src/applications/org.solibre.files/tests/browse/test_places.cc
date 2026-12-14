// Covers: files-app R8, R19, R20
//
// The sidebar's places and the Trash's folders: where each place is, which
// paths show the Trash and the folder each shows, and the buttons the sidebar
// is made of from the places, the pinned folders and the Trash.
#include <cstddef>
#include <string>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "browse/core/places.h"

namespace {

using solibre::files::kPlaces;
using solibre::files::PlaceName;
using solibre::files::PlacePath;
using solibre::files::Places;
using solibre::files::PlacesOf;
using solibre::files::ShowsTrash;
using solibre::files::SidebarButton;
using solibre::files::SidebarButtons;
using solibre::files::TrashItems;
using solibre::files::TrashRecordsFolder;
using solibre::files::TrashShown;
using solibre::testing::Expect;

const std::string kHome = "/users/user";
const std::string kTrash = kHome + "/library/trash";

using Pins = std::vector<std::string>;

constexpr std::size_t kSeven = 7;
// The bytes of a long name a button keeps before its ellipsis.
constexpr std::size_t kKeptBytes = 125;

void TestThePlacesAreTheHomeFolderAndItsSixFolders() {
  const Places places = PlacesOf(kHome);

  Expect(places.home == kHome);
  Expect(places.trash == kTrash);
  Expect(kPlaces == kSeven);
  Expect(PlaceName(0) == "Home");
  Expect(PlaceName(1) == "Desktop");
  Expect(PlaceName(kPlaces - 1) == "Videos");
  Expect(PlaceName(kPlaces).empty());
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

void TestTheSidebarIsThePlacesWithTheirNamesAndTheFolderIcon() {
  const std::vector<SidebarButton> buttons =
      SidebarButtons(PlacesOf(kHome), {}, false);

  Expect(buttons.size() == kPlaces);
  Expect(buttons.at(0).label == "Home");
  Expect(buttons.at(0).folder == kHome);
  Expect(buttons.at(0).icon == "folder");
  Expect(buttons.at(0).role == SidebarButton::Role::kPlace);
  Expect(buttons.at(3).label == "Downloads");
  Expect(buttons.at(3).folder == kHome + "/downloads");
}

void TestPinnedFoldersFollowThePlacesByTheirDisplayNames() {
  const std::vector<SidebarButton> buttons = SidebarButtons(
      PlacesOf(kHome), Pins{kHome + "/work", kHome + "/a/deep"}, false);

  Expect(buttons.size() == kPlaces + 2);
  Expect(buttons.at(kPlaces).label == "work");
  Expect(buttons.at(kPlaces).folder == kHome + "/work");
  Expect(buttons.at(kPlaces).icon == "folder");
  Expect(buttons.at(kPlaces).role == SidebarButton::Role::kPinned);
  Expect(buttons.at(kPlaces + 1).label == "deep");
}

void TestAPinThatIsNotValidUtf8OrNotBelowTheHomeFolderIsLeftOut() {
  const std::vector<SidebarButton> buttons =
      SidebarButtons(PlacesOf(kHome),
                     Pins{kHome + "/bad\xFF", "/elsewhere/dir", kHome,
                          "/users/userx/a", kHome + "/ok"},
                     false);

  Expect(buttons.size() == kPlaces + 1);
  Expect(buttons.at(kPlaces).folder == kHome + "/ok");
}

void TestAPinnedFoldersLongNameIsCutLikeATitle() {
  const std::string name(200, 'n');

  const std::vector<SidebarButton> buttons =
      SidebarButtons(PlacesOf(kHome), Pins{kHome + "/" + name}, false);

  Expect(buttons.at(kPlaces).label ==
         std::string(kKeptBytes, 'n') + "\xE2\x80\xA6");
}

void TestTheTrashPlaceIsLastWhenAskedWithItsIcon() {
  const std::vector<SidebarButton> buttons =
      SidebarButtons(PlacesOf(kHome), Pins{kHome + "/work"}, true);

  Expect(buttons.size() == kPlaces + 2);
  Expect(buttons.back().label == "Trash");
  Expect(buttons.back().icon == "trash");
  Expect(buttons.back().folder == kTrash + "/items");
  Expect(buttons.back().role == SidebarButton::Role::kTrash);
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
  TestTheSidebarIsThePlacesWithTheirNamesAndTheFolderIcon();
  TestPinnedFoldersFollowThePlacesByTheirDisplayNames();
  TestAPinThatIsNotValidUtf8OrNotBelowTheHomeFolderIsLeftOut();
  TestAPinnedFoldersLongNameIsCutLikeATitle();
  TestTheTrashPlaceIsLastWhenAskedWithItsIcon();
  return check_status();
}
