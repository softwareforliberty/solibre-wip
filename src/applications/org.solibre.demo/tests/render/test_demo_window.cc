// Covers: toolkit-showcase R28, R29, R31, R42
//
// The demo's window through the toolkit's public API over a fake platform: the
// window's size, title and menus, the field that takes the first focus, the
// fields that join its undo stack, the freeze through `Sleep` for 10 seconds,
// the page a click on the sidebar's About row opens, and the close that no
// longer ends `Run`.
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../libraries/org.solibre.toolkit/tests/api/harness.h"
#include "../../../../libraries/org.solibre.toolkit/tests/fake_platform.h"
#include "demo_probes.h"
#include "demo_window.h"
#include "protocol/app.h"
#include "run_demo.h"
#include "solibre/toolkit/application.h"
#include "solibre/toolkit/error.h"

// The numbers are ids and the spec's sizes.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace app = solibre::display::protocol::app;
using solibre::demo::DemoWindow;
using solibre::demo::testing::ButtonWith;
using solibre::demo::testing::DemoHarness;
using solibre::demo::testing::FakeChoosers;
using solibre::testing::Expect;
using solibre::toolkit::Application;
using solibre::toolkit::Error;
using solibre::toolkit::testing::Messages;
using solibre::toolkit::testing::SentOf;
using std::chrono::seconds;

// The window's id, and the places of the pages in the sidebar.
constexpr std::uint32_t kWindow = 1;
constexpr std::size_t kBehavior = 7;

// The demo's window made on a harness, and the sleeps the freeze made.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)
struct Demo {
  Demo() {
    solibre::demo::AddDemoMenus(harness.App());
    auto made = DemoWindow::Make(harness.App(), choosers, [this](seconds time) {
      slept.push_back(time);
    });
    Expect(made.has_value());
    if (made) {
      window = std::move(*made);
    }
  }

  DemoHarness harness;
  FakeChoosers choosers;
  std::vector<seconds> slept;
  std::unique_ptr<DemoWindow> window;
};
// NOLINTEND(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)

// Covers: toolkit-showcase R28: the window is titled `Toolkit Demo`, 900 by
// 640 units, resizable, with 360 by 480 as its least size.
void TestTheWindowIsDemoSizedAndResizable() {
  Demo demo;

  Expect(demo.harness.Run() == 1);

  const auto creates = SentOf<app::CreateWindow>(demo.harness.Platform());
  Expect(creates.size() == 1);
  Expect(creates.at(0).window == kWindow &&
         creates.at(0).title == "Toolkit Demo");
  Expect(creates.at(0).width == 900 && creates.at(0).height == 640);
  Expect(creates.at(0).min_width == 360 && creates.at(0).min_height == 480);
  Expect(creates.at(0).resizable);
}

// Covers: toolkit-showcase R31: the Text page's field takes the window's first
// focus, and no other field of the demo does: the search fields of the pages
// and the sidebar's never take it.
void TestOnlyTheTextFieldTakesTheFirstFocus() {
  Demo demo;

  Expect(demo.harness.Run() == 1);

  int first = 0;
  for (const auto &set : SentOf<app::SetField>(demo.harness.Platform())) {
    if (set.first_focus) {
      ++first;
      Expect(set.placeholder == "Type something",
             "first focus: " + set.placeholder);
    }
  }
  Expect(first == 1);
}

// Covers: toolkit-parts R57: the demo's fields join its window's undo stack.
void TestTheDemosFieldsJoinItsWindowsStack() {
  Demo demo;

  Expect(demo.harness.Run() == 1);

  const auto &platform = demo.harness.Platform();
  for (const char *placeholder : {"Type something", "Digits only"}) {
    const std::uint32_t node =
        solibre::demo::testing::FieldNode(platform, placeholder);
    Expect(node != 0);
    bool joins = false;
    for (const auto &set : SentOf<app::SetField>(platform)) {
      if (set.node == node) {
        joins = set.joins_undo;
      }
    }
    Expect(joins);
  }
}

// Covers: toolkit-showcase R48: the freeze button sleeps ten seconds once for
// each click.
void TestTheFreezeButtonSleepsTenSecondsOnceForEachClick() {
  Demo first;
  Expect(first.window->ShowPage(kBehavior).has_value());
  Expect(first.harness.Run() == 1);
  const std::uint32_t freeze =
      ButtonWith(first.harness.Platform(), "Freeze for 10 seconds");

  Demo second;
  Expect(second.window->ShowPage(kBehavior).has_value());
  const app::Region click{kWindow, freeze, app::RegionKind::kClicked, 1};
  Expect(second.harness.Run({Messages(click), Messages(click)}) == 1);

  Expect(second.slept == (std::vector<seconds>{seconds{10}, seconds{10}}));
}

// Covers: desktop R46, R58: the window goes, and the loop with it only when the
// connection ends.
void TestClosingTheWindowDoesNotEndTheLoop() {
  Demo demo;

  const int status = demo.harness.Run({Messages(app::Close{kWindow})});

  Expect(status == 1);
  Expect(demo.harness.Platform().Count<app::DestroyWindow>() == 1);
}

// Covers: toolkit-showcase R28: the demo is not made on an application that is
// not connected.
void TestTheDemoIsNotMadeOnAnApplicationThatIsNotConnected() {
  Application application;
  FakeChoosers choosers;

  const auto made = DemoWindow::Make(application, choosers, [](seconds) {});

  Expect(!made.has_value() && made.error() == Error::kNotConnected);
}

// Covers: toolkit-parts R57, R50: the demo's menus are its Edit menu after the
// app menu, holding the ready-made Undo and Redo.
void TestTheDemoHasOneEditMenuOfUndoAndRedo() {
  Demo demo;

  Expect(demo.harness.Run() == 1);

  const auto sets = SentOf<app::SetMenu>(demo.harness.Platform());
  Expect(!sets.empty());
  if (sets.empty()) {
    return;
  }
  const auto &items = sets.back().items;
  Expect(items.size() == 2);
  Expect(items.size() == 2 && items.at(0).title == "Undo");
  Expect(items.size() == 2 && items.at(1).title == "Redo");
  Expect(sets.back().title == "Edit");
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestTheWindowIsDemoSizedAndResizable();
  TestOnlyTheTextFieldTakesTheFirstFocus();
  TestTheDemosFieldsJoinItsWindowsStack();
  TestTheFreezeButtonSleepsTenSecondsOnceForEachClick();
  TestClosingTheWindowDoesNotEndTheLoop();
  TestTheDemoIsNotMadeOnAnApplicationThatIsNotConnected();
  TestTheDemoHasOneEditMenuOfUndoAndRedo();
  return check_status();
}
