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

#include <solibre/file-chooser/reach.h>
#include <solibre/file-chooser/sidebar.h>
#include "../support/fakes.h"

namespace {

using solibre::filechooser::Extent;
using solibre::filechooser::PlaceName;
using solibre::filechooser::Reach;
using solibre::filechooser::SidebarButton;
using solibre::filechooser::SidebarButtons;
using solibre::filechooser::testing::kHomeOnly;
using solibre::filechooser::testing::kHomeWithTrash;
using solibre::filechooser::testing::kWholeWithTrash;
using solibre::fileoperations::kPlaces;
using solibre::fileoperations::PlacesOf;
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

void TestTheSidebarIsThePlacesWithTheirNamesAndTheirRole() {
  const std::vector<SidebarButton> buttons =
      SidebarButtons(PlacesOf(kHome), {}, kHomeOnly);

  Expect(buttons.size() == kPlaces);
  Expect(buttons.at(0).label == "Home");
  Expect(buttons.at(0).folder == kHome);
  Expect(buttons.at(0).role == SidebarButton::Role::kPlace);
  Expect(buttons.at(3).label == "Downloads");
  Expect(buttons.at(3).folder == kHome + "/downloads");
}

void TestPinnedFoldersFollowThePlacesByTheirDisplayNames() {
  const std::vector<SidebarButton> buttons = SidebarButtons(
      PlacesOf(kHome), Pins{kHome + "/work", kHome + "/a/deep"}, kHomeOnly);

  Expect(buttons.size() == kPlaces + 2);
  Expect(buttons.at(kPlaces).label == "work");
  Expect(buttons.at(kPlaces).folder == kHome + "/work");
  Expect(buttons.at(kPlaces).role == SidebarButton::Role::kPinned);
  Expect(buttons.at(kPlaces + 1).label == "deep");
}

void TestAPinThatIsNotValidUtf8OrNotBelowTheHomeFolderIsLeftOut() {
  const std::vector<SidebarButton> buttons =
      SidebarButtons(PlacesOf(kHome),
                     Pins{kHome + "/bad\xFF", "/elsewhere/dir", kHome,
                          "/users/userx/a", kHome + "/ok"},
                     kHomeOnly);

  Expect(buttons.size() == kPlaces + 1);
  Expect(buttons.at(kPlaces).folder == kHome + "/ok");
}

void TestAPinnedFoldersLongNameIsCutLikeATitle() {
  const std::string name(200, 'n');

  const std::vector<SidebarButton> buttons =
      SidebarButtons(PlacesOf(kHome), Pins{kHome + "/" + name}, kHomeOnly);

  Expect(buttons.at(kPlaces).label ==
         std::string(kKeptBytes, 'n') + "\xE2\x80\xA6");
}

void TestTheTrashPlaceIsLastWhenAskedWithItsRole() {
  const std::vector<SidebarButton> buttons =
      SidebarButtons(PlacesOf(kHome), Pins{kHome + "/work"}, kHomeWithTrash);

  Expect(buttons.size() == kPlaces + 2);
  Expect(buttons.back().label == "Trash");
  Expect(buttons.back().folder == kTrash + "/items");
  Expect(buttons.back().role == SidebarButton::Role::kTrash);
}

// Covers: files-whole-filesystem R4, R8: at the whole extent Computer comes
// first, and every printable pin is shown; at the home extent a pin outside
// the home folder is left out. The Trash comes with its reach at both.
void TestTheWholeExtentHasComputerFirstAndEveryPrintablePin() {
  const std::string root(1, '/');
  const Pins pins{"/system", kHome + "/work", kHome + "/bad\xFF"};

  const std::vector<SidebarButton> buttons =
      SidebarButtons(PlacesOf(kHome), pins, kWholeWithTrash);

  Expect(buttons.size() == 1 + kPlaces + 2 + 1);
  Expect(buttons.at(0).label == "Computer");
  Expect(buttons.at(0).folder == root);
  Expect(buttons.at(0).role == SidebarButton::Role::kPlace);
  Expect(buttons.at(1).label == "Home");
  Expect(buttons.at(1 + kPlaces).folder == "/system");
  Expect(buttons.at(1 + kPlaces).label == "system");
  Expect(buttons.at(1 + kPlaces).role == SidebarButton::Role::kPinned);
  Expect(buttons.at(1 + kPlaces + 1).folder == kHome + "/work");
  Expect(buttons.back().role == SidebarButton::Role::kTrash);
}

void TestTheHomeExtentHasNoComputerAndOnlyPinsBelowHome() {
  const std::vector<SidebarButton> buttons = SidebarButtons(
      PlacesOf(kHome), Pins{"/system", kHome + "/work"}, kHomeWithTrash);

  Expect(buttons.size() == kPlaces + 1 + 1);
  Expect(buttons.at(0).label == "Home");
  Expect(buttons.at(kPlaces).folder == kHome + "/work");
}

void TestTheWholeExtentWithoutTheTrashHasNoTrashButton() {
  const Reach whole{.extent = Extent::kWhole, .with_trash = false};

  const std::vector<SidebarButton> buttons =
      SidebarButtons(PlacesOf(kHome), {}, whole);

  Expect(buttons.size() == 1 + kPlaces);
  Expect(buttons.back().role != SidebarButton::Role::kTrash);
}

}  // namespace

int main() {
  TestThePlacesAreNamedLikeTheirFolders();
  TestTheSidebarIsThePlacesWithTheirNamesAndTheirRole();
  TestPinnedFoldersFollowThePlacesByTheirDisplayNames();
  TestAPinThatIsNotValidUtf8OrNotBelowTheHomeFolderIsLeftOut();
  TestAPinnedFoldersLongNameIsCutLikeATitle();
  TestTheTrashPlaceIsLastWhenAskedWithItsRole();
  TestTheWholeExtentHasComputerFirstAndEveryPrintablePin();
  TestTheHomeExtentHasNoComputerAndOnlyPinsBelowHome();
  TestTheWholeExtentWithoutTheTrashHasNoTrashButton();
  return check_status();
}
