// Covers: files-app R8, R19, R20
//
// The sidebar's places and buttons: the display name of each place, and the
// buttons the sidebar is made of from the places, the pinned folders and the
// Trash.
#include <cstddef>
#include <string>
#include <vector>

#include <solibre/file-operations/places.h>
#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"

#include "browse/core/sidebar.h"

namespace {

using solibre::fileoperations::kPlaces;
using solibre::fileoperations::PlacesOf;
using solibre::files::PlaceName;
using solibre::files::SidebarButton;
using solibre::files::SidebarButtons;
using solibre::testing::Expect;

const std::string kHome = "/users/user";
const std::string kTrash = kHome + "/library/trash";

using Pins = std::vector<std::string>;

// The bytes of a long name a button keeps before its ellipsis.
constexpr std::size_t kKeptBytes = 125;

void TestThePlacesAreNamedLikeTheirFolders() {
  Expect(PlaceName(0) == "Home");
  Expect(PlaceName(1) == "Desktop");
  Expect(PlaceName(kPlaces - 1) == "Videos");
  Expect(PlaceName(kPlaces).empty());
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
  TestThePlacesAreNamedLikeTheirFolders();
  TestTheSidebarIsThePlacesWithTheirNamesAndTheFolderIcon();
  TestPinnedFoldersFollowThePlacesByTheirDisplayNames();
  TestAPinThatIsNotValidUtf8OrNotBelowTheHomeFolderIsLeftOut();
  TestAPinnedFoldersLongNameIsCutLikeATitle();
  TestTheTrashPlaceIsLastWhenAskedWithItsIcon();
  return check_status();
}
