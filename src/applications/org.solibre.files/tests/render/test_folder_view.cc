// Covers: text-editor R17, R40
//
// Files' folder list as a view of its own: a sidebar and a content column over
// a `Browser`, which tells its owner of a document's activation, takes the
// keys its owner hands it, and shows its icons from the folder it is given.
#include "browse/folder_view.h"

// jscpd:ignore-start (each test names the symbols it uses)
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../libraries/org.solibre.toolkit/tests/loopback_platform.h"
#include "browse/core/browser.h"
#include "browse/core/places.h"
#include "core/scene_tree.h"
#include "fakes.h"
#include "scene_probes.h"
#include "solibre/toolkit/application.h"
#include "solibre/toolkit/row.h"
#include "solibre/toolkit/types.h"
#include "solibre/toolkit/window.h"

// The keysyms and sizes are the spec's own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::NodeId;
using solibre::display::Tree;
using solibre::files::Browser;
using solibre::files::FolderView;
using solibre::files::PlacesOf;
using solibre::files::testing::ButtonHolding;
using solibre::files::testing::ButtonOf;
using solibre::files::testing::Document;
using solibre::files::testing::FakeClock;
using solibre::files::testing::FakeFolders;
using solibre::files::testing::Folder;
using solibre::files::testing::kHome;
using solibre::files::testing::NameColour;
using solibre::files::testing::RowButton;
using solibre::files::testing::RowTexts;
using solibre::testing::Expect;
using solibre::toolkit::Key;
using solibre::toolkit::testing::JoinedRig;
using solibre::toolkit::testing::StageOptions;
// jscpd:ignore-end

constexpr std::uint32_t kWindow = 1;
constexpr std::uint32_t kDown = 0xff54;
constexpr std::uint32_t kReturn = 0xff0d;
// A folder of icons that is neither the application's bundle folder nor
// Files'.
const std::string kIcons = "/elsewhere/icons";
const std::string kBundle = "/system/current/applications/other.app";

// A window of a row holding a folder view over a fake home folder, with the
// icons only in `kIcons`.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)
struct Rig : JoinedRig {
  explicit Rig(const std::string &icon_folder = kIcons)
      : JoinedRig(StageOptions{1, false, kBundle, 1280, 720}),
        browser(PlacesOf(kHome), folders, clock),
        view(joined.application, browser, icon_folder) {
    auto &icons = joined.loop->IconFiles();
    icons.AddIcon(kIcons, "folder", 16, 0xFF3B95E6);
    icons.AddIcon(kIcons, "document", 16, 0xFF9AA0A6);
    folders.Set(kHome, {Folder("desktop"), Document("notes.txt", 1500),
                        Document("bad-\xFF-name", 12)});
    // The browser read the folder before it had entries: read it again.
    browser.ShowPlace(0);
    joined.loop->WhenIdle([this] { return Worker().Settle(); });
    auto made =
        joined.application.CreateWindow("Pick", {480, 320}, {240, 160}, true);
    Expect(made.has_value());
    window = &made->get();
    auto row = std::make_unique<solibre::toolkit::Row>();
    Expect(row->SetAlign(solibre::toolkit::Align::kStretch).has_value());
    const auto root = window->SetContent(std::move(row));
    Expect(root.has_value());
    Expect(view.Build(root->get()));
    view.OnActivated(
        [this](const std::string &path) { activated.push_back(path); });
    view.OnSelected([this] { ++selections; });
    view.Refresh();
  }

  FakeFolders folders;
  FakeClock clock;
  Browser browser;
  FolderView view;
  solibre::toolkit::Window *window = nullptr;
  std::vector<std::string> activated;
  int selections = 0;
};
// NOLINTEND(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)

// Whether the view asked for an icon file in the folder.
bool Read(const Rig &rig, const std::string &folder) {
  const auto &reads = rig.joined.loop->IconFiles().reads;
  return std::ranges::any_of(reads, [&folder](const std::string &path) {
    return path.starts_with(folder + "/icons/");
  });
}

Key Press(std::uint32_t keysym) {
  Key key;
  key.keysym = keysym;
  key.pressed = true;
  return key;
}

// Covers: text-editor R17: the sidebar's seven icons come from the folder the
// view is given.
void TestTheIconsComeFromTheFolderTheViewIsGiven() {
  Rig rig;
  rig.Loop().Then([&rig] {
    Expect(Read(rig, kIcons));
    Expect(!Read(rig, kBundle));
  });
  rig.RunWithNothingRejected();

  Rig other("/no/icons/here");
  other.Loop().Then([&other] {
    Expect(Read(other, "/no/icons/here"));
    Expect(!Read(other, kIcons));
  });
  other.RunWithNothingRejected();
}

// Covers: text-editor R17: Enter on a selected document tells the owner its
// path and shows no folder; on a folder it shows the folder and tells nobody.
void TestEnterOnADocumentTellsTheOwnerItsPath() {
  Rig rig;
  rig.Loop().Then([&rig] {
    rig.browser.Click(2, 1);
    rig.view.OnKey(Press(kReturn));
  });
  rig.Loop().Then([&rig] {
    Expect(rig.activated == std::vector<std::string>{kHome + "/notes.txt"});
    Expect(rig.browser.Path() == kHome);

    rig.browser.Click(0, 1);
    rig.view.OnKey(Press(kReturn));
  });
  rig.Loop().Then([&rig] {
    Expect(rig.activated.size() == 1);
    Expect(rig.browser.Path() == kHome + "/desktop");
  });
  rig.RunWithNothingRejected();
}

// Covers: text-editor R17: a document whose path isn't valid UTF-8 tells
// nobody, and a key release or an unknown key does nothing.
void TestABadNameAndOtherKeysTellNobody() {
  Rig rig;
  rig.Loop().Then([&rig] {
    rig.browser.Click(1, 1);
    rig.view.OnKey(Press(kReturn));
    Key release = Press(kReturn);
    release.pressed = false;
    rig.browser.Click(2, 1);
    rig.view.OnKey(release);
    rig.view.OnKey(Press(0x61));
  });
  rig.Loop().Then([&rig] { Expect(rig.activated.empty()); });
  rig.RunWithNothingRejected();
}

// Covers: text-editor R17: Down moves the selection.
void TestDownMovesTheSelection() {
  Rig rig;
  rig.Loop().Then([&rig] {
    rig.view.OnKey(Press(kDown));
    Expect(rig.browser.SelectedRow() == std::optional<std::size_t>(0));
    rig.view.OnKey(Press(kDown));
    Expect(rig.browser.SelectedRow() == std::optional<std::size_t>(1));
  });
  rig.RunWithNothingRejected();
}

// Covers: text-editor R26: the owner is told after each change of the
// selection by a key, by Enter and by a folder shown, which clears it.
void TestTheOwnerIsToldWhenTheSelectionMayHaveChanged() {
  Rig rig;
  rig.Loop().Then([&rig] {
    const int before = rig.selections;
    rig.view.OnKey(Press(kDown));
    Expect(rig.selections == before + 1);
    rig.view.OnKey(Press(kReturn));
    // `desktop`, the first row, was opened: the view is refreshed after this
    // handler.
    Expect(rig.selections == before + 1);
  });
  rig.Loop().Then([&rig] {
    Expect(rig.browser.Path() == kHome + "/desktop");
    const int before = rig.selections;
    rig.view.Refresh();
    Expect(rig.selections == before + 1);
  });
  rig.RunWithNothingRejected();
}

// The committed scene of the view's window.
const Tree &SceneOf(const Rig &rig) {
  return rig.Loop().Mirror().Committed(kWindow)->tree;
}

// Covers: text-editor R17: the sidebar holds the seven places in order, and
// the shown place's button has the selected fill.
void TestTheSidebarHoldsTheSevenPlacesAndFillsTheShownOne() {
  Rig rig;
  rig.Loop().Then([&rig] {
    rig.folders.Set(kHome + "/pictures", {});
    rig.browser.ShowPlace(5);
    rig.view.Refresh();
    rig.joined.application.Post([] {});
  });
  rig.Loop().Then([&rig] {
    NodeId before = 0;
    for (std::size_t place = 0; place < solibre::files::kPlaces; ++place) {
      const std::string name = solibre::files::PlaceName(place);
      const NodeId button = ButtonHolding(SceneOf(rig), name);
      Expect(button > before);
      before = button;
      Expect(ButtonOf(SceneOf(rig), button).container.fill ==
             (place == 5 ? "sidebar.item.fill.selected" : "sidebar.item"));
    }
  });
  rig.RunWithNothingRejected();
}

// Presses down, then posts a no-op so the loop runs the work it caused.
void PressDown(Rig &rig) {
  rig.view.OnKey(Press(kDown));
  rig.joined.application.Post([] {});
}

// What a row's button is filled with, and the colour of its name.
void ExpectRowFill(const Tree &scene, std::uint32_t row,
                   const std::string &fill) {
  Expect(ButtonOf(scene, RowButton(scene, row)).container.fill == fill);
}

void ExpectRowColour(const Tree &scene, std::uint32_t row,
                     const std::string &colour) {
  Expect(NameColour(scene, RowButton(scene, row)) == colour);
}

void ExpectRow(const Tree &scene, std::uint32_t row, const std::string &fill,
               const std::string &colour) {
  ExpectRowFill(scene, row, fill);
  ExpectRowColour(scene, row, colour);
}

// Covers: text-editor R17: a row shows its name, kind and size, and a
// selection restyles the rows it leaves and takes in place.
void TestARowShowsItsPartsAndASelectionRestylesTwoRows() {
  Rig rig;
  rig.Loop().Then([] {});
  rig.Loop().Then([&rig] {
    const Tree &scene = SceneOf(rig);
    Expect(RowTexts(scene, RowButton(scene, 0)) ==
           std::vector<std::string>{"desktop", "Folder", "\xE2\x80\x94"});
    Expect(RowTexts(scene, RowButton(scene, 2)) ==
           std::vector<std::string>{"notes.txt", "Document", "1.5 KB"});
    PressDown(rig);
  });
  rig.Loop().Then([&rig] {
    const Tree &scene = SceneOf(rig);
    ExpectRow(scene, 0, "list.row.fill.selected", "list.row.text.selected");
    ExpectRowFill(scene, 1, "list.row.fill");
    PressDown(rig);
  });
  rig.Loop().Then([&rig] {
    const Tree &scene = SceneOf(rig);
    ExpectRow(scene, 0, "list.row.fill", "text.body");
    ExpectRowColour(scene, 1, "list.row.text.selected");
  });
  rig.RunWithNothingRejected();
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestTheSidebarHoldsTheSevenPlacesAndFillsTheShownOne();
  TestARowShowsItsPartsAndASelectionRestylesTwoRows();
  TestTheIconsComeFromTheFolderTheViewIsGiven();
  TestEnterOnADocumentTellsTheOwnerItsPath();
  TestABadNameAndOtherKeysTellNobody();
  TestDownMovesTheSelection();
  TestTheOwnerIsToldWhenTheSelectionMayHaveChanged();
  return check_status();
}
