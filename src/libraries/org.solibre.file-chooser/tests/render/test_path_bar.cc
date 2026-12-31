// Covers: files-app R14, R31
//
// The path bar over a `Browser`: a button for each crumb with `›` between, the
// folders left out as a label, and a click that shows the crumb's folder and
// tells the owner.
#include <solibre/file-chooser/path_bar.h>
#include <solibre/file-operations/places.h>

// jscpd:ignore-start (each test names the symbols it uses)
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include <solibre/file-chooser/browser.h>
#include <solibre/file-chooser/reach.h>
#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../../tests/support/cxx/scene_probes.h"
#include "../../../org.solibre.toolkit/tests/loopback_platform.h"
#include "../support/fakes.h"
#include "core/layout.h"
#include "core/scene_tree.h"
#include "solibre/toolkit/row.h"
#include "solibre/toolkit/window.h"

// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::NodeId;
using solibre::display::SizeD;
using solibre::display::Tree;
using solibre::filechooser::Browser;
using solibre::filechooser::PathBar;
using solibre::filechooser::Reach;
using solibre::filechooser::testing::FakeFolders;
using solibre::filechooser::testing::FakeRowSelection;
using solibre::filechooser::testing::kHome;
using solibre::fileoperations::PlacesOf;
using solibre::testing::ButtonHolding;
using solibre::testing::Expect;
using solibre::testing::TextsOf;
using solibre::toolkit::testing::BoxOf;
using solibre::toolkit::testing::Click;
using solibre::toolkit::testing::JoinedRig;
using solibre::toolkit::testing::StageOptions;
// jscpd:ignore-end
// jscpd:ignore-start (rigs and clicks the render tests share in shape)

constexpr std::uint32_t kWindow = 1;
const std::string kBundle = "/system/current/applications/other.app";
const std::string kDeep = "/documents/work/reports/2026/q4/drafts";

// A window of a row holding a path bar over a fake home folder, with the
// folders of `kDeep` in it.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)
struct Rig : JoinedRig {
  Rig()
      : JoinedRig(StageOptions{.scale = 1,
                               .desktop = false,
                               .bundle = kBundle,
                               .screen_width = 1280,
                               .screen_height = 720}),
        browser(PlacesOf(kHome), folders, selection, Reach::kWithTrash),
        bar(joined.application, browser, [this] { ++navigated; }) {
    std::string path = kHome;
    folders.Set(path, {});
    for (const char *part :
         {"documents", "work", "reports", "2026", "q4", "drafts"}) {
      path += std::string("/") + part;
      folders.Set(path, {});
    }
    joined.loop->WhenIdle([this] { return Worker().Settle(); });
    auto made = joined.application.CreateWindow(
        "Pick", {.width = 480, .height = 320},
        {.minimum = {.width = 240, .height = 160}});
    Expect(made.has_value());
    const auto root =
        made->get().SetContent(std::make_unique<solibre::toolkit::Row>());
    Expect(root.has_value());
    Expect(bar.Build(root->get()));
  }

  FakeFolders folders;
  FakeRowSelection selection;
  Browser browser;
  PathBar bar;
  int navigated = 0;
};
// NOLINTEND(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)

const Tree &SceneOf(const Rig &rig) {
  return rig.Loop().Mirror().Committed(kWindow)->tree;
}

void ClickNode(Rig &rig, NodeId node) {
  Expect(node != 0);
  const auto layout =
      rig.Worker().Laid(SceneOf(rig), SizeD{.width = 480, .height = 320});
  Click(rig.Worker(), BoxOf(layout, node), kWindow);
}

// Covers: files-app R14: the home folder is the one crumb `Home`, and a folder
// below it adds a button for each folder, with `›` between the crumbs.
void TestTheBarHoldsACrumbForEachFolder() {
  Rig rig;
  rig.Loop().Then([&rig] {
    Expect(rig.browser.ShowFolder(kHome + "/documents/work"));
    rig.bar.Refresh();
    rig.joined.application.Post([] {});
  });
  rig.Loop().Then([&rig] {
    const Tree &scene = SceneOf(rig);
    NodeId before = 0;
    for (const char *name : {"Home", "documents", "work"}) {
      const NodeId button = ButtonHolding(scene, name);
      Expect(button > before);
      before = button;
    }
    Expect(TextsOf(scene, "\xE2\x80\xBA").size() == 2);
    Expect(TextsOf(scene, "\xE2\x80\xA6").empty());
  });
  rig.RunWithNothingRejected();
}

// Covers: files-app R14: past four crumbs the bar holds the first, `…` as a
// label that is no button, and the last three.
void TestAFarFolderLeavesOutTheMiddleAsALabel() {
  Rig rig;
  rig.Loop().Then([&rig] {
    Expect(rig.browser.ShowFolder(kHome + kDeep));
    rig.bar.Refresh();
    rig.joined.application.Post([] {});
  });
  rig.Loop().Then([&rig] {
    const Tree &scene = SceneOf(rig);
    Expect(ButtonHolding(scene, "Home") != 0);
    Expect(ButtonHolding(scene, "documents") == 0);
    for (const char *name : {"2026", "q4", "drafts"}) {
      Expect(ButtonHolding(scene, name) != 0);
    }
    const auto ellipsis = TextsOf(scene, "\xE2\x80\xA6");
    Expect(ellipsis.size() == 1);
    Expect(solibre::testing::ButtonAbove(scene, ellipsis.front()) == 0);
    Expect(TextsOf(scene, "\xE2\x80\xBA").size() == 4);
  });
  rig.RunWithNothingRejected();
}

// Covers: files-app R14: a click on a crumb shows its folder, as a place does,
// and tells the owner; the Trash's crumbs start with `Trash`.
void TestAClickOnACrumbShowsItsFolderAndTellsTheOwner() {
  Rig rig;
  rig.Loop().Then([&rig] {
    Expect(rig.browser.ShowFolder(kHome + "/documents/work"));
    rig.bar.Refresh();
    rig.joined.application.Post([] {});
  });
  rig.Loop().Then(
      [&rig] { ClickNode(rig, ButtonHolding(SceneOf(rig), "documents")); });
  rig.Loop().Then([&rig] {
    Expect(rig.navigated == 1);
    Expect(rig.browser.Path() == kHome + "/documents");
    Expect(rig.browser.CanGoBack());
    rig.bar.Refresh();
    rig.joined.application.Post([] {});
  });
  // The last crumb is the shown folder: a click on it does nothing.
  rig.Loop().Then(
      [&rig] { ClickNode(rig, ButtonHolding(SceneOf(rig), "documents")); });
  rig.Loop().Then([&rig] {
    Expect(rig.navigated == 1);
    const std::string trash = solibre::fileoperations::TrashItems(
        solibre::fileoperations::PlacesOf(kHome));
    rig.folders.Set(trash, {});
    Expect(rig.browser.ShowFolder(trash));
    rig.bar.Refresh();
    rig.joined.application.Post([] {});
  });
  rig.Loop().Then([&rig] {
    Expect(ButtonHolding(SceneOf(rig), "Trash") != 0);
    Expect(ButtonHolding(SceneOf(rig), "Home") == 0);
  });
  rig.RunWithNothingRejected();
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
// jscpd:ignore-end

int main() {
  TestTheBarHoldsACrumbForEachFolder();
  TestAFarFolderLeavesOutTheMiddleAsALabel();
  TestAClickOnACrumbShowsItsFolderAndTellsTheOwner();
  return check_status();
}
