// Covers: toolkit-parts R57, R62
//
// The demo's `Parts` tab and the windows it opens, through the toolkit's
// public API over a fake platform: each part of the spec's Demo window as the
// messages it sends, the pop-up menu, the dialog, the inspector and the options
// window with their answers and raises, the status bar, and the `Count` step
// that the Edit menu undoes.
// jscpd:ignore-start (a test names the headers it uses)
#include "demo_window.h"

#include <chrono>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../libraries/org.solibre.toolkit/tests/api/harness.h"
#include "../../../../libraries/org.solibre.toolkit/tests/fake_platform.h"
#include "demo_probes.h"
#include "protocol/app.h"
#include "solibre/toolkit/menu.h"
#include "solibre/toolkit/undo_stack.h"
// jscpd:ignore-end

// The numbers are window ids, items and the spec's sizes.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace app = solibre::display::protocol::app;
// jscpd:ignore-start (each test names the symbols it uses)
using solibre::demo::DemoWindow;
using solibre::demo::testing::ButtonWith;
using solibre::demo::testing::CardOf;
using solibre::demo::testing::FieldNode;
using solibre::demo::testing::TextNode;
using solibre::testing::Expect;
using solibre::toolkit::testing::FakePlatform;
using solibre::toolkit::testing::Harness;
using solibre::toolkit::testing::Messages;
using solibre::toolkit::testing::SentOf;
using std::chrono::seconds;
// jscpd:ignore-end

constexpr std::uint32_t kWindow = 1;
constexpr std::uint32_t kUndoItem = 1;

// The demo's window made on a harness, with its Edit menu as the app has it.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)
struct Demo {
  Demo() {
    auto edit = harness.App().AddMenu("Edit");
    Expect(edit.has_value());
    if (edit) {
      Expect(
          solibre::toolkit::UndoStack::AddMenuItems(harness.App(), edit->get())
              .has_value());
    }
    auto made = DemoWindow::Make(harness.App(), [](seconds) {});
    Expect(made.has_value());
    if (made) {
      window = std::move(*made);
    }
  }

  // The click of the button with `text` in window `in`, found by a first run.
  static app::Region Click(const std::string &text,
                           std::uint32_t in = kWindow) {
    Demo first;
    Expect(first.harness.Run() == 1);
    return app::Region{in, ButtonWith(first.harness.Platform(), text, in),
                       app::RegionKind::kClicked, 1};
  }

  Harness harness;
  std::unique_ptr<DemoWindow> window;
};
// NOLINTEND(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)

// Whether the window's texts include `text`.
bool Said(const FakePlatform &platform, const std::string &text) {
  return TextNode(platform, text) != 0;
}

// The window the demo made besides its own, when it made exactly one.
std::optional<app::CreateWindow> SecondWindow(const FakePlatform &platform) {
  const auto created = SentOf<app::CreateWindow>(platform);
  Expect(created.size() == 2);
  if (created.size() != 2) {
    return std::nullopt;
  }
  return created.at(1);
}

void TestThePartsTabHoldsEachPartOfTheDemoWindow() {
  Demo demo;

  Expect(demo.harness.Run() == 1);

  const FakePlatform &platform = demo.harness.Platform();
  for (const char *shown :
       {"Pop-up", "Show Inspector", "Show Dialog", "Show Options Window",
        "solibre.example", "Notes", "Answer: none, search: "}) {
    Expect(Said(platform, shown));
  }
  // The search field has the placeholder its part gives it.
  Expect(FieldNode(platform, "Search") != 0);
  bool tile = false;
  for (const auto &button : SentOf<app::SetButton>(platform)) {
    tile = tile || button.container.fill == "dock.running";
  }
  Expect(tile);
  Expect(CardOf(platform) != 0);
}

void TestTheStatusFollowsTheSearchFieldsText() {
  Demo first;
  Expect(first.harness.Run() == 1);
  const std::uint32_t search = FieldNode(first.harness.Platform(), "Search");

  Demo demo;
  Expect(demo.harness.Run({Messages(app::Edited{kWindow, search, 1, "abc"})}) ==
         1);

  Expect(Said(demo.harness.Platform(), "Answer: none, search: abc"));
}

// The click on the `Parts` tab, which shows the page its pop-up button is on.
app::Region SelectParts() { return Demo::Click("Parts"); }

void TestThePopUpMenuHoldsFirstSecondASeparatorAndADisabledThird() {
  const app::Region click = Demo::Click("Pop-up");

  Demo demo;
  Expect(demo.harness.Run({Messages(SelectParts()), Messages(click)}) == 1);

  const auto opens = SentOf<app::OpenPopUp>(demo.harness.Platform());
  Expect(opens.size() == 1);
  Expect(!opens.empty() && opens.front().items.size() == 4);
  if (opens.empty() || opens.front().items.size() != 4) {
    return;
  }
  const auto &items = opens.front().items;
  Expect(items.at(0).title == "First" && items.at(1).title == "Second");
  Expect(items.at(2).item == 0);
  Expect(items.at(3).title == "Third" && !items.at(3).enabled);
}

void TestAPickedItemIsTheAnswerTheStatusShows() {
  const app::Region click = Demo::Click("Pop-up");

  Demo picked;
  Expect(picked.harness.Run({Messages(SelectParts()), Messages(click),
                             Messages(app::PopUpAnswer{2, 2})}) == 1);
  Demo nothing;
  Expect(nothing.harness.Run({Messages(SelectParts()), Messages(click),
                              Messages(app::PopUpAnswer{2, 0})}) == 1);

  Expect(Said(picked.harness.Platform(), "Answer: Second, search: "));
  Expect(!Said(nothing.harness.Platform(), "Answer: Second, search: "));
}

void TestShowDialogOpensTheDestructiveDialogOnceAndAnswersTheStatus() {
  const app::Region show = Demo::Click("Show Dialog");

  Demo demo;
  Expect(demo.harness.Run({Messages(show), Messages(show)}) == 1);

  const FakePlatform &platform = demo.harness.Platform();
  // The window and one dialog: the second click raised it instead.
  const auto other = SecondWindow(platform);
  if (!other) {
    return;
  }
  Expect(other->owner == 1);
  // The second click raised it.
  const auto raises = SentOf<app::RaiseWindow>(platform);
  Expect(raises.size() == 1 && raises.front().window == 2);
  Expect(other->title == "Delete Sample");
  Expect(TextNode(platform, "Delete the sample item?", 2) != 0);
  Expect(ButtonWith(platform, "Cancel", 2) != 0);
  Expect(ButtonWith(platform, "Delete", 2) != 0);
}

void TestPressingDeleteAnswersDeleteAndCancelAnswersNone() {
  Demo first;
  Expect(first.harness.Run({Messages(Demo::Click("Show Dialog"))}) == 1);
  const FakePlatform &platform = first.harness.Platform();
  const app::Region del{2, ButtonWith(platform, "Delete", 2),
                        app::RegionKind::kClicked, 1};
  const app::Region cancel{2, ButtonWith(platform, "Cancel", 2),
                           app::RegionKind::kClicked, 1};
  const app::Region show = Demo::Click("Show Dialog");

  Demo deleted;
  Expect(deleted.harness.Run({Messages(show), Messages(del), Messages()}) == 1);
  Demo cancelled;
  Expect(cancelled.harness.Run(
             {Messages(show), Messages(cancel), Messages()}) == 1);

  Expect(Said(deleted.harness.Platform(), "Answer: Delete, search: "));
  Expect(!Said(cancelled.harness.Platform(), "Answer: Delete, search: "));
}

void TestShowInspectorOpensAPanelHoldingTheCountOnce() {
  const app::Region show = Demo::Click("Show Inspector");
  const app::Region count = Demo::Click("Count");

  Demo demo;
  Expect(demo.harness.Run({Messages(show), Messages(show), Messages(count)}) ==
         1);

  const FakePlatform &platform = demo.harness.Platform();
  // The window and one more: a second click made no other. A panel window
  // stays above the demo's windows, so it is sent no raise either (R14).
  const auto other = SecondWindow(platform);
  if (!other) {
    return;
  }
  Expect(SentOf<app::RaiseWindow>(platform).empty());
  Expect(other->kind == app::WindowKind::kPanel);
  Expect(other->title == "Inspector");
  Expect(other->width == 240 && other->height == 200);
  // A panel window is tied to its owner in the toolkit alone: its
  // `create-window` names no owner.
  Expect(other->owner == -1);
  Expect(TextNode(platform, "Count: 0", 2) != 0);
  Expect(TextNode(platform, "Count: 1", 2) != 0);
}

void TestShowOptionsWindowOpensAFixedSizeWindowWithTheCloseButtonOnly() {
  const app::Region show = Demo::Click("Show Options Window");

  Demo demo;
  Expect(demo.harness.Run({Messages(show), Messages(show)}) == 1);

  const FakePlatform &platform = demo.harness.Platform();
  // The window and one more: a second click raised it instead of making
  // another.
  const auto other = SecondWindow(platform);
  if (!other) {
    return;
  }
  const auto raises = SentOf<app::RaiseWindow>(platform);
  Expect(raises.size() == 1 && raises.front().window == 2);
  Expect(other->title == "Options");
  Expect(other->width == 320 && other->height == 160);
  Expect(!other->resizable && other->buttons == 1);
  Expect(other->kind == app::WindowKind::kNormal);
  Expect(TextNode(platform, "Close button only, fixed size", 2) != 0);
}

// A closed window is not raised: the button makes a new one, the first not
// held any more.
void TestShowOptionsWindowAfterItWasClosedOpensANewOne() {
  const app::Region show = Demo::Click("Show Options Window");

  Demo demo;
  Expect(demo.harness.Run({Messages(show), Messages(app::Close{2}), Messages(),
                           Messages(show)}) == 1);

  const FakePlatform &platform = demo.harness.Platform();
  Expect(SentOf<app::CreateWindow>(platform).size() == 3);
  Expect(SentOf<app::RaiseWindow>(platform).empty());
}

// jscpd:ignore-start (a case's setup, as its neighbors' is)
// The panel window that was closed is forgotten: the button makes a new one,
// and a click on Count updates the new one's label alone.
void TestShowInspectorAfterItWasClosedOpensANewOneThatTheCountReaches() {
  const app::Region show = Demo::Click("Show Inspector");
  const app::Region count = Demo::Click("Count");

  Demo demo;
  Expect(demo.harness.Run({Messages(show), Messages(app::Close{2}), Messages(),
                           Messages(show), Messages(count)}) == 1);

  const FakePlatform &platform = demo.harness.Platform();
  Expect(SentOf<app::CreateWindow>(platform).size() == 3);
  Expect(TextNode(platform, "Count: 1", 3) != 0);
  Expect(TextNode(platform, "Count: 1", 2) == 0);
}
// jscpd:ignore-end

void TestTheCountIsAStepTheEditMenuUndoes() {
  const app::Region count = Demo::Click("Count");

  Demo demo;
  Expect(demo.harness.Run({Messages(), Messages(app::Focus{kWindow, true}),
                           Messages(count),
                           Messages(app::Picked{kUndoItem})}) == 1);

  std::vector<std::string> shown;
  const FakePlatform &platform = demo.harness.Platform();
  const std::uint32_t clicks = TextNode(platform, "Clicks: 0");
  for (const auto &set : SentOf<app::SetText>(platform)) {
    if (set.node == clicks) {
      shown.push_back(set.text);
    }
  }
  Expect(shown ==
         (std::vector<std::string>{"Clicks: 0", "Clicks: 1", "Clicks: 0"}));
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestThePartsTabHoldsEachPartOfTheDemoWindow();
  TestTheStatusFollowsTheSearchFieldsText();
  TestThePopUpMenuHoldsFirstSecondASeparatorAndADisabledThird();
  TestAPickedItemIsTheAnswerTheStatusShows();
  TestShowDialogOpensTheDestructiveDialogOnceAndAnswersTheStatus();
  TestPressingDeleteAnswersDeleteAndCancelAnswersNone();
  TestShowInspectorOpensAPanelHoldingTheCountOnce();
  TestShowOptionsWindowOpensAFixedSizeWindowWithTheCloseButtonOnly();
  TestShowOptionsWindowAfterItWasClosedOpensANewOne();
  TestShowInspectorAfterItWasClosedOpensANewOneThatTheCountReaches();
  TestTheCountIsAStepTheEditMenuUndoes();
  return check_status();
}
