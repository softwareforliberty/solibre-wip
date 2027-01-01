// Covers: text-editor R17, R40; file-libraries R12; files-whole-filesystem R4
//
// The folder list as a view of its own: a sidebar and a content column over a
// `Browser`, which tells its owner of a document's activation, takes the keys
// its owner hands it, and shows its stock icons from the icon theme.
#include <solibre/file-chooser/folder_view.h>
#include <solibre/file-chooser/sidebar.h>
#include <solibre/file-operations/places.h>
#include <solibre/file-operations/ports.h>

// jscpd:ignore-start (each test names the symbols it uses)
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include <solibre/file-chooser/browser.h>
#include <solibre/file-chooser/list_selection.h>
#include <solibre/file-chooser/listing.h>
#include <solibre/file-chooser/reach.h>
#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../../tests/support/cxx/scene_probes.h"
#include "../../../org.solibre.toolkit/tests/loopback_platform.h"
#include "../support/fakes.h"
#include "core/layout.h"
#include "core/scene_tree.h"
#include "drawing/geometry.h"
#include "protocol/app.h"
#include "protocol/worker.h"
#include "solibre/toolkit/application.h"
#include "solibre/toolkit/label.h"
#include "solibre/toolkit/row.h"
#include "solibre/toolkit/text_field.h"
#include "solibre/toolkit/types.h"
#include "solibre/toolkit/window.h"

// The keysyms and sizes are the spec's own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::NodeId;
using solibre::display::SizeD;
namespace app = solibre::display::protocol::app;
using solibre::display::Tree;
using solibre::filechooser::Browser;
using solibre::filechooser::FolderView;
using solibre::filechooser::ListSelection;
using solibre::filechooser::Reach;
using solibre::filechooser::testing::AddKindIcon;
using solibre::filechooser::testing::Document;
using solibre::filechooser::testing::FakeFolders;
using solibre::filechooser::testing::Folder;
using solibre::filechooser::testing::kHome;
using solibre::filechooser::testing::kHomeOnly;
using solibre::filechooser::testing::kHomeWithTrash;
using solibre::filechooser::testing::kWholeWithTrash;
using solibre::fileoperations::PlacesOf;
using solibre::testing::ButtonHolding;
using solibre::testing::ButtonOf;
using solibre::testing::Expect;
using solibre::testing::ListOf;
using solibre::testing::NameColour;
using solibre::testing::RowButton;
using solibre::testing::RowTexts;
using solibre::toolkit::Key;
using solibre::toolkit::testing::BoxOf;
using solibre::toolkit::testing::Click;
using solibre::toolkit::testing::JoinedRig;
using solibre::toolkit::testing::LastSent;
using solibre::toolkit::testing::Sent;
using solibre::toolkit::testing::StageOptions;
// jscpd:ignore-end
// jscpd:ignore-start (rigs, clicks and scene checks the render tests share)

constexpr std::uint32_t kWindow = 1;
constexpr std::uint32_t kDown = 0xff54;
constexpr std::uint32_t kUp = 0xff52;
constexpr std::uint32_t kTab = 0xff09;
constexpr std::uint32_t kReturn = 0xff0d;
// The folder of the application's own bundle, which holds no kind icons.
const std::string kBundle = "/system/current/applications/other.app";

// A window of a row holding a folder view over a fake home folder, with the
// kind icons in the default theme alone.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)
struct Rig : JoinedRig {
  explicit Rig(FolderView::Features features = {}, Reach reach = kHomeOnly)
      : JoinedRig(StageOptions{.scale = 1,
                               .desktop = false,
                               .bundle = kBundle,
                               .screen_width = 1280,
                               .screen_height = 720}),
        browser(PlacesOf(kHome), folders, selection, reach),
        view(joined.application, browser, selection, features,
             [this] { ++turns; }) {
    auto &icons = joined.loop->IconFiles();
    AddKindIcon(icons, "folder");
    AddKindIcon(icons, "document");
    folders.Set(kHome,
                {Folder("desktop"), Document("notes.txt", 1500),
                 Document("bad-\xFF-name", 12), Document("photo.PNG", 90000)});
    // The browser read the folder before it had entries: read it again.
    browser.ShowFolder(kHome);
    joined.loop->WhenIdle([this] { return Worker().Settle(); });
    auto made = joined.application.CreateWindow(
        "Pick", {.width = 480, .height = 320},
        {.minimum = {.width = 240, .height = 160}});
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
  ListSelection selection;
  Browser browser;
  FolderView view;
  solibre::toolkit::Window *window = nullptr;
  std::vector<std::string> activated;
  int selections = 0;
  int turns = 0;
};
// NOLINTEND(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)

// Whether the view asked for an icon file in the folder.
bool Read(const Rig &rig, const std::string &folder) {
  const auto &reads = rig.joined.loop->IconFiles().reads;
  return std::ranges::any_of(reads, [&folder](const std::string &path) {
    return path.starts_with(folder + "/");
  });
}

// Whether the view asked for the stock icon `name` in the folder.
bool ReadIcon(const Rig &rig, const std::string &folder,
              const std::string &name) {
  const auto &reads = rig.joined.loop->IconFiles().reads;
  return std::ranges::any_of(reads, [&](const std::string &path) {
    return path.starts_with(folder + "/" + name + "-");
  });
}

// The folder of the default theme, where the rig keeps the kind icons.
const std::string &DefaultTheme(const Rig &rig) {
  return rig.joined.loop->IconFiles().default_theme;
}

Key Press(std::uint32_t keysym) {
  Key key;
  key.keysym = keysym;
  key.pressed = true;
  return key;
}

// Covers: file-libraries R12, R31: the view is given no icons folder: its icons
// are stock icons, which the toolkit reads from the theme and then from the
// default theme, and never from the application's own bundle.
void TestTheIconsComeFromTheTheme() {
  Rig rig;
  rig.Loop().Then([&rig] {
    Expect(Read(rig, rig.joined.loop->IconFiles().theme));
    Expect(Read(rig, DefaultTheme(rig)));
    Expect(!Read(rig, kBundle));
  });
  rig.RunWithNothingRejected();
}

// Covers: text-editor R17: Enter on a selected document tells the owner its
// path and shows no folder; on a folder it shows the folder and tells nobody.
void TestEnterOnADocumentTellsTheOwnerItsPath() {
  Rig rig;
  rig.Loop().Then([&rig] {
    rig.browser.Click(2, 1);
    rig.view.OnKey(Press(kReturn), true);
  });
  rig.Loop().Then([&rig] {
    Expect(rig.activated == std::vector<std::string>{kHome + "/notes.txt"});
    Expect(rig.browser.Path() == kHome);

    rig.browser.Click(0, 1);
    rig.view.OnKey(Press(kReturn), true);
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
    rig.view.OnKey(Press(kReturn), true);
    Key release = Press(kReturn);
    release.pressed = false;
    rig.browser.Click(2, 1);
    rig.view.OnKey(release, true);
    rig.view.OnKey(Press(0x61), true);
  });
  rig.Loop().Then([&rig] { Expect(rig.activated.empty()); });
  rig.RunWithNothingRejected();
}

// Covers: text-editor R17: Down moves the selection.
void TestDownMovesTheSelection() {
  Rig rig;
  rig.Loop().Then([&rig] {
    rig.view.OnKey(Press(kDown), true);
    Expect(rig.browser.SelectedRow() == std::optional<std::size_t>(0));
    rig.view.OnKey(Press(kDown), true);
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
    rig.view.OnKey(Press(kDown), true);
    Expect(rig.selections == before + 1);
    rig.view.OnKey(Press(kReturn), true);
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
    Expect(rig.browser.ShowFolder(kHome + "/pictures"));
    rig.view.Refresh();
    rig.joined.application.Post([] {});
  });
  rig.Loop().Then([&rig] {
    NodeId before = 0;
    for (std::size_t place = 0; place < solibre::fileoperations::kPlaces;
         ++place) {
      const std::string name = solibre::filechooser::PlaceName(place);
      const NodeId button = ButtonHolding(SceneOf(rig), name);
      Expect(button > before);
      before = button;
      Expect(ButtonOf(SceneOf(rig), button).container.fill ==
             (place == 5 ? "sidebar.item.fill.selected" : "sidebar.item"));
    }
  });
  rig.RunWithNothingRejected();
}

// Covers: files-whole-filesystem R4: at the whole extent the Computer button
// comes first, and has the selected fill while `/` is shown, and no other
// place has.
void TestComputerIsSelectedWhileTheRootIsShown() {
  Rig rig({}, kWholeWithTrash);
  rig.Loop().Then([&rig] {
    rig.folders.Set(std::string(1, '/'), {Folder("system")});
    Expect(rig.browser.ShowFolder(std::string(1, '/')));
    rig.view.Refresh();
    rig.joined.application.Post([] {});
  });
  rig.Loop().Then([&rig] {
    const NodeId computer = ButtonHolding(SceneOf(rig), "Computer");
    Expect(computer != 0);
    Expect(computer < ButtonHolding(SceneOf(rig), "Home"));
    Expect(ButtonOf(SceneOf(rig), computer).container.fill ==
           "sidebar.item.fill.selected");
    Expect(ButtonOf(SceneOf(rig), ButtonHolding(SceneOf(rig), "Home"))
               .container.fill == "sidebar.item");
  });
  rig.RunWithNothingRejected();
}

// Covers: files-app R25: a row shows the icon of its kind: a text file the
// `text` icon, an image the `image` icon, a file of no listed extension and a
// folder their own, from the default theme.
void TestARowShowsTheIconOfItsKind() {
  Rig rig;
  rig.Loop().Then([] {});
  rig.Loop().Then([&rig] {
    Expect(ReadIcon(rig, DefaultTheme(rig), "folder"));
    Expect(ReadIcon(rig, DefaultTheme(rig), "text"));
    Expect(ReadIcon(rig, DefaultTheme(rig), "image"));
    Expect(ReadIcon(rig, DefaultTheme(rig), "document"));
    Expect(!ReadIcon(rig, DefaultTheme(rig), "pdf"));
  });
  rig.RunWithNothingRejected();
}

// A click on the middle of a node, which is below no list.
void ClickNode(Rig &rig, NodeId node) {
  Expect(node != 0);
  const auto layout =
      rig.Worker().Laid(SceneOf(rig), SizeD{.width = 480, .height = 320});
  Click(rig.Worker(), BoxOf(layout, node), kWindow);
}

// The texts of the header: those of its buttons, which are below no list.
std::vector<std::string> HeaderTexts(const Tree &scene) {
  std::vector<std::string> texts;
  for (const NodeId id : scene.Ids()) {
    const auto *text = solibre::testing::TextOf(*scene.Find(id));
    if (text != nullptr && !solibre::testing::InList(scene, id) &&
        solibre::testing::ButtonAbove(scene, id) != 0 &&
        (text->text.starts_with("Name") || text->text.starts_with("Kind") ||
         text->text.starts_with("Size") ||
         text->text.starts_with("Modified"))) {
      texts.push_back(text->text);
    }
  }
  return texts;
}

// Covers: files-app R21, R23: the header's buttons are Name, Kind and Size,
// and Modified when the view is asked for it; the sorted column ends ` \u2191`
// or ` \u2193`, and a click sorts, and on the sorted column reverses.
void TestTheHeaderButtonsSortAndShowTheSortedColumn() {
  const std::string up = " \xE2\x86\x91";
  const std::string down = " \xE2\x86\x93";
  Rig plain;
  plain.Loop().Then([&plain] {
    Expect(HeaderTexts(SceneOf(plain)) ==
           std::vector<std::string>{"Name" + std::string(" \xE2\x86\x91"),
                                    "Kind", "Size"});
  });
  plain.RunWithNothingRejected();

  Rig rig({.modified_column = true});
  rig.Loop().Then([&rig, &up] {
    Expect(HeaderTexts(SceneOf(rig)) ==
           std::vector<std::string>{"Name" + up, "Kind", "Size", "Modified"});
    ClickNode(rig, ButtonHolding(SceneOf(rig), "Size"));
  });
  rig.Loop().Then([&rig, &up] {
    Expect(rig.turns > 0);
    Expect(rig.browser.Options().column == solibre::filechooser::Column::kSize);
    Expect(HeaderTexts(SceneOf(rig)) ==
           std::vector<std::string>{"Name", "Kind", "Size" + up, "Modified"});
    ClickNode(rig, ButtonHolding(SceneOf(rig), "Size" + up));
    rig.joined.application.Post([] {});
  });
  rig.Loop().Then([&rig, &down] {
    Expect(rig.browser.Options().descending);
    Expect(HeaderTexts(SceneOf(rig)) ==
           std::vector<std::string>{"Name", "Kind", "Size" + down, "Modified"});
  });
  rig.RunWithNothingRejected();
}

// Covers: files-app R23, R27: with the Modified column a row ends with the
// entry's own modified time, and `\u2014` when it can't be read; a folder's
// Size is its count of items, read when its row is built.
void TestRowsShowTheModifiedColumnAndFolderCounts() {
  Rig rig({.modified_column = true});
  rig.Loop().Then([&rig] {
    rig.folders.Set(kHome + "/desktop", {Document("a", 1), Document("b", 2)});
    auto entries = std::vector<solibre::fileoperations::Entry>{
        Folder("desktop"), Document("notes.txt", 1500)};
    entries.at(1).modified = 86400 + 9 * 3600 + 30 * 60;
    rig.folders.Set(kHome, entries);
    rig.browser.Reload();
    rig.view.Refresh();
    rig.joined.application.Post([] {});
  });
  rig.Loop().Then([&rig] {
    const Tree &scene = SceneOf(rig);
    Expect(RowTexts(scene, RowButton(scene, 0)) ==
           std::vector<std::string>{"desktop", "Folder", "2 items",
                                    "\xE2\x80\x94"});
    Expect(RowTexts(scene, RowButton(scene, 1)) ==
           std::vector<std::string>{"notes.txt", "Text", "1.5 KB",
                                    "1970-01-02 09:30"});
  });
  rig.RunWithNothingRejected();
}

// Covers: files-app R8, R30: an empty Trash and a filter nothing matches show
// their words in the list's place.
void TestTheMessagesTakeTheListsPlace() {
  Rig rig({}, kHomeWithTrash);
  rig.Loop().Then([&rig] {
    rig.folders.Set(solibre::fileoperations::TrashItems(
                        solibre::fileoperations::PlacesOf(kHome)),
                    {});
    Expect(rig.browser.ShowFolder(solibre::fileoperations::TrashItems(
        solibre::fileoperations::PlacesOf(kHome))));
    rig.view.Refresh();
    rig.joined.application.Post([] {});
  });
  rig.Loop().Then([&rig] {
    Expect(
        solibre::testing::TextsOf(SceneOf(rig), "The Trash is empty").size() ==
        1);
    Expect(ListOf(SceneOf(rig)) == 0);
    Expect(rig.browser.ShowFolder(kHome));
    rig.browser.SetFilter("zzz");
    rig.view.Refresh();
    rig.joined.application.Post([] {});
  });
  rig.Loop().Then([&rig] {
    Expect(solibre::testing::TextsOf(SceneOf(rig), "No items match").size() ==
           1);
  });
  rig.RunWithNothingRejected();
}

// Whether a scroll view is above the node.
bool InScrollView(const Tree &scene, NodeId node) {
  for (NodeId at = node; at != 0; at = scene.Find(at)->parent) {
    if (std::holds_alternative<solibre::display::ScrollProps>(
            scene.Find(at)->props)) {
      return true;
    }
  }
  return false;
}

// Covers: files-app R8, R19, R20: the sidebar holds the places, then the
// pinned folders, then the Trash when asked, in a scroll view; a click on a
// pinned folder or the Trash shows it, and its button takes the fill.
void TestTheSidebarHoldsPinsAndTheTrashInAScrollView() {
  Rig rig({}, kHomeWithTrash);
  rig.Loop().Then([&rig] {
    const std::string trash = solibre::fileoperations::TrashItems(
        solibre::fileoperations::PlacesOf(kHome));
    rig.folders.Set(trash, {});
    rig.folders.Set(kHome + "/projects", {Document("x", 1)});
    rig.browser.SetPins({kHome + "/projects"});
    rig.view.RebuildSidebar();
    rig.joined.application.Post([] {});
  });
  rig.Loop().Then([&rig] {
    const Tree &scene = SceneOf(rig);
    NodeId before = 0;
    for (const char *name : {"Home", "Videos", "projects", "Trash"}) {
      const NodeId button = ButtonHolding(scene, name);
      Expect(button > before);
      Expect(InScrollView(scene, button));
      before = button;
    }
    Expect(ReadIcon(rig, DefaultTheme(rig), "trash"));
    ClickNode(rig, ButtonHolding(scene, "projects"));
  });
  rig.Loop().Then([&rig] {
    Expect(rig.browser.Path() == kHome + "/projects");
    Expect(rig.turns > 0);
    const Tree &scene = SceneOf(rig);
    Expect(ButtonOf(scene, ButtonHolding(scene, "projects")).container.fill ==
           "sidebar.item.fill.selected");
    Expect(ButtonOf(scene, ButtonHolding(scene, "Home")).container.fill ==
           "sidebar.item");
    ClickNode(rig, ButtonHolding(scene, "Trash"));
  });
  rig.Loop().Then([&rig] {
    Expect(rig.browser.ShowsTrash());
    const Tree &scene = SceneOf(rig);
    Expect(ButtonOf(scene, ButtonHolding(scene, "Trash")).container.fill ==
           "sidebar.item.fill.selected");
  });
  rig.RunWithNothingRejected();

  Rig plain;
  plain.Loop().Then(
      [&plain] { Expect(ButtonHolding(SceneOf(plain), "Trash") == 0); });
  plain.RunWithNothingRejected();
}

// A click on a row's button, which is placed from the list's frame.
void ClickRow(Rig &rig, std::uint32_t row, std::uint64_t time_ms = 0) {
  const Tree &scene = SceneOf(rig);
  const NodeId button = RowButton(scene, row);
  Expect(button != 0);
  const auto layout =
      rig.Worker().Laid(scene, SizeD{.width = 480, .height = 320});
  auto box = BoxOf(layout, button);
  const auto list = BoxOf(layout, ListOf(scene));
  box.x += list.x;
  box.y += list.y;
  Click(rig.Worker(), box, kWindow, time_ms * 1000);
}

// Fills the home folder with `count` documents named f0, f1 and on.
void FillHome(Rig &rig, std::size_t count) {
  rig.folders.Set(kHome, solibre::filechooser::testing::Numbered(count));
  rig.browser.Reload();
  rig.view.Refresh();
  rig.joined.application.Post([] {});
}

namespace worker_if = solibre::display::protocol::worker;

// A press the window hears, as the worker gives it to the app.
void PressOnWorker(Rig &rig, std::uint32_t keysym,
                   const std::string &text = "") {
  Expect(rig.Worker()
             .Core()
             .OnCore(worker_if::Key{.window = kWindow,
                                    .keysym = keysym,
                                    .text = text,
                                    .pressed = true})
             .has_value());
}

// Covers: toolkit-showcase R35, R36: Down and Up in the sidebar select the next
// and previous place and show its folder, as a click on it does.
void TestTheSidebarsKeysShowThePlaceTheySelect() {
  Rig rig;
  const std::string documents = kHome + "/documents";
  const std::string desktop = kHome + "/desktop";
  rig.Loop().Then([&rig, &documents, &desktop] {
    rig.folders.Set(documents, {});
    rig.folders.Set(desktop, {});
    Expect(rig.Worker()
               .Core()
               .OnCore(worker_if::Focus{.window = kWindow, .focused = true})
               .has_value());
    ClickNode(rig, ButtonHolding(SceneOf(rig), "Desktop"));
  });
  rig.Loop().Then([&rig, &desktop] {
    Expect(rig.browser.Path() == desktop);
    // Tab takes the focus to the sidebar, the first stop of the window.
    PressOnWorker(rig, kTab);
  });
  rig.Loop().Then([&rig] { PressOnWorker(rig, kDown); });
  rig.Loop().Then([&rig, &documents] {
    Expect(rig.browser.Path() == documents);
    const Tree &scene = SceneOf(rig);
    Expect(ButtonOf(scene, ButtonHolding(scene, "Documents")).container.fill ==
           "sidebar.item.fill.selected");
    PressOnWorker(rig, kUp);
  });
  rig.Loop().Then([&rig, &desktop] { Expect(rig.browser.Path() == desktop); });
  rig.RunWithNothingRejected();
}

// Covers: toolkit-showcase R37, R8: a pin removed above the shown folder
// leaves the shown folder's row selected, and no other.
void TestAPinRemovedAboveTheShownFolderKeepsItsRowSelected() {
  Rig rig;
  const std::string first = kHome + "/alpha";
  const std::string second = kHome + "/beta";
  const std::string third = kHome + "/gamma";
  rig.Loop().Then([&rig, &first, &second, &third] {
    for (const std::string &each : {first, second, third}) {
      rig.folders.Set(each, {});
    }
    rig.browser.SetPins({first, second, third});
    rig.view.RebuildSidebar();
    Expect(rig.browser.ShowFolder(second));
    rig.view.Refresh();
    rig.joined.application.Post([] {});
  });
  rig.Loop().Then([&rig, &second, &third] {
    rig.browser.SetPins({second, third});
    rig.view.RebuildSidebar();
    rig.joined.application.Post([] {});
  });
  rig.Loop().Then([&rig] {
    const Tree &scene = SceneOf(rig);
    Expect(ButtonOf(scene, ButtonHolding(scene, "beta")).container.fill ==
           "sidebar.item.fill.selected");
    Expect(ButtonOf(scene, ButtonHolding(scene, "gamma")).container.fill ==
           "sidebar.item");
    Expect(ButtonHolding(scene, "alpha") == 0);
  });
  rig.RunWithNothingRejected();
}

// Covers: files-app R38: Up and Down scroll the list to the selected row after
// the commit and tell the owner.
void TestSelectingScrollsToTheRowAndTellsTheOwner() {
  Rig rig;
  rig.Loop().Then([&rig] { FillHome(rig, 60); });
  rig.Loop().Then([&rig] {
    rig.view.OnKey(Press(kDown), false);
    rig.view.OnKey(Press(kDown), false);
    rig.joined.application.Post([] {});
  });
  rig.Loop().Then([&rig] {
    const auto scroll = LastSent<app::ScrollToRow>(rig);
    Expect(scroll && scroll->row == 1);
    Expect(rig.browser.SelectedRow() == std::optional<std::size_t>(1));
    Expect(rig.selections > 0);
  });
  rig.RunWithNothingRejected();
}

// Covers: files-app R16, R17; toolkit-parts R9: with the list's keys on, End
// and Home select the last and first row through the list, scroll to them and
// tell the owner, and a press of text selects the first row it starts.
void TestTheListsKeysSelectAndScrollAndTellTheOwner() {
  constexpr std::uint32_t kEnd = 0xff57;
  constexpr std::uint32_t kHomeKey = 0xff50;
  Rig rig;
  rig.view.SetListKeys(true);
  rig.Loop().Then([&rig] { FillHome(rig, 60); });
  rig.Loop().Then([&rig] { PressOnWorker(rig, kEnd); });
  rig.Loop().Then([&rig] {
    Expect(rig.browser.SelectedRow() == std::optional<std::size_t>(59));
    Expect(rig.selections > 0);
    rig.joined.application.Post([] {});
  });
  rig.Loop().Then([&rig] {
    const auto scroll = LastSent<app::ScrollToRow>(rig);
    Expect(scroll && scroll->row == 59);
    PressOnWorker(rig, kHomeKey);
  });
  rig.Loop().Then([&rig] {
    Expect(rig.browser.SelectedRow() == std::optional<std::size_t>(0));
    PressOnWorker(rig, 0x66, "f");
  });
  rig.Loop().Then([&rig] { PressOnWorker(rig, 0x35, "5"); });
  rig.Loop().Then([&rig] {
    // Rows are in the order of their names: f0, f1, f10, f11 and on.
    const auto shown = rig.browser.Shown();
    std::size_t first = 0;
    while (!shown->RowAt(first).shown.starts_with("f5")) {
      ++first;
    }
    Expect(first > 5);
    Expect(rig.browser.SelectedRow() == std::optional<std::size_t>(first));
  });
  rig.RunWithNothingRejected();
}

// Covers: files-app R17: the row of more items is never selected, as a key of
// the list would have it.
void TestTheListsKeysNeverSelectTheRowOfMoreItems() {
  constexpr std::uint32_t kEnd = 0xff57;
  constexpr std::uint32_t kPageDown = 0xff56;
  Rig rig;
  rig.view.SetListKeys(true);
  rig.Loop().Then([&rig] { FillHome(rig, 10001); });
  rig.Loop().Then([&rig] { PressOnWorker(rig, kEnd); });
  rig.Loop().Then([&rig] {
    Expect(rig.browser.SelectedRow() == std::optional<std::size_t>(9999));
    PressOnWorker(rig, kPageDown);
  });
  rig.Loop().Then([&rig] {
    Expect(rig.browser.SelectedRow() == std::optional<std::size_t>(9999));
  });
  rig.RunWithNothingRejected();
}

// Covers: toolkit-parts R9: with the list's keys off, which is the Save
// window's, a key of the list selects nothing.
void TestTheListsKeysAreOffUntilTheOwnerTurnsThemOn() {
  constexpr std::uint32_t kEnd = 0xff57;
  Rig rig;
  rig.Loop().Then([&rig] { FillHome(rig, 20); });
  rig.Loop().Then([&rig] { PressOnWorker(rig, kEnd); });
  rig.Loop().Then([&rig] { Expect(!rig.browser.SelectedRow()); });
  rig.RunWithNothingRejected();
}

// Covers: files-app R4: a click on a row tells the owner its row, its count
// and whether the row was selected before it; Return is the view's only when
// the owner passes it as such.
void TestARowClickTellsTheOwnerWhetherTheRowWasSelected() {
  Rig rig;
  struct Seen {
    std::size_t row;
    std::uint32_t count;
    bool was_selected;
  };
  std::vector<Seen> clicks;
  rig.view.OnRowClicked(
      [&clicks](std::size_t row, std::uint32_t count, bool was_selected) {
        clicks.push_back(
            {.row = row, .count = count, .was_selected = was_selected});
      });
  rig.Loop().Then([&rig] { ClickRow(rig, 1, 1000); });
  rig.Loop().Then([&rig] { ClickRow(rig, 1, 3000); });
  rig.Loop().Then([&rig] { ClickRow(rig, 0, 5000); });
  rig.Loop().Then([&rig, &clicks] {
    Expect(clicks.size() == 3);
    Expect(clicks.at(0).row == 1 && clicks.at(0).count == 1 &&
           !clicks.at(0).was_selected);
    Expect(clicks.at(1).row == 1 && clicks.at(1).was_selected);
    Expect(clicks.at(2).row == 0 && !clicks.at(2).was_selected);
    Expect(rig.turns >= 3);
    rig.browser.Click(2, 1);
    rig.view.OnKey(Press(kReturn), false);
  });
  rig.Loop().Then([&rig] { Expect(rig.activated.empty()); });
  rig.RunWithNothingRejected();
}

// Whether a node of the scene is a field.
bool IsField(const Tree &scene, NodeId node) {
  return std::holds_alternative<solibre::display::FieldProps>(
      scene.Find(node)->props);
}

// How many fields the committed scene holds.
std::size_t FieldCount(const Tree &scene) {
  std::size_t count = 0;
  for (const NodeId id : scene.Ids()) {
    count += IsField(scene, id) ? 1 : 0;
  }
  return count;
}

// Covers: files-app R4, R6, R37: a field opens in the selected row's name's
// place, holding the shown name and asking for the focus, and closing it
// puts the row back, selected.
void TestAFieldOpensInTheSelectedRowAndCloseRestoresTheRow() {
  Rig rig;
  solibre::toolkit::TextField *field = nullptr;
  rig.Loop().Then([&rig, &field] {
    Expect(rig.view.OpenField("x") == nullptr);
    rig.browser.Click(2, 1);
    rig.view.ShowSelection();
    field = rig.view.OpenField("notes.txt");
    Expect(field != nullptr);
    rig.joined.application.Post([] {});
  });
  rig.Loop().Then([&rig, &field] {
    const Tree &scene = SceneOf(rig);
    Expect(FieldCount(scene) == 1);
    Expect(field->Text() == "notes.txt");
    Expect(!Sent<app::FocusField>(rig).empty());
    Expect(RowButton(scene, 2) == 0);
    Expect(RowButton(scene, 0) != 0);
    rig.view.CloseField();
    rig.joined.application.Post([] {});
  });
  rig.Loop().Then([&rig] {
    const Tree &scene = SceneOf(rig);
    Expect(FieldCount(scene) == 0);
    Expect(RowTexts(scene, RowButton(scene, 2)) ==
           std::vector<std::string>{"notes.txt", "Text", "1.5 KB"});
    Expect(ButtonOf(scene, RowButton(scene, 2)).container.fill ==
           "list.row.fill.selected");
    Expect(NameColour(scene, RowButton(scene, 2)) == "list.row.text.selected");
    rig.view.CloseField();
  });
  rig.RunWithNothingRejected();
}

// Covers: files-app R6: a row that holds a field and is dropped by the list,
// as when the list scrolls away from it, tells the owner.
void TestARowDroppedWithAFieldTellsTheOwner() {
  Rig rig;
  int dropped = 0;
  rig.view.OnFieldDropped([&dropped] { ++dropped; });
  rig.view.SetListKeys(true);
  rig.Loop().Then([&rig] { FillHome(rig, 200); });
  rig.Loop().Then([&rig] {
    Expect(rig.browser.Click(0, 1).kind ==
           solibre::filechooser::Activation::Kind::kNone);
    rig.view.ShowSelection();
    Expect(rig.view.OpenField("f0") != nullptr);
    // End selects the last row, which scrolls the list away from the field.
    PressOnWorker(rig, 0xff57);
  });
  rig.Loop().Then([&rig] { rig.joined.application.Post([] {}); });
  rig.Loop().Then([&rig] { rig.joined.application.Post([] {}); });
  rig.Loop().Then([&rig, &dropped] {
    Expect(dropped == 1);
    Expect(FieldCount(SceneOf(rig)) == 0);
    rig.view.CloseField();
  });
  rig.RunWithNothingRejected();
}

// Covers: files-app R26: the content column stays in its place at each
// refresh, so what the owner added after it stays after it.
void TestTheContentColumnKeepsItsPlaceAtEachRefresh() {
  Rig rig;
  rig.Loop().Then([&rig] {
    Expect(rig.view.Main()
               .Add(std::make_unique<solibre::toolkit::Label>("Status bar"))
               .has_value());
    rig.view.Refresh();
    rig.view.Refresh();
    rig.joined.application.Post([] {});
  });
  rig.Loop().Then([&rig] {
    const Tree &scene = SceneOf(rig);
    const auto layout =
        rig.Worker().Laid(scene, SizeD{.width = 480, .height = 320});
    const auto status = solibre::testing::TextsOf(scene, "Status bar");
    Expect(status.size() == 1);
    Expect(BoxOf(layout, status.front()).y >=
           BoxOf(layout, ListOf(scene)).y +
               BoxOf(layout, ListOf(scene)).height);
  });
  rig.RunWithNothingRejected();
}

// Presses down, then posts a no-op so the loop runs the work it caused.
void PressDown(Rig &rig) {
  rig.view.OnKey(Press(kDown), false);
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
           std::vector<std::string>{"notes.txt", "Text", "1.5 KB"});
    Expect(RowTexts(scene, RowButton(scene, 3)) ==
           std::vector<std::string>{"photo.PNG", "Image", "90.0 KB"});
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
// jscpd:ignore-end

int main() {
  TestTheSidebarsKeysShowThePlaceTheySelect();
  TestAPinRemovedAboveTheShownFolderKeepsItsRowSelected();
  TestSelectingScrollsToTheRowAndTellsTheOwner();
  TestTheListsKeysSelectAndScrollAndTellTheOwner();
  TestTheListsKeysNeverSelectTheRowOfMoreItems();
  TestTheListsKeysAreOffUntilTheOwnerTurnsThemOn();
  TestARowClickTellsTheOwnerWhetherTheRowWasSelected();
  TestAFieldOpensInTheSelectedRowAndCloseRestoresTheRow();
  TestARowDroppedWithAFieldTellsTheOwner();
  TestTheContentColumnKeepsItsPlaceAtEachRefresh();
  TestTheHeaderButtonsSortAndShowTheSortedColumn();
  TestRowsShowTheModifiedColumnAndFolderCounts();
  TestTheMessagesTakeTheListsPlace();
  TestTheSidebarHoldsPinsAndTheTrashInAScrollView();
  TestTheSidebarHoldsTheSevenPlacesAndFillsTheShownOne();
  TestComputerIsSelectedWhileTheRootIsShown();
  TestARowShowsItsPartsAndASelectionRestylesTwoRows();
  TestARowShowsTheIconOfItsKind();
  TestTheIconsComeFromTheTheme();
  TestEnterOnADocumentTellsTheOwnerItsPath();
  TestABadNameAndOtherKeysTellNobody();
  TestDownMovesTheSelection();
  TestTheOwnerIsToldWhenTheSelectionMayHaveChanged();
  return check_status();
}
