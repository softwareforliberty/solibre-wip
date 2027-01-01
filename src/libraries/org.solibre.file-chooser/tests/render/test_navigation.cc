// Covers: file-libraries R6, R7; files-whole-filesystem R7
//
// Navigation: the path bar's slot, which holds the path bar or Go to Folder's
// field, and Back and Forward through the browser's history.
#include <solibre/file-chooser/navigation.h>

// jscpd:ignore-start (each test names the symbols it uses)
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <variant>
#include <vector>

#include <solibre/file-chooser/browser.h>
#include <solibre/file-chooser/go_to.h>
#include <solibre/file-chooser/path_bar.h>
#include <solibre/file-chooser/reach.h>
#include <solibre/file-operations/places.h>
#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../../tests/support/cxx/scene_probes.h"
#include "../../../org.solibre.toolkit/tests/loopback_platform.h"
#include "../support/fakes.h"
#include "app_rig.h"
#include "core/scene_tree.h"
#include "solibre/toolkit/row.h"
#include "solibre/toolkit/window.h"
// jscpd:ignore-end

// The keysyms and times are the spec's own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::NodeId;
using solibre::display::Tree;
using solibre::filechooser::Browser;
using solibre::filechooser::Closing;
using solibre::filechooser::Extent;
using solibre::filechooser::GoToReason;
using solibre::filechooser::Navigation;
using solibre::filechooser::PathBar;
using solibre::filechooser::Reach;
using solibre::filechooser::testing::FakeFolders;
using solibre::filechooser::testing::FakeRowSelection;
using solibre::filechooser::testing::Folder;
using solibre::filechooser::testing::kHome;
using solibre::filechooser::testing::kHomeOnly;
using solibre::fileoperations::PlacesOf;
using solibre::testing::Expect;
using solibre::testing::TextsOf;
using solibre::toolkit::testing::AppStage;
using solibre::toolkit::testing::FocusWindow;
using solibre::toolkit::testing::JoinedRig;
using solibre::toolkit::testing::kBackSpaceKey;
using solibre::toolkit::testing::KeepFrames;
using solibre::toolkit::testing::kReturnKey;
using solibre::toolkit::testing::PressKey;
using solibre::toolkit::testing::TypeInto;

constexpr std::uint32_t kWindow = 1;
const std::string kBundle = "/system/current/applications/other.app";

// A window of a row holding a path bar and the navigation of its browser, over
// a fake home folder of two folders, which records what the navigation tells.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)
struct Rig : JoinedRig {
  explicit Rig(Reach reach = kHomeOnly)
      : JoinedRig(AppStage(kBundle)),
        browser(PlacesOf(kHome), folders, selection, reach),
        bar(joined.application, browser, [] {}),
        navigation(joined.application, browser, bar, folders,
                   {.shown = [this] { ++shown; },
                    .refused =
                        [this](const solibre::filechooser::GoToRefusal &why) {
                          refusals.push_back(why);
                        },
                    .closed = [this](Closing why) { closings.push_back(why); },
                    .mark = {}}) {
    folders.Set(kHome, {Folder("documents"), Folder("music")});
    folders.Set(kHome + "/documents", {});
    folders.Set(kHome + "/music", {});
    folders.Set(std::string(1, '/'), {Folder("system")});
    folders.Set("/system", {Folder("current")});
    folders.Set("/system/current", {});
    KeepFrames(*this);
    auto made = joined.application.CreateWindow(
        "Pick", {.width = 480, .height = 320},
        {.minimum = {.width = 240, .height = 160}});
    Expect(made.has_value());
    window = &made->get();
    const auto slot =
        window->SetContent(std::make_unique<solibre::toolkit::Row>());
    Expect(slot.has_value());
    Expect(navigation.Build(slot->get()));
  }

  FakeFolders folders;
  FakeRowSelection selection;
  Browser browser;
  PathBar bar;
  Navigation navigation;
  solibre::toolkit::Window *window = nullptr;
  int shown = 0;
  std::vector<solibre::filechooser::GoToRefusal> refusals;
  std::vector<Closing> closings;
};
// NOLINTEND(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)

const Tree &SceneOf(const Rig &rig) {
  return rig.Loop().Mirror().Committed(kWindow)->tree;
}

// The texts the committed scene's fields hold.
std::vector<std::string> FieldTexts(const Rig &rig) {
  std::vector<std::string> texts;
  for (const NodeId id : SceneOf(rig).Ids()) {
    if (const auto *field = std::get_if<solibre::display::FieldProps>(
            &SceneOf(rig).Find(id)->props)) {
      texts.push_back(field->text);
    }
  }
  return texts;
}

// Opens the field in a turn of its own, and lets the worker settle.
void OpenTheField(Rig &rig) {
  rig.Loop().Then([&rig] {
    FocusWindow(rig, kWindow);
    rig.joined.application.Post([&rig] { rig.navigation.OpenGoTo(); });
  });
  rig.Loop().Then([] {});
}

// Covers: file-libraries R6: Go to Folder's field takes the path bar's place,
// holding the shown folder's text, and takes the focus: a key types in it.
void TestTheFieldTakesThePathBarsPlaceHoldingTheShownFolder() {
  Rig rig;
  rig.Loop().Then([&rig] { Expect(!rig.navigation.GoToOpen()); });
  OpenTheField(rig);
  rig.Loop().Then([&rig] {
    Expect(rig.navigation.GoToOpen());
    Expect(FieldTexts(rig) == std::vector<std::string>{"~"});
    Expect(TextsOf(SceneOf(rig), "Home").empty());
    PressKey(rig, kWindow, 'x', "x");
  });
  // The key goes to the app, and the text it makes goes back to the worker.
  rig.Loop().Then([] {});
  rig.Loop().Then([] {});
  rig.Loop().Then([&rig] {
    const auto texts = FieldTexts(rig);
    Expect(texts.size() == 1);
    Expect(!texts.empty() && texts.front().contains('x'));
  });
  rig.RunWithNothingRejected();
}

// Replaces the field's text with `text` and presses Enter, then lets the
// turn the handler leaves its work to pass.
void TypeAndSubmit(Rig &rig, const std::string &text) {
  rig.Loop().Then([&rig, text] {
    PressKey(rig, kWindow, 'a', "");
    for (std::size_t i = 0; i < 8; ++i) {
      PressKey(rig, kWindow, kBackSpaceKey);
    }
    TypeInto(rig, kWindow, text);
    PressKey(rig, kWindow, kReturnKey);
  });
  rig.Loop().Then([] {});
  rig.Loop().Then([] {});
}

// Covers: file-libraries R7: Enter in the field shows the folder it names, the
// path bar comes back, and the owner is told of the move and of the closing.
void TestEnterShowsTheFolderTheFieldNames() {
  Rig rig;
  OpenTheField(rig);
  TypeAndSubmit(rig, "~/music");
  rig.Loop().Then([] {});
  rig.Loop().Then([&rig] {
    Expect(rig.browser.Path() == kHome + "/music");
    Expect(rig.shown == 1);
    Expect(rig.closings == std::vector<Closing>{Closing::kEnter});
    Expect(!rig.navigation.GoToOpen());
    Expect(FieldTexts(rig).empty());
    Expect(!TextsOf(SceneOf(rig), "music").empty());
  });
  rig.RunWithNothingRejected();
}

// Covers: file-libraries R7: a text that names no folder is told as a refusal
// with the text, the field stays open and the browser stays where it was.
void TestARefusalIsToldAndTheFieldStays() {
  Rig rig;
  OpenTheField(rig);
  TypeAndSubmit(rig, "~/nowhere");
  rig.Loop().Then([&rig] {
    Expect(rig.refusals.size() == 1);
    Expect(rig.refusals.empty() ||
           rig.refusals.front().reason == GoToReason::kNoFolder);
    Expect(rig.navigation.GoToOpen());
    Expect(rig.closings.empty());
    Expect(rig.shown == 0);
    Expect(rig.browser.Path() == kHome);
  });
  rig.RunWithNothingRejected();
}

// Covers: file-libraries R7: closing the field, as the owner does for Escape
// or a change of folder, gives the path bar back and tells why.
void TestClosingTheFieldGivesThePathBarBackAndTellsWhy() {
  for (const Closing why : {Closing::kEscape, Closing::kFolderChanged}) {
    Rig rig;
    OpenTheField(rig);
    rig.Loop().Then([&rig, why] {
      rig.joined.application.Post(
          [&rig, why] { rig.navigation.CloseGoTo(why); });
    });
    rig.Loop().Then([] {});
    rig.Loop().Then([&rig, why] {
      Expect(!rig.navigation.GoToOpen());
      Expect(rig.closings == std::vector<Closing>{why});
      Expect(FieldTexts(rig).empty());
      Expect(!TextsOf(SceneOf(rig), "Home").empty());
    });
    rig.RunWithNothingRejected();
  }
}

// Covers: file-libraries R7: the field losing the focus closes it, telling
// `kFocusLost`.
void TestLosingTheFocusClosesTheField() {
  Rig rig;
  OpenTheField(rig);
  rig.Loop().Then([&rig] {
    Expect(rig.navigation.GoToOpen());
    rig.window->ClearFocus();
  });
  rig.Loop().Then([&rig] {
    rig.Worker().Output().Advance(std::int64_t{100} * 1000);
    for (int turn = 0; turn < 3 && rig.Worker().Settle(); ++turn) {
    }
    rig.joined.application.Post([] {});
  });
  rig.Loop().Then([] {});
  rig.Loop().Then([&rig] {
    Expect(!rig.navigation.GoToOpen());
    Expect(rig.closings == std::vector<Closing>{Closing::kFocusLost});
  });
  rig.RunWithNothingRejected();
}

// Covers: file-libraries R7: Back and Forward move through the history and
// tell the owner the browser moved.
void TestBackAndForwardMoveThroughTheHistory() {
  Rig rig;
  rig.Loop().Then([&rig] {
    Expect(rig.browser.ShowFolder(kHome + "/music"));
    rig.navigation.Back();
    Expect(rig.browser.Path() == kHome);
    Expect(rig.shown == 1);
    rig.navigation.Forward();
    Expect(rig.browser.Path() == kHome + "/music");
    Expect(rig.shown == 2);
  });
  rig.RunWithNothingRejected();
}

// Covers: files-whole-filesystem R7: the enclosing folder is shown and told,
// and at the root nothing moves and nothing is told.
void TestEnclosingShowsTheParentAndTellsOnlyWhenItMoved() {
  Rig rig({.extent = Extent::kWhole, .with_trash = false});
  rig.Loop().Then([&rig] {
    Expect(rig.browser.ShowFolder("/system/current"));
    rig.navigation.Enclosing();
    Expect(rig.browser.Path() == "/system");
    Expect(rig.shown == 1);
    rig.navigation.Enclosing();
    Expect(rig.browser.Path() == std::string(1, '/'));
    Expect(rig.shown == 2);
    rig.navigation.Enclosing();
    Expect(rig.browser.Path() == std::string(1, '/'));
    Expect(rig.shown == 2);
  });
  rig.RunWithNothingRejected();
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestTheFieldTakesThePathBarsPlaceHoldingTheShownFolder();
  TestEnterShowsTheFolderTheFieldNames();
  TestARefusalIsToldAndTheFieldStays();
  TestClosingTheFieldGivesThePathBarBackAndTellsWhy();
  TestLosingTheFocusClosesTheField();
  TestBackAndForwardMoveThroughTheHistory();
  TestEnclosingShowsTheParentAndTellsOnlyWhenItMoved();
  return check_status();
}
