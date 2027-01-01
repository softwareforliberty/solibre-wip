// Covers: toolkit-showcase R34
//
// Every public widget class of the toolkit shows on a demo page: the classes
// are read from the toolkit's headers, and each must be in the tree of a page,
// or be held by the demo's window, its menu bar, or a window a page's button
// opens. A class on no page fails the test, naming it, and so does a demo
// with no tooltip.
// jscpd:ignore-start (a test names the headers it uses)
#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <set>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../libraries/org.solibre.toolkit/tests/api/harness.h"
#include "../../../../libraries/org.solibre.toolkit/tests/fake_platform.h"
#include "api/testing.h"
#include "class_scan.h"
#include "demo_probes.h"
#include "demo_window.h"
#include "protocol/app.h"
#include "run_demo.h"
// jscpd:ignore-end

namespace {

namespace app = solibre::display::protocol::app;
using solibre::demo::DemoWindow;
using solibre::demo::testing::ButtonWith;
using solibre::demo::testing::ClassesDeclaredIn;
using solibre::demo::testing::DemoHarness;
using solibre::demo::testing::FakeChoosers;
using solibre::demo::testing::WidgetClassesAmong;
using solibre::testing::Expect;
using solibre::toolkit::detail::AnyTooltip;
using solibre::toolkit::detail::ClassesIn;
using solibre::toolkit::testing::Messages;
using solibre::toolkit::testing::SentOf;
using std::chrono::seconds;

constexpr std::uint32_t kWindow = 1;
// The pages' places in the sidebar: Controls, and Windows & dialogs.
constexpr std::size_t kControls = 1;
constexpr std::size_t kWindows = 6;
constexpr const char *kPublicHeaders =
    "src/libraries/org.solibre.toolkit/include/solibre/toolkit";

// The classes the spec adds by name: the ones that are no widget.
const std::set<std::string> kExplicit{"PopUpMenu", "Menu", "MenuItem",
                                      "FileChooser"};

// The classes no page shows yet, each until its section comes (basic-widgets
// R41). A listed class that a page shows fails, so no name outlives that.
const std::set<std::string> kNotShownYet{"CollapsibleSection", "GroupBox",
                                         "InputDialog", "NumberField",
                                         "ProgressDialog"};

// The classes of every public header of the toolkit.
std::vector<solibre::demo::testing::ScannedClass> ScannedClasses() {
  std::vector<std::filesystem::path> headers;
  std::error_code error;
  for (const auto &entry :
       std::filesystem::directory_iterator(kPublicHeaders, error)) {
    if (entry.path().extension() == ".h") {
      headers.push_back(entry.path());
    }
  }
  std::ranges::sort(headers);
  std::vector<solibre::demo::testing::ScannedClass> classes;
  for (const auto &header : headers) {
    std::ifstream file(header);
    const std::string text((std::istreambuf_iterator<char>(file)),
                           std::istreambuf_iterator<char>());
    const auto found = ClassesDeclaredIn(text);
    classes.insert(classes.end(), found.begin(), found.end());
  }
  return classes;
}

// The classes of `expected` that `shown` lacks, in order.
std::vector<std::string> Missing(const std::set<std::string> &expected,
                                 const std::set<std::string> &shown) {
  std::vector<std::string> missing;
  std::ranges::copy_if(
      expected, std::back_inserter(missing),
      [&shown](const std::string &name) { return !shown.contains(name); });
  return missing;
}

// What the check finds wrong: each class of `expected` on no page, but for
// those `not_yet` lists, and each listed one that a page does show.
std::vector<std::string> Faults(const std::set<std::string> &expected,
                                const std::set<std::string> &shown,
                                const std::set<std::string> &not_yet) {
  std::vector<std::string> faults;
  for (const std::string &name : Missing(expected, shown)) {
    if (!not_yet.contains(name)) {
      faults.push_back(name + " appears on no page");
    }
  }
  for (const std::string &name : not_yet) {
    if (shown.contains(name)) {
      faults.push_back(name + " is on a page, so leaves kNotShownYet");
    }
  }
  return faults;
}

// The demo's window made on a harness, as the app makes it, with its menus.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)
struct Rig {
  Rig() {
    solibre::demo::AddDemoMenus(harness.App());
    auto made = DemoWindow::Make(harness.App(), choosers, [](seconds) {});
    Expect(made.has_value(),
           made ? ""
                : "the window was refused, error " +
                      std::to_string(static_cast<int>(made.error())));
    if (made) {
      window = std::move(*made);
    }
  }

  // The click of the button with `title`, found by a first run.
  static app::Region Click(const std::string &title) {
    Rig first;
    Expect(first.harness.Run() == 1);
    return app::Region{.window = kWindow,
                       .region = ButtonWith(first.harness.Platform(), title),
                       .kind = app::RegionKind::kClicked,
                       .count = 1};
  }

  DemoHarness harness;
  FakeChoosers choosers;
  std::unique_ptr<DemoWindow> window;
};
// NOLINTEND(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)

// The classes of each page's tree, and those the window holds, which the
// pages' trees do not: the split view, the page stack, the stack sidebar and
// its list.
std::set<std::string> ShownByTheWindow(const Rig &rig) {
  std::set<std::string> shown;
  for (std::size_t index = 0; index < rig.window->PageCount(); ++index) {
    const auto classes = ClassesIn(*rig.window->Page(index));
    shown.insert(classes.begin(), classes.end());
  }
  const auto held = ClassesIn(rig.window->Content());
  for (const char *name :
       {"SplitView", "PageStack", "StackSidebar", "SidebarList"}) {
    if (held.contains(name)) {
      shown.insert(name);
    }
  }
  return shown;
}

// Whether the menu bar the demo sent holds a menu of items.
bool MenuBarHoldsItems(Rig &rig) {
  Expect(rig.harness.Run() == 1);
  const auto menus = SentOf<app::SetMenu>(rig.harness.Platform());
  return std::ranges::any_of(
      menus, [](const auto &menu) { return !menu.items.empty(); });
}

// Whether a click on the button with `title` makes a window or a pop-up of
// the kind `opens` says.
template <typename Opens>
bool ClickOpens(std::size_t page, const std::string &title, Opens opens) {
  const app::Region click = Rig::Click(title);
  Rig rig;
  // A button opens a window or a pop-up only on the page that is shown.
  Expect(rig.window->ShowPage(page).has_value());
  // The window is shown after the first turn, which a pop-up needs.
  Expect(rig.harness.Run({Messages(), Messages(click)}) == 1);
  return opens(rig);
}

void TestTheScannerFindsTheLeafWidgetsAndDialogsButNoBase() {
  const auto widgets = WidgetClassesAmong(ScannedClasses());

  for (const char *name : {"Button", "Checkbox", "RadioGroup", "Select",
                           "SidebarList", "SplitView", "PageStack",
                           "StackSidebar", "PromptDialog", "MessageDialog"}) {
    Expect(widgets.contains(name), std::string(name) + " is not scanned");
  }
  // A base, a core under a template, an object that is no widget.
  for (const char *name : {"Widget", "Container", "Dialog", "SelectCore",
                           "SidebarListCore", "Application", "FileChooser"}) {
    Expect(!widgets.contains(name), std::string(name) + " is scanned");
  }
}

void TestAClassOnNoPageIsNamed() {
  const std::set<std::string> expected{"Checkbox", "Row", "Switch"};

  const auto missing = Missing(expected, {"Row"});

  Expect(missing == (std::vector<std::string>{"Checkbox", "Switch"}));
}

// Covers: basic-widgets R41
void TestAClassOnNoPageAndNotListedIsAFault() {
  const auto faults = Faults({"Row", "Switch"}, {"Row"}, {});

  Expect(faults == (std::vector<std::string>{"Switch appears on no page"}));
}

// Covers: basic-widgets R41
void TestAListedClassOnNoPageIsAccepted() {
  const auto faults = Faults({"Row", "Switch"}, {"Row"}, {"Switch"});

  Expect(faults.empty());
}

// Covers: basic-widgets R41
void TestAListedClassThatAPageShowsIsAFault() {
  const auto faults = Faults({"Row", "Switch"}, {"Row", "Switch"}, {"Switch"});

  Expect(faults == (std::vector<std::string>{
                       "Switch is on a page, so leaves kNotShownYet"}));
}

void TestEveryPublicWidgetClassAppearsOnAPage() {
  Rig rig;
  std::set<std::string> expected = WidgetClassesAmong(ScannedClasses());
  expected.insert(kExplicit.begin(), kExplicit.end());
  std::set<std::string> shown = ShownByTheWindow(rig);
  // A window class shows when a button of a page opens one.
  if (ClickOpens(kControls, "Pop-up", [](Rig &opened) {
        return !SentOf<app::OpenPopUp>(opened.harness.Platform()).empty();
      })) {
    shown.insert("PopUpMenu");
  }
  const auto opens_a_window = [](Rig &opened) {
    return SentOf<app::CreateWindow>(opened.harness.Platform()).size() == 2;
  };
  if (ClickOpens(kWindows, "Show Dialog", opens_a_window)) {
    shown.insert("PromptDialog");
  }
  if (ClickOpens(kWindows, "Show Message", opens_a_window)) {
    shown.insert("MessageDialog");
  }
  if (ClickOpens(kWindows, "Open\xE2\x80\xA6", [](Rig &opened) {
        return opened.choosers.Shown().size() == 1;
      })) {
    shown.insert("FileChooser");
  }
  if (MenuBarHoldsItems(rig)) {
    shown.insert("Menu");
    shown.insert("MenuItem");
  }

  for (const std::string &fault : Faults(expected, shown, kNotShownYet)) {
    Expect(false, fault);
  }
}

void TestSomeWidgetOfAPageHasATooltip() {
  const Rig rig;
  bool any = false;
  for (std::size_t index = 0; index < rig.window->PageCount(); ++index) {
    any = any || AnyTooltip(*rig.window->Page(index));
  }

  Expect(any, "tooltip appears on no page");
}

}  // namespace

int main() {
  TestTheScannerFindsTheLeafWidgetsAndDialogsButNoBase();
  TestAClassOnNoPageIsNamed();
  TestAClassOnNoPageAndNotListedIsAFault();
  TestAListedClassOnNoPageIsAccepted();
  TestAListedClassThatAPageShowsIsAFault();
  TestEveryPublicWidgetClassAppearsOnAPage();
  TestSomeWidgetOfAPageHasATooltip();
  return check_status();
}
