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
#include <vector>

#include "../../org.solibre.toolkit/loopback_platform.h"
#include "../../support/check.h"
#include "../../support/cxx/expect.h"
#include "browse/core/browser.h"
#include "fakes.h"
#include "solibre/toolkit/application.h"
#include "solibre/toolkit/row.h"
#include "solibre/toolkit/types.h"
#include "solibre/toolkit/window.h"

// The keysyms and sizes are the spec's own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::files::Browser;
using solibre::files::FolderView;
using solibre::files::testing::Document;
using solibre::files::testing::FakeFolders;
using solibre::files::testing::Folder;
using solibre::files::testing::kHome;
using solibre::testing::Expect;
using solibre::toolkit::Key;
using solibre::toolkit::testing::JoinedRig;
using solibre::toolkit::testing::StageOptions;
// jscpd:ignore-end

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
        browser(kHome, folders),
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
    const auto root =
        window->SetContent(std::make_unique<solibre::toolkit::Row>());
    Expect(root.has_value());
    Expect(view.Build(root->get()));
    view.OnActivated(
        [this](const std::string &path) { activated.push_back(path); });
    view.OnSelected([this] { ++selections; });
    view.Refresh();
  }

  FakeFolders folders;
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
    Expect(rig.browser.Selected() == std::optional<std::size_t>(0));
    rig.view.OnKey(Press(kDown));
    Expect(rig.browser.Selected() == std::optional<std::size_t>(1));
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

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestTheIconsComeFromTheFolderTheViewIsGiven();
  TestEnterOnADocumentTellsTheOwnerItsPath();
  TestABadNameAndOtherKeysTellNobody();
  TestDownMovesTheSelection();
  TestTheOwnerIsToldWhenTheSelectionMayHaveChanged();
  return check_status();
}
