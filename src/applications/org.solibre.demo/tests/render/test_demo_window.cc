// Covers: toolkit-showcase R28, R29, R31, R42
//
// The demo's window through the toolkit's public API over a fake platform: the
// window's size, title and menus, the field that takes the first focus, the
// fields that join its undo stack, the freeze through `Sleep` for 10 seconds,
// the page a click on the sidebar's About row opens, and the close that no
// longer ends `Run`.
#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../../../../../tests/support/cxx/pipe.h"
#include "../../../../libraries/org.solibre.file-chooser/tests/support/fakes.h"
#include "../../../../libraries/org.solibre.file-operations/tests/support/fakes.h"
#include "../../../../libraries/org.solibre.toolkit/tests/api/edit_field.h"
#include "../../../../libraries/org.solibre.toolkit/tests/api/harness.h"
#include "../../../../libraries/org.solibre.toolkit/tests/api/in_turns.h"
#include "../../../../libraries/org.solibre.toolkit/tests/fake_platform.h"
#include "../../../../libraries/org.solibre.toolkit/tests/menu_lists.h"
#include "config_watch.h"
#include "core/pages.h"
#include "demo_probes.h"
#include "demo_window.h"
#include "pages/section.h"
#include "protocol/app.h"
#include "run_demo.h"
#include "solibre/toolkit/application.h"
#include "solibre/toolkit/column.h"
#include "solibre/toolkit/error.h"
#include "solibre/toolkit/separator.h"
#include "solibre/toolkit/stack_sidebar.h"
#include "solibre/toolkit/window.h"

// The numbers are ids and the spec's sizes.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace app = solibre::display::protocol::app;
using solibre::config::WatchedConfig;
using solibre::demo::DemoWindow;
using solibre::demo::RunDemo;
using solibre::demo::testing::ButtonWith;
using solibre::demo::testing::DemoHarness;
using solibre::demo::testing::FakeChoosers;
using solibre::demo::testing::ParentOf;
using solibre::demo::testing::RowNode;
using solibre::filechooser::testing::FakePins;
using solibre::testing::Expect;
using solibre::testing::Pipe;
using solibre::toolkit::Application;
using solibre::toolkit::Column;
using solibre::toolkit::Error;
using solibre::toolkit::Separator;
using solibre::toolkit::SidebarMode;
using solibre::toolkit::testing::Batch;
using solibre::toolkit::testing::EditField;
using solibre::toolkit::testing::Failed;
using solibre::toolkit::testing::FakePlatform;
using solibre::toolkit::testing::InTurns;
using solibre::toolkit::testing::LastFor;
using solibre::toolkit::testing::Messages;
using solibre::toolkit::testing::SentOf;
using solibre::toolkit::testing::SubmitField;
using std::chrono::seconds;

// The window's id, and the places of the pages in the sidebar.
constexpr std::uint32_t kWindow = 1;
constexpr std::size_t kText = 0;
constexpr std::size_t kControls = 1;
constexpr std::size_t kIcons = 3;
constexpr std::size_t kLayout = 4;
constexpr std::size_t kWindowParts = 5;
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

// Covers: toolkit-demo R58: the freeze button sleeps ten seconds once for
// each click.
void TestTheFreezeButtonSleepsTenSecondsOnceForEachClick() {
  Demo first;
  Expect(first.window->ShowPage(kBehavior).has_value());
  Expect(first.harness.Run() == 1);
  const std::uint32_t freeze =
      ButtonWith(first.harness.Platform(), "Freeze for 10 seconds");

  Demo second;
  Expect(second.window->ShowPage(kBehavior).has_value());
  const app::Region click{.window = kWindow,
                          .region = freeze,
                          .kind = app::RegionKind::kClicked,
                          .count = 1};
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
  const auto edit = std::ranges::find_if(
      sets, [](const auto &set) { return set.title == "Edit"; });
  Expect(edit != sets.end());
  if (edit == sets.end()) {
    return;
  }
  const auto &items = edit->items;
  Expect(items.size() == 2);
  Expect(items.size() == 2 && items.at(0).title == "Undo");
  Expect(items.size() == 2 && items.at(1).title == "Redo");
}

// The last `set-menu` of the menu titled `title`; the first message made, with
// no items, when the demo sent none.
solibre::toolkit::testing::Listed<app::SetMenu> LastMenuTitled(
    const FakePlatform &platform, const std::string &title) {
  solibre::toolkit::testing::Listed<app::SetMenu> last;
  for (const auto &set : SentOf<app::SetMenu>(platform)) {
    if (set.title == title) {
      last = set;
    }
  }
  return last;
}

// Covers: toolkit-polish R51: the View menu follows Edit, holding a checkable
// `Check Mark`, checked at first, then a plain `Plain Item`.
void TestTheViewMenuFollowsEditWithACheckMarkAndAPlainItem() {
  Demo demo;

  Expect(demo.harness.Run() == 1);

  const auto sets = SentOf<app::SetMenu>(demo.harness.Platform());
  Expect(!sets.empty() && sets.back().title == "View");
  const auto view = LastMenuTitled(demo.harness.Platform(), "View");
  Expect(view.items.size() == 2);
  if (view.items.size() != 2) {
    return;
  }
  Expect(view.items.at(0).title == "Check Mark" && view.items.at(0).checkable &&
         view.items.at(0).checked);
  Expect(view.items.at(1).title == "Plain Item" && !view.items.at(1).checkable);
  Expect(!LastMenuTitled(demo.harness.Platform(), "Edit").items.empty());
}

// The ids of the View menu's items, `Check Mark` then `Plain Item`, as a first
// run of the demo sends them; empty when the menu does not have the two.
std::vector<std::uint32_t> ViewItemIds() {
  Demo probe;
  Expect(probe.harness.Run() == 1);
  const auto view = LastMenuTitled(probe.harness.Platform(), "View");
  Expect(view.items.size() == 2);
  if (view.items.size() != 2) {
    return {};
  }
  return {view.items.at(0).item, view.items.at(1).item};
}

// Runs the demo with the picks of View item `ids[which]`, one per entry of
// `picks`, and gives whether `Check Mark` is checked after; true when there is
// no such item, so a missing menu fails the test that expects it cleared.
bool CheckMarkAfterPicks(const std::vector<std::uint32_t> &ids,
                         const std::vector<std::size_t> &picks) {
  Demo demo;
  std::vector<solibre::toolkit::testing::Batch> turns;
  turns.reserve(picks.size());
  for (const std::size_t which : picks) {
    turns.emplace_back(Messages(app::Picked{ids.at(which)}));
  }
  Expect(demo.harness.Run(turns) == 1);
  const auto view = LastMenuTitled(demo.harness.Platform(), "View");
  return view.items.empty() || view.items.at(0).checked;
}

// Covers: toolkit-polish R51: picking `Check Mark` clears its mark.
void TestPickingTheCheckMarkClearsItsMark() {
  const auto ids = ViewItemIds();
  Expect(!ids.empty() && !CheckMarkAfterPicks(ids, {0}));
}

// Covers: toolkit-polish R51: picking `Check Mark` again sets its mark.
void TestPickingTheCheckMarkAgainSetsItsMark() {
  const auto ids = ViewItemIds();
  Expect(!ids.empty() && CheckMarkAfterPicks(ids, {0, 0}));
}

// Covers: toolkit-polish R51: picking `Plain Item` changes nothing.
void TestPickingThePlainItemDoesNothing() {
  const auto ids = ViewItemIds();
  Expect(!ids.empty() && CheckMarkAfterPicks(ids, {1}));
}

// What a run of the demo gives, which a run with the same pages gives again:
// the node of a sidebar row, of the sidebar's search field and of the split
// view that holds the sidebar, whose width the worker reports.
struct Ids {
  std::uint32_t split = 0;
  std::uint32_t search = 0;
  std::uint32_t about = 0;
  std::uint32_t expand_controls = 0;
  std::uint32_t switch_row = 0;
  std::uint32_t count = 0;
  std::uint32_t controls = 0;
  std::uint32_t shows_page = 0;
};

// The node of the last `set-switch` or `set-button` the app sent with `label`
// as the role's name; 0 when none.
template <typename Set>
std::uint32_t NodeLabeled(const FakePlatform &platform,
                          const std::string &label) {
  std::uint32_t node = 0;
  for (const auto &set : SentOf<Set>(platform)) {
    if (set.item.label == label) {
      node = set.node;
    }
  }
  return node;
}

Ids IdsOfTheDemo() {
  Demo demo;
  Expect(demo.harness.Run() == 1);
  const FakePlatform &platform = demo.harness.Platform();
  Ids ids;
  for (const auto &set : SentOf<app::SetBox>(platform)) {
    if (set.report_size) {
      ids.split = set.node;
    }
  }
  for (const auto &set : SentOf<app::SetField>(platform)) {
    if (set.placeholder == "Search") {
      // The sidebar's field is the last made: the pages' come before it.
      ids.search = std::max(ids.search, set.node);
    }
  }
  ids.about = RowNode(platform, "About");
  ids.expand_controls = RowNode(platform, "Expand Controls");
  ids.switch_row = RowNode(platform, "Switch");
  ids.count = ButtonWith(platform, "Count");
  ids.controls = RowNode(platform, "Controls");
  ids.shows_page =
      NodeLabeled<app::SetSwitch>(platform, "Selecting a page shows it");
  Expect(ids.controls != 0 && ids.shows_page != 0);
  Expect(ids.split != 0 && ids.search != 0 && ids.about != 0);
  Expect(ids.expand_controls != 0 && ids.switch_row != 0 && ids.count != 0);
  return ids;
}

// The worker's report that the split view is as wide as the demo's window,
// so the sidebar shows in full.
Batch Wide(const Ids &ids) {
  return Messages(app::BoxSized{
      .window = kWindow, .node = ids.split, .width = 900, .height = 640});
}

app::Region ClickOn(std::uint32_t node) {
  return app::Region{.window = kWindow,
                     .region = node,
                     .kind = app::RegionKind::kClicked,
                     .count = 1};
}

// The switch `flipped` of the demo's window turned off, as the run's `nth`
// flip.
app::Flipped SwitchedOff(std::uint32_t flipped, std::uint32_t nth = 1) {
  return app::Flipped{
      .window = kWindow, .node = flipped, .serial = nth, .on = false};
}

// The same, turned on.
app::Flipped SwitchedOn(std::uint32_t flipped, std::uint32_t nth = 1) {
  app::Flipped flip = SwitchedOff(flipped, nth);
  flip.on = true;
  return flip;
}

// That the Controls page is shown and was scrolled once, to its Switch
// section's heading.
void ExpectControlsScrolledToSwitch(Demo &demo) {
  Expect(demo.window->Shown() == kControls);
  const auto scrolls = SentOf<app::ScrollTo>(demo.harness.Platform());
  Expect(scrolls.size() == 1);
  const std::uint32_t heading =
      solibre::demo::testing::HeadingNode(demo.harness.Platform(), "Switch");
  Expect(heading != 0);
  Expect(scrolls.size() == 1 && scrolls.at(0).target == heading);
}

// Covers: toolkit-showcase R16: searching `Switch` in the sidebar and
// pressing Enter shows the Controls page, scrolled to its Switch section.
void TestSearchingSwitchShowsTheControlsPageAtItsSwitchSection() {
  const Ids ids = IdsOfTheDemo();
  Demo demo;

  InTurns(demo.harness,
          {[] {},
           [&] { EditField(demo.harness, kWindow, ids.search, "", "Switch"); },
           [&] { SubmitField(demo.harness, kWindow, ids.search); }, [] {}},
          {Wide(ids)});

  ExpectControlsScrolledToSwitch(demo);
}

// Covers: toolkit-showcase R13, R30: a click on a page's child row shows the
// page and scrolls it to the section's heading.
void TestAChildRowScrollsItsPageToTheSection() {
  const Ids ids = IdsOfTheDemo();
  Demo demo;

  Expect(demo.harness.Run({Wide(ids), Messages(ClickOn(ids.expand_controls)),
                           Messages(ClickOn(ids.switch_row))}) == 1);

  ExpectControlsScrolledToSwitch(demo);
}

// Covers: toolkit-showcase R28: the sidebar's About row opens the toolkit's
// About window, once: a second click raises it.
void TestTheSidebarsAboutRowOpensTheAboutWindowOnce() {
  const Ids ids = IdsOfTheDemo();
  Demo demo;

  Expect(demo.harness.Run({Wide(ids), Messages(ClickOn(ids.about)),
                           Messages(ClickOn(ids.about))}) == 1);

  const auto creates = SentOf<app::CreateWindow>(demo.harness.Platform());
  Expect(creates.size() == 2);
  Expect(creates.size() == 2 && creates.at(1).title.starts_with("About"));
}

// Covers: toolkit-showcase R32: with `Selecting a page shows it` switched
// off, a click on a page's parent row only expands it; left on, it shows it.
void TestTheSwitchDecidesWhatAClickOnAParentRowDoes() {
  const Ids ids = IdsOfTheDemo();
  Demo on;
  Expect(on.harness.Run({Wide(ids), Messages(ClickOn(ids.controls))}) == 1);
  Expect(on.window->Shown() == kControls);

  Demo off;
  Expect(off.harness.Run({Wide(ids), Messages(SwitchedOff(ids.shows_page)),
                          Messages(ClickOn(ids.controls))}) == 1);
  Expect(off.window->Shown() == 0);
}

// Covers: toolkit-showcase R32: the Window parts page names the select
// `Sidebar mode`, and the select offers `Automatic`, `Full`, `Compact` and
// `Hidden`, with `Automatic` selected.
void TestTheSidebarModeSelectIsNamedAndOffersTheFourModes() {
  Demo demo;
  Expect(demo.window->ShowPage(kWindowParts).has_value());
  Expect(demo.harness.Run() == 1);
  const FakePlatform &platform = demo.harness.Platform();
  Expect(solibre::demo::testing::TextNode(platform, "Sidebar mode") != 0);
  const std::uint32_t mode = NodeLabeled<app::SetButton>(platform, "Automatic");
  Expect(mode != 0);

  Demo opened;
  Expect(opened.window->ShowPage(kWindowParts).has_value());
  Expect(opened.harness.Run({Messages(ClickOn(mode))}) == 1);
  const auto opens = SentOf<app::OpenPopUp>(opened.harness.Platform());
  Expect(opens.size() == 1);
  std::vector<std::string> titles;
  for (const auto &item : opens.back().items) {
    titles.push_back(item.title);
  }
  Expect(titles ==
         (std::vector<std::string>{"Automatic", "Full", "Compact", "Hidden"}));
}

// The text the last `set-text` of `node` gave.
std::string LastTextOf(const FakePlatform &platform, std::uint32_t node) {
  std::string text;
  for (const auto &set : SentOf<app::SetText>(platform)) {
    if (set.node == node) {
      text = set.text;
    }
  }
  return text;
}

// The state the last `set-choice` of `node` gave.
app::ChoiceState LastStateOf(const FakePlatform &platform, std::uint32_t node) {
  auto state = app::ChoiceState::kOff;
  for (const auto &set : SentOf<app::SetChoice>(platform)) {
    if (set.node == node) {
      state = set.state;
    }
  }
  return state;
}

// The demo with `page` shown, and its first messages sent.
class Shown {
 public:
  explicit Shown(std::size_t page) {
    Expect(demo_.window->ShowPage(page).has_value());
    Expect(demo_.harness.Run() == 1);
  }

  // What the demo sent while it ran.
  [[nodiscard]] const FakePlatform &Platform() {
    return demo_.harness.Platform();
  }

 private:
  Demo demo_;
};

// The choice of the checkbox or radio option whose text is `text`.
std::uint32_t ChoiceNode(const FakePlatform &platform,
                         const std::string &text) {
  const std::uint32_t node = solibre::demo::testing::ButtonWith(platform, text);
  Expect(node != 0);
  return node;
}

// Covers: toolkit-showcase R32, R42: a click on `All fruit` ticks the three
// fruit and the caption names them; a click on it again clears them.
void TestAllFruitTicksTheFruitAndTheCaptionNamesThem() {
  Shown probe(kControls);
  const FakePlatform &seen = probe.Platform();
  const std::uint32_t all = ChoiceNode(seen, "All fruit");
  const std::uint32_t caption =
      solibre::demo::testing::TextNode(seen, "Ticked: none");
  Expect(caption != 0);
  const std::array<std::uint32_t, 3> fruit{ChoiceNode(seen, "Apples"),
                                           ChoiceNode(seen, "Pears"),
                                           ChoiceNode(seen, "Plums")};

  Demo demo;
  Expect(demo.window->ShowPage(kControls).has_value());
  Expect(demo.harness.Run(
             {Messages(app::Chosen{.window = kWindow,
                                   .node = all,
                                   .serial = 1,
                                   .state = app::ChoiceState::kOn})}) == 1);
  const FakePlatform &platform = demo.harness.Platform();
  for (const std::uint32_t node : fruit) {
    Expect(LastStateOf(platform, node) == app::ChoiceState::kOn);
  }
  Expect(LastStateOf(platform, all) == app::ChoiceState::kOn);
  Expect(LastTextOf(platform, caption) == "Ticked: Apples, Pears, Plums");

  Demo cleared;
  Expect(cleared.window->ShowPage(kControls).has_value());
  Expect(cleared.harness.Run(
             {Messages(app::Chosen{.window = kWindow,
                                   .node = all,
                                   .serial = 1,
                                   .state = app::ChoiceState::kOn}),
              Messages(app::Chosen{.window = kWindow,
                                   .node = all,
                                   .serial = 2,
                                   .state = app::ChoiceState::kOff})}) == 1);
  for (const std::uint32_t node : fruit) {
    Expect(LastStateOf(cleared.harness.Platform(), node) ==
           app::ChoiceState::kOff);
  }
  Expect(LastTextOf(cleared.harness.Platform(), caption) == "Ticked: none");
}

// Covers: toolkit-showcase R32, R42: choosing `Large` in the radio group
// changes the caption beside it from `Size: Medium` to `Size: Large`.
void TestChoosingASizeChangesTheSizeCaption() {
  Shown probe(kControls);
  const FakePlatform &seen = probe.Platform();
  const std::uint32_t large = ChoiceNode(seen, "Large");
  const std::uint32_t caption =
      solibre::demo::testing::TextNode(seen, "Size: Medium");
  Expect(caption != 0);

  Demo demo;
  Expect(demo.window->ShowPage(kControls).has_value());
  Expect(demo.harness.Run(
             {Messages(app::Chosen{.window = kWindow,
                                   .node = large,
                                   .serial = 1,
                                   .state = app::ChoiceState::kOn})}) == 1);

  Expect(LastTextOf(demo.harness.Platform(), caption) == "Size: Large");
}

// The box of the slider the label `name` names, which takes its name; 0 when
// none does.
std::uint32_t SliderNode(const FakePlatform &platform,
                         const std::string &name) {
  for (const auto &set : SentOf<app::SetBox>(platform)) {
    if (set.item.label == name) {
      return set.node;
    }
  }
  return 0;
}

// The nodes added to `parent`, in the order they were.
std::vector<std::uint32_t> ChildrenOf(const FakePlatform &platform,
                                      std::uint32_t parent) {
  std::vector<std::uint32_t> children;
  for (const auto &add : SentOf<app::NodeAdd>(platform)) {
    if (add.parent == parent) {
      children.push_back(add.node);
    }
  }
  return children;
}

// The first node added to `parent`; 0 when none was.
std::uint32_t FirstChild(const FakePlatform &platform, std::uint32_t parent) {
  const auto children = ChildrenOf(platform, parent);
  return children.empty() ? 0 : children.front();
}

// The shares, of 65,535, that the filled part of `slider`'s track takes: the
// first of its two parts, or the second of a track that runs down from the
// maximum.
std::uint16_t FilledShare(const FakePlatform &platform, std::uint32_t slider) {
  const std::uint32_t track = FirstChild(platform, slider);
  const auto parts = ChildrenOf(platform, track);
  const std::size_t filled =
      LastFor<app::SetBox>(platform, track).direction == app::Direction::kColumn
          ? 1
          : 0;
  return parts.size() == 2
             ? LastFor<app::SetBox>(platform, parts.at(filled)).item.grow
             : 0;
}

// A left press `y` units down an upright slider's box of 120, whose track runs
// from 112, its minimum, to 8.
Batch PressDown(std::uint32_t slider, int y) {
  return Messages(app::BoxPointer{.window = kWindow,
                                  .node = slider,
                                  .kind = app::BoxPointerKind::kPress,
                                  .button = app::BoxButton::kLeft,
                                  .x = 12 * 256,
                                  .y = y * 256,
                                  .width = 24 * 256,
                                  .height = 120 * 256,
                                  .modifiers = 0,
                                  .time = 0});
}

// A left press 101 units along a horizontal slider's box of 160, whose track
// runs from 8 to 152: 64.6 of 100, clear of the knob.
Batch PressAlong(std::uint32_t slider) {
  return Messages(app::BoxPointer{.window = kWindow,
                                  .node = slider,
                                  .kind = app::BoxPointerKind::kPress,
                                  .button = app::BoxButton::kLeft,
                                  .x = 101 * 256,
                                  .y = 12 * 256,
                                  .width = 160 * 256,
                                  .height = 24 * 256,
                                  .modifiers = 0,
                                  .time = 0});
}

// Covers: canvas-slider R27, R29: a press on the `Volume` slider changes the
// caption beside it, to the value rounded to a whole number.
void TestMovingTheVolumeSliderChangesItsCaption() {
  Shown probe(kControls);
  const FakePlatform &seen = probe.Platform();
  const std::uint32_t slider = SliderNode(seen, "Volume");
  const std::uint32_t caption =
      solibre::demo::testing::TextNode(seen, "Volume: 40");
  Expect(slider != 0 && caption != 0);

  Demo demo;
  Expect(demo.window->ShowPage(kControls).has_value());
  Expect(demo.harness.Run({PressAlong(slider)}) == 1);

  Expect(LastTextOf(demo.harness.Platform(), caption) == "Volume: 65");
}

// Covers: canvas-slider R27: the section has a slider with a step of 25, a
// disabled one and a vertical one, 120 high.
void TestTheSliderSectionHasASteppedADisabledAndAVerticalSlider() {
  Shown probe(kControls);
  const FakePlatform &seen = probe.Platform();
  const std::uint32_t stepped = SliderNode(seen, "Step");
  const std::uint32_t disabled = SliderNode(seen, "Disabled");
  const std::uint32_t vertical = SliderNode(seen, "Vertical");
  Expect(stepped != 0 && disabled != 0 && vertical != 0);
  Expect(!LastFor<app::SetBox>(seen, disabled).item.enabled);
  Expect(LastFor<app::SetBox>(seen, vertical).item.height == 120);
  // Its track runs down it.
  Expect(LastFor<app::SetBox>(seen, FirstChild(seen, vertical)).direction ==
         app::Direction::kColumn);

  Demo demo;
  Expect(demo.window->ShowPage(kControls).has_value());
  Expect(demo.harness.Run({PressAlong(stepped)}) == 1);

  // The press goes to 75, so the track's filled part, the first of its two,
  // takes three quarters of the 65,535 shares.
  const FakePlatform &platform = demo.harness.Platform();
  const std::uint32_t filled =
      FirstChild(platform, FirstChild(platform, stepped));
  Expect(LastFor<app::SetBox>(platform, filled).item.grow == 49151);
}

// Covers: slider-follow-ups R20: beside `Vertical` stand a vertical slider at
// 50 with a step of 25 and a disabled one at 40, each 120 high.
void TestTheSliderSectionHasUprightSteppedAndDisabledSliders() {
  Shown probe(kControls);
  const FakePlatform &seen = probe.Platform();
  const std::uint32_t stepped = SliderNode(seen, "Vertical step");
  const std::uint32_t disabled = SliderNode(seen, "Vertical disabled");
  Expect(stepped != 0 && disabled != 0);
  for (const std::uint32_t slider : {stepped, disabled}) {
    Expect(LastFor<app::SetBox>(seen, slider).item.height == 120);
    Expect(LastFor<app::SetBox>(seen, FirstChild(seen, slider)).direction ==
           app::Direction::kColumn);
  }
  Expect(LastFor<app::SetBox>(seen, stepped).item.enabled);
  Expect(!LastFor<app::SetBox>(seen, disabled).item.enabled);
  Expect(FilledShare(seen, stepped) == 32768);
  Expect(FilledShare(seen, disabled) == 26214);

  Demo demo;
  Expect(demo.window->ShowPage(kControls).has_value());
  // 73 of 100, which the step takes to 75.
  Expect(demo.harness.Run({PressDown(stepped, 36)}) == 1);
  Expect(FilledShare(demo.harness.Platform(), stepped) == 49151);
}

// A slider of the section that has tick marks, as the spec gives it.
struct Marked {
  const char *name;
  bool upright;
  // The filled share of its value, and of the value a press 101 units along
  // it, or 36 down it, takes it to.
  std::uint16_t shown;
  std::uint16_t pressed;
  std::size_t marks;
};

// `Tick marks, locked` is moved apart, as only its marks move it.
constexpr std::array<Marked, 4> kMarked{{
    {.name = "Tick marks",
     .upright = false,
     .shown = 29491,
     .pressed = 42325,
     .marks = 11},
    {.name = "Tick marks, step",
     .upright = false,
     .shown = 32768,
     .pressed = 39321,
     .marks = 11},
    {.name = "Vertical marks",
     .upright = true,
     .shown = 26214,
     .pressed = 47891,
     .marks = 5},
    {.name = "Vertical marks, step",
     .upright = true,
     .shown = 32768,
     .pressed = 45875,
     .marks = 11},
}};
constexpr const char *kLocked = "Tick marks, locked";

// The node of the slider `name` on the Controls page.
std::uint32_t ControlsSlider(const std::string &name) {
  Shown probe(kControls);
  const std::uint32_t slider = SliderNode(probe.Platform(), name);
  Expect(slider != 0);
  return slider;
}

// The worker's report that `slider` is 160 units long, or 120 upright, which
// its tick marks wait for.
Batch Heard(std::uint32_t slider, bool upright) {
  return Messages(app::BoxSized{.window = kWindow,
                                .node = slider,
                                .width = upright ? 44 : 160,
                                .height = upright ? 120 : 44});
}

// How many tick marks `slider` shows: one less than the cells of its third
// line, the last it was given.
std::size_t MarkCount(const FakePlatform &platform, std::uint32_t slider) {
  const auto adds = SentOf<app::NodeAdd>(platform);
  std::uint32_t line = 0;
  std::size_t from = 0;
  std::size_t lines = 0;
  for (std::size_t at = 0; at < adds.size(); ++at) {
    if (adds[at].parent == slider) {
      line = adds[at].node;
      from = at;
      ++lines;
    }
  }
  std::size_t cells = 0;
  for (std::size_t at = from + 1; at < adds.size(); ++at) {
    cells += adds[at].parent == line ? 1U : 0U;
  }
  return lines < 3 || cells == 0 ? 0 : cells - 1;
}

// Covers: slider-follow-ups R20: five sliders have tick marks, each with a
// linked label and its value, the upright ones 120 high, and each shows every
// mark of its form.
void TestTheSliderSectionsMarkedSlidersShowEveryMark() {
  for (const Marked &slider : kMarked) {
    Shown probe(kControls);
    const FakePlatform &seen = probe.Platform();
    const std::uint32_t node = SliderNode(seen, slider.name);
    Expect(node != 0, slider.name);
    const auto box = LastFor<app::SetBox>(seen, node).item;
    Expect(box.enabled && (box.height == 120) == slider.upright, slider.name);
    Expect(FilledShare(seen, node) == slider.shown, slider.name);

    Demo demo;
    Expect(demo.window->ShowPage(kControls).has_value());
    Expect(demo.harness.Run({Heard(node, slider.upright)}) == 1);
    Expect(MarkCount(demo.harness.Platform(), node) == slider.marks,
           slider.name);
  }
}

// Covers: slider-follow-ups R20: a press moves a marked slider by its step
// alone, and one with no step to anywhere, between two marks too.
void TestAPressOnAMarkedSliderIsNotHeldToItsMarks() {
  for (const Marked &slider : kMarked) {
    const std::uint32_t node = ControlsSlider(slider.name);

    Demo demo;
    Expect(demo.window->ShowPage(kControls).has_value());
    Expect(demo.harness.Run(
               {slider.upright ? PressDown(node, 36) : PressAlong(node)}) == 1);
    Expect(FilledShare(demo.harness.Platform(), node) == slider.pressed,
           slider.name);
  }
}

// Covers: slider-follow-ups R20: `Tick marks, locked` is at 50 and marks 0,
// 10, 50 and 100, on both sides, none longer, compact, 2 thick and medium.
void TestTheLockedSliderShowsItsChoicesTogether() {
  const std::uint32_t node = ControlsSlider(kLocked);

  Demo demo;
  Expect(demo.window->ShowPage(kControls).has_value());
  Expect(demo.harness.Run({Heard(node, false)}) == 1);

  const FakePlatform &platform = demo.harness.Platform();
  Expect(FilledShare(platform, node) == 32768);
  Expect(MarkCount(platform, node) == 4);
  std::size_t medium = 0;
  for (const auto &set : SentOf<app::SetBox>(platform)) {
    if (set.container.fill == "slider.tick.medium") {
      ++medium;
      Expect(set.item.width == 2 && set.item.height == 4);
    }
  }
  Expect(medium == 8);
}

// A press `x` units along `Tick marks, locked`, and the filled share it then
// shows.
std::uint16_t LockedShareAfterAPressAt(std::uint32_t slider, int x) {
  Demo demo;
  Expect(demo.window->ShowPage(kControls).has_value());
  Expect(demo.harness.Run(
             {Messages(app::BoxPointer{.window = kWindow,
                                       .node = slider,
                                       .kind = app::BoxPointerKind::kPress,
                                       .button = app::BoxButton::kLeft,
                                       .x = x * 256,
                                       .y = 12 * 256,
                                       .width = 160 * 256,
                                       .height = 24 * 256,
                                       .modifiers = 0,
                                       .time = 0})}) == 1);
  return FilledShare(demo.harness.Platform(), slider);
}

// A key pressed while `Tick marks, locked` has the focus, and the filled share
// it then shows.
std::uint16_t LockedShareAfterTheKey(std::uint32_t slider,
                                     std::uint32_t keysym) {
  Demo demo;
  Expect(demo.window->ShowPage(kControls).has_value());
  Expect(demo.harness.Run({Messages(
             app::Key{.window = kWindow,
                      .keysym = keysym,
                      .text = "",
                      .pressed = true,
                      .repeat = false,
                      .modifiers = 0,
                      .focus = static_cast<std::int32_t>(slider)})}) == 1);
  return FilledShare(demo.harness.Platform(), slider);
}

// Covers: slider-follow-ups R20, R23: a press or an arrow key moves `Tick
// marks, locked` from 50 to a mark, and to nothing between two.
void TestTheLockedSliderMovesOnlyFromMarkToMark() {
  constexpr std::uint32_t kLeftArrow = 0xff51;
  constexpr std::uint32_t kRightArrow = 0xff53;
  const std::uint32_t node = ControlsSlider(kLocked);

  // 65 of 100 is nearest 50, where it is; 92 is nearest 100, and 8 nearest 10.
  Expect(LockedShareAfterAPressAt(node, 101) == 32768);
  Expect(LockedShareAfterAPressAt(node, 140) == 65535);
  Expect(LockedShareAfterAPressAt(node, 20) == 6554);
  Expect(LockedShareAfterTheKey(node, kRightArrow) == 65535);
  Expect(LockedShareAfterTheKey(node, kLeftArrow) == 6554);
}

// Covers: toolkit-showcase R32, R42: the Pop-up button opens the menu, and the
// item picked is the answer the caption says.
void TestThePopUpsAnswerIsSaidInItsCaption() {
  Shown probe(kControls);
  const FakePlatform &seen = probe.Platform();
  const std::uint32_t button = ButtonWith(seen, "Pop-up");
  const std::uint32_t caption =
      solibre::demo::testing::TextNode(seen, "Answer: none");
  Expect(button != 0 && caption != 0);
  // The menu's window after the demo's, and its second item, counted from 1.
  constexpr std::uint32_t kPopUp = 2;
  constexpr std::uint32_t kSecond = 2;

  Demo demo;
  Expect(demo.window->ShowPage(kControls).has_value());
  Expect(demo.harness.Run({Messages(ClickOn(button)),
                           Messages(app::PopUpAnswer{.pop_up = kPopUp,
                                                     .item = kSecond})}) == 1);

  Expect(LastTextOf(demo.harness.Platform(), caption) == "Answer: Second");
}

// The nodes of the buttons the app set with `label`, each once, in the order
// they were first set.
std::vector<std::uint32_t> ButtonsLabeled(const FakePlatform &platform,
                                          const std::string &label) {
  std::vector<std::uint32_t> nodes;
  for (const auto &set : SentOf<app::SetButton>(platform)) {
    if (set.item.label == label &&
        std::ranges::find(nodes, set.node) == nodes.end()) {
      nodes.push_back(set.node);
    }
  }
  return nodes;
}

// Covers: toolkit-polish R37: the Controls page's Button section has a second
// line of a `Delete` and a disabled `Delete`, apart from the first line's
// buttons.
void TestTheButtonSectionHasADeleteAndADisabledDelete() {
  Shown probe(kControls);
  const FakePlatform &seen = probe.Platform();
  const auto deletes = ButtonsLabeled(seen, "Delete");
  Expect(deletes.size() == 2);
  if (deletes.size() != 2) {
    return;
  }
  Expect(LastFor<app::SetButton>(seen, deletes.at(0)).item.enabled);
  Expect(!LastFor<app::SetButton>(seen, deletes.at(1)).item.enabled);
  // Both are on a line of their own, below the line of `Normal`.
  const std::uint32_t normal = ButtonWith(seen, "Normal");
  Expect(normal != 0);
  Expect(ParentOf(seen, deletes.at(0)) == ParentOf(seen, deletes.at(1)));
  Expect(ParentOf(seen, deletes.at(0)) != ParentOf(seen, normal));
}

// The checkbox or radio option holding `text`, which a button or a switch of
// the same text does not make ambiguous; 0 when none does.
std::uint32_t ChoiceWith(const FakePlatform &platform,
                         const std::string &text) {
  for (const auto &set : SentOf<app::SetText>(platform)) {
    const std::uint32_t parent = ParentOf(platform, set.node);
    if (set.text == text && !SentOf<app::SetChoice>(platform).empty() &&
        LastFor<app::SetChoice>(platform, parent).node == parent) {
      return parent;
    }
  }
  return 0;
}

// Covers: toolkit-polish R38: the Checkbox line holds `Checkbox`, a disabled
// off `Disabled` and a disabled on `Disabled on`, in one line.
void TestTheCheckboxLineHasADisabledOffAndADisabledOnCheckbox() {
  Shown probe(kControls);
  const FakePlatform &seen = probe.Platform();
  const std::uint32_t plain = ChoiceWith(seen, "Checkbox");
  const std::uint32_t off = ChoiceWith(seen, "Disabled");
  const std::uint32_t on = ChoiceWith(seen, "Disabled on");
  Expect(plain != 0 && off != 0 && on != 0);
  if (plain == 0 || off == 0 || on == 0) {
    return;
  }

  const auto plain_set = LastFor<app::SetChoice>(seen, plain);
  Expect(plain_set.item.enabled && plain_set.state == app::ChoiceState::kOff);
  const auto off_set = LastFor<app::SetChoice>(seen, off);
  Expect(!off_set.item.enabled && off_set.state == app::ChoiceState::kOff);
  const auto on_set = LastFor<app::SetChoice>(seen, on);
  Expect(!on_set.item.enabled && on_set.state == app::ChoiceState::kOn);
  Expect(ParentOf(seen, plain) == ParentOf(seen, off));
  Expect(ParentOf(seen, plain) == ParentOf(seen, on));
}

// Covers: toolkit-polish R39: the Behavior page's Linked label section holds
// a label `Name`, a field `Your name` and a switch `Field enabled`, on; the
// switch turned off disables the field.
void TestTheFieldEnabledSwitchDisablesTheLinkedLabelsField() {
  Shown probe(kBehavior);
  const FakePlatform &seen = probe.Platform();
  const std::uint32_t field =
      solibre::demo::testing::FieldNode(seen, "Your name");
  const std::uint32_t enabled =
      NodeLabeled<app::SetSwitch>(seen, "Field enabled");
  Expect(field != 0 && enabled != 0);
  if (field == 0 || enabled == 0) {
    return;
  }
  Expect(LastFor<app::SetSwitch>(seen, enabled).on);
  Expect(LastFor<app::SetField>(seen, field).item.enabled);

  Demo demo;
  Expect(demo.window->ShowPage(kBehavior).has_value());
  Expect(demo.harness.Run({Messages(SwitchedOff(enabled))}) == 1);
  Expect(!LastFor<app::SetField>(demo.harness.Platform(), field).item.enabled);
}

// The place of the node's `node-add` among the app's, which is the order the
// widgets were made in; the count when it was never added.
std::size_t AddedAt(const FakePlatform &platform, std::uint32_t node) {
  const auto adds = SentOf<app::NodeAdd>(platform);
  std::size_t at = 0;
  while (at < adds.size() && adds.at(at).node != node) {
    ++at;
  }
  return at;
}

// Covers: toolkit-polish R39: the Disabled container section's column starts
// disabled with its switch `Group enabled` off, holds the radio group before
// the text field, and the switch turned on enables it.
void TestTheGroupEnabledSwitchEnablesTheShippingColumn() {
  Shown probe(kBehavior);
  const FakePlatform &seen = probe.Platform();
  const std::uint32_t enabled =
      NodeLabeled<app::SetSwitch>(seen, "Group enabled");
  const std::uint32_t gift = ChoiceNode(seen, "Gift wrap");
  const std::uint32_t column = ParentOf(seen, gift);
  Expect(enabled != 0 && column != 0);
  Expect(!LastFor<app::SetSwitch>(seen, enabled).on);
  Expect(!LastFor<app::SetBox>(seen, column).item.enabled);
  // `Standard` is in the radio group, which is in the column before the field.
  const std::uint32_t group = ParentOf(seen, ChoiceNode(seen, "Standard"));
  const std::uint32_t postcode =
      solibre::demo::testing::FieldNode(seen, "Postcode");
  const std::uint32_t apply = ButtonWith(seen, "Apply");
  Expect(ParentOf(seen, group) == column && ParentOf(seen, postcode) == column);
  Expect(AddedAt(seen, group) < AddedAt(seen, postcode));
  Expect(ParentOf(seen, apply) == column);
  Expect(solibre::demo::testing::TextNode(seen, "Shipping") != 0);

  Demo demo;
  Expect(demo.window->ShowPage(kBehavior).has_value());
  Expect(demo.harness.Run({Messages(SwitchedOn(enabled))}) == 1);
  Expect(LastFor<app::SetBox>(demo.harness.Platform(), column).item.enabled);
}

// Covers: toolkit-showcase R32, R42: switching `Placeholder icon` off clears
// the image, and on shows the icon again.
void TestThePlaceholderIconSwitchClearsAndShowsTheImage() {
  Shown probe(kIcons);
  const std::uint32_t shown =
      NodeLabeled<app::SetSwitch>(probe.Platform(), "Placeholder icon");
  Expect(shown != 0);
  const std::size_t drawn = SentOf<app::SetSurfaceOut>(probe.Platform()).size();

  const auto &drawn_rasters = probe.Platform().Sealed();
  const auto is_clear = [](std::uint32_t pixel) { return pixel == 0; };

  Demo off;
  Expect(off.window->ShowPage(kIcons).has_value());
  Expect(off.harness.Run({Messages(SwitchedOff(shown))}) == 1);
  const auto cleared = SentOf<app::SetSurfaceOut>(off.harness.Platform());
  const auto &off_rasters = off.harness.Platform().Sealed();
  Expect(cleared.size() == drawn + 1);
  Expect(off_rasters.size() == drawn_rasters.size() + 1);
  if (cleared.size() != drawn + 1 ||
      off_rasters.size() != drawn_rasters.size() + 1) {
    return;
  }
  // The surface sent last is the placeholder's, and it holds only clear
  // pixels.
  const std::uint32_t placeholder = cleared.back().node;
  Expect(
      LastFor<app::SetSurfaceOut>(probe.Platform(), placeholder).item.width ==
      48);
  Expect(std::ranges::all_of(off_rasters.back(), is_clear));

  Demo on;
  Expect(on.window->ShowPage(kIcons).has_value());
  Expect(on.harness.Run({Messages(SwitchedOff(shown)),
                         Messages(SwitchedOn(shown, 2))}) == 1);
  const auto again = SentOf<app::SetSurfaceOut>(on.harness.Platform());
  const auto &on_rasters = on.harness.Platform().Sealed();
  Expect(again.size() == drawn + 2);
  Expect(on_rasters.size() == drawn_rasters.size() + 2);
  if (again.size() != drawn + 2 ||
      on_rasters.size() != drawn_rasters.size() + 2) {
    return;
  }
  // The last surface is for the same node, and holds a picture drawn first.
  Expect(again.back().node == placeholder);
  Expect(std::ranges::find(drawn_rasters, on_rasters.back()) !=
         drawn_rasters.end());
  Expect(!std::ranges::all_of(on_rasters.back(), is_clear));
}

// Covers: toolkit-showcase R32, R21: picking a mode in the `Sidebar mode`
// select sets the stack sidebar's mode; `Automatic` is the window's own.
void TestPickingAModeSetsTheSidebarsMode() {
  // The pop-up the click opens is the window's first after the window itself.
  constexpr std::uint32_t kPopUp = 2;
  // The pop-up's items in order, counted from 1: Automatic, Full, Compact,
  // Hidden.
  constexpr std::uint32_t kFull = 2;
  constexpr std::uint32_t kCompact = 3;
  constexpr std::uint32_t kHidden = 4;
  // The select's button, found on a window of its own: the node ids are the
  // same in each window.
  Demo probe;
  Expect(probe.window->ShowPage(kWindowParts).has_value());
  Expect(probe.harness.Run() == 1);
  const std::uint32_t mode =
      NodeLabeled<app::SetButton>(probe.harness.Platform(), "Automatic");
  Expect(mode != 0);

  const auto before = SidebarMode::Auto(520, 720);
  for (const auto &[item, expected] :
       {std::pair{kFull, SidebarMode::Full()},
        std::pair{kCompact, SidebarMode::Compact()},
        std::pair{kHidden, SidebarMode::Hidden()}}) {
    Demo demo;
    Expect(demo.window->ShowPage(kWindowParts).has_value());
    Expect(demo.window->SidebarMode() == before);

    Expect(demo.harness.Run({Messages(ClickOn(mode)),
                             Messages(app::PopUpAnswer{.pop_up = kPopUp,
                                                       .item = item})}) == 1);

    Expect(demo.window->SidebarMode() == expected);
  }
}

// Covers: toolkit-showcase R29: a page whose builder adds fewer sections than
// its spec has, or more, is refused when it is built, and one that adds them
// all is made.
void TestAPageWithTheWrongNumberOfSectionsIsRefused() {
  const solibre::demo::PageSpec spec{
      .id = solibre::demo::PageId::kText,
      .title = "Page",
      .icon = "text",
      .header = "Header",
      .sections = {{.title = "First", .keywords = {}},
                   {.title = "Second", .keywords = {}}}};
  const auto add = [](solibre::demo::PageBuilder &page, int sections) {
    for (int at = 0; at < sections; ++at) {
      const auto added =
          solibre::demo::InSection(page, [](solibre::toolkit::Column &) {
            return std::expected<void, Error>();
          });
      if (!added) {
        return added;
      }
    }
    return std::expected<void, Error>();
  };
  for (const int sections : {1, 2, 3}) {
    const auto built = solibre::demo::BuildSections(
        spec, [&add, sections](solibre::demo::PageBuilder &page) {
          return add(page, sections);
        });
    Expect(built.has_value() == (sections == 2));
    Expect(sections == 2 || (!built && built.error() == Error::kOutOfRange));
  }
}

// Covers: toolkit-showcase R48: the Controls page's `Hover me` button carries
// the tooltip `Tooltips show after a short pause.`.
void TestTheHoverMeButtonCarriesItsTooltip() {
  Demo demo;
  Expect(demo.window->ShowPage(kControls).has_value());
  Expect(demo.harness.Run() == 1);

  const std::uint32_t hover = ButtonWith(demo.harness.Platform(), "Hover me");
  Expect(hover != 0);
  std::string tip;
  for (const auto &set : SentOf<app::SetTooltip>(demo.harness.Platform())) {
    if (set.node == hover) {
      tip = set.text;
    }
  }
  Expect(tip == "Tooltips show after a short pause.");
}

// How a run of the demo ended, and the lines it said.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)
struct Outcome {
  int status = 0;
  std::vector<std::string> lines;
};
// NOLINTEND(misc-non-private-member-variables-in-classes,cppcoreguidelines-non-private-member-variables-in-classes)

Outcome RunTheDemoOn(Application &application, FakePins &pins,
                     const WatchedConfig &pinned_places) {
  solibre::fileoperations::fakes::FileSystem files;
  solibre::fileoperations::fakes::FolderSource folders(files);
  Outcome outcome;
  outcome.status = RunDemo(
      application, folders, pins, pinned_places, "/home/me", [](seconds) {},
      [&outcome](const std::string &line) { outcome.lines.push_back(line); });
  return outcome;
}

// A run that watches no config: the descriptor is -1.
Outcome RunTheDemoWatching(Application &application,
                           const WatchedConfig &pinned_places) {
  FakePins pins;
  return RunTheDemoOn(application, pins, pinned_places);
}

Outcome RunTheDemo(Application &application) {
  return RunTheDemoWatching(
      application, {.name = "pinned-places", .descriptor = -1, .dispatch = {}});
}

// Covers: toolkit-demo R57, R58: with no display to
// connect to the demo says so and exits 1.
void TestTheDemoSaysWhenThereIsNoDisplayToConnectTo() {
  Application application;

  const Outcome outcome = RunTheDemo(application);

  Expect(outcome.status == 1);
  Expect(outcome.lines ==
         std::vector<std::string>{"demo: cannot connect to the display"});
}

// Covers: toolkit-demo R57, R58: a window the toolkit refuses is said, and the
// demo exits 1.
// `count` windows of 64 by 64 units made on the app's connection, each
// expected to be made, to fill the connection's windows.
void MakeFillerWindows(Application &application, int count) {
  for (int window = 0; window < count; ++window) {
    Expect(application
               .CreateWindow("Filler", {.width = 64, .height = 64},
                             {.minimum = {.width = 64, .height = 64}})
               .has_value());
  }
}

void TestTheDemoSaysWhenItCannotMakeTheWindow() {
  DemoHarness harness;
  // A connection holds at most 256 windows, so the demo's is the 257th.
  constexpr int kWindowsAlreadyMade = 256;
  MakeFillerWindows(harness.App(), kWindowsAlreadyMade);

  const Outcome outcome = RunTheDemo(harness.App());

  Expect(outcome.status == 1);
  Expect(outcome.lines ==
         std::vector<std::string>{"demo: cannot make the window"});
}

// Covers: toolkit-demo R57, R58: a connection that failed has its cause said
// after `Run`, with the status 1.
void TestTheDemoSaysWhyTheConnectionFailed() {
  DemoHarness harness;
  harness.Platform().script.push_back(Failed("cannot receive: errno 5"));

  const Outcome outcome = RunTheDemo(harness.App());

  Expect(outcome.status == 1);
  Expect(outcome.lines ==
         std::vector<std::string>{"demo: cannot receive: errno 5"});
}

// Covers: toolkit-demo R57, R58: a connection that ends in order exits 1 with
// no cause, and says nothing.
void TestTheDemoSaysNothingWhenTheConnectionEndsInOrder() {
  DemoHarness harness;

  const Outcome outcome = RunTheDemo(harness.App());

  Expect(outcome.status == 1);
  Expect(outcome.lines.empty());
}

// jscpd:ignore-start (the document apps' run tests read alike: each drives the
// same fake platform through its own run)
// Covers: adoption R2, toolkit-demo Messages, config R8, R10: a watch the loop
// refuses is said as one line naming the `pinned-places` config, the demo opens
// its window and runs on, and nothing dispatches it.
void TestTheDemoSaysWhenItCannotWatchThePinnedPlacesConfigAndRunsOn() {
  DemoHarness harness;
  // The loop refuses a descriptor that is watched already.
  const Pipe taken;
  const auto held = harness.App().Watch(taken.Descriptor(), [] {});
  Expect(held.has_value());
  int dispatches = 0;

  const Outcome outcome = RunTheDemoWatching(
      harness.App(), {.name = "pinned-places",
                      .descriptor = taken.Descriptor(),
                      .dispatch = [&dispatches] { ++dispatches; }});

  Expect(outcome.status == 1);
  Expect(outcome.lines ==
         std::vector<std::string>{"demo: cannot watch the pinned-places "
                                  "config"});
  Expect(SentOf<app::CreateWindow>(harness.Platform()).size() == 1);
  Expect(dispatches == 0);
}
// jscpd:ignore-end

// The node of the sidebar row of the Windows & dialogs page, and of the Open
// button of its File chooser section once that page is shown, which a run
// with the same pages gives again.
struct OpenIds {
  std::uint32_t row = 0;
  std::uint32_t open = 0;
};

OpenIds IdsOfTheOpenButton() {
  const Ids ids = IdsOfTheDemo();
  Demo demo;
  Expect(demo.harness.Run({Wide(ids)}) == 1);
  OpenIds found;
  found.row = RowNode(demo.harness.Platform(), "Windows & dialogs");
  Demo shown;
  Expect(shown.harness.Run({Wide(ids), Messages(ClickOn(found.row))}) == 1);
  found.open = ButtonWith(shown.harness.Platform(), "Open\xE2\x80\xA6");
  Expect(found.row != 0 && found.open != 0);
  return found;
}

// Whether the application has sent a text that is `text`.
bool SaidText(const FakePlatform &platform, const std::string &text) {
  const auto sets = SentOf<app::SetText>(platform);
  return std::ranges::any_of(
      sets, [&text](const auto &set) { return set.text == text; });
}

// Covers: adoption R2, toolkit-showcase R41: the demo's Open window shows the
// folders its pin store holds when it opens, and follows a change that comes
// while it is up; a change that comes after the run ends, as the store outlives
// it, reaches nothing of it.
// jscpd:ignore-start (as the watch test above)
void TestTheDemoShowsThePinsInItsOpenWindowAndFollowsTheirChanges() {
  const Ids ids = IdsOfTheDemo();
  const OpenIds found = IdsOfTheOpenButton();
  DemoHarness harness;
  FakePins pins;
  pins.paths = {"/home/me/reports"};
  // Readable throughout: the loop dispatches it in each wait.
  const Pipe ready;
  ready.Put();
  bool changed = false;
  auto &platform = harness.Platform();
  harness.Script({Wide(ids), Messages(ClickOn(found.row)),
                  Messages(ClickOn(found.open)), Messages(), Messages()});

  const Outcome outcome = RunTheDemoOn(
      harness.App(), pins,
      {.name = "pinned-places",
       .descriptor = ready.Descriptor(),
       .dispatch = [&] {
         // Once the Open window is up, the pins change under it.
         if (!changed && SentOf<app::CreateWindow>(platform).size() == 2) {
           changed = true;
           pins.Change({"/home/me/projects"});
         }
       }});

  Expect(outcome.status == 1);
  Expect(changed);
  Expect(pins.listeners.size() == 1);
  Expect(SaidText(platform, "reports"));
  Expect(SaidText(platform, "projects"));
  pins.Change({"/home/me/other"});
}
// jscpd:ignore-end

// Runs the demo over the handshake and then `later`, and expects it to end
// with the status 1 and say nothing.
void RunTheDemoQuietly(
    DemoHarness &harness,
    const std::vector<solibre::toolkit::testing::Batch> &later) {
  harness.Script(later);
  const Outcome outcome = RunTheDemo(harness.App());
  Expect(outcome.status == 1 && outcome.lines.empty());
}

// Covers: desktop R46, R58: a window that is closed does not exit the demo, so
// it says nothing; only the connection's end gives its status 1.
void TestClosingTheDemoWindowDoesNotExitItAndSaysNothing() {
  DemoHarness harness;

  RunTheDemoQuietly(harness, {Messages(app::Close{kWindow}), Messages()});

  Expect(harness.Platform().Count<app::DestroyWindow>() == 1);
}

// Covers: desktop R58, toolkit-showcase R28: on `reopen` the demo opens its
// window again, titled `Toolkit Demo`, in its initial state: the Count's two
// clicks made in the first window are not in the second.
void TestReopenOpensTheWindowAgainInItsInitialState() {
  const app::Region click = ClickOn(IdsOfTheDemo().count);
  DemoHarness harness;
  RunTheDemoQuietly(harness,
                    {Messages(click, click), Messages(app::Close{kWindow}),
                     Messages(app::Reopen{}), Messages()});

  const auto creates = SentOf<app::CreateWindow>(harness.Platform());
  Expect(creates.size() == 2);
  if (creates.size() == 2) {
    Expect(creates.at(1).window == kWindow + 1);
    Expect(creates.at(1).title == "Toolkit Demo");
    Expect(creates.at(1).width == 900 && creates.at(1).height == 640);
  }
  std::vector<std::string> second;
  for (const auto &set : SentOf<app::SetText>(harness.Platform())) {
    if (set.window == kWindow + 1 && set.text.starts_with("Clicks: ")) {
      second.push_back(set.text);
    }
  }
  Expect(second == std::vector<std::string>{"Clicks: 0"});
}

// Covers: desktop R58: a `reopen` the toolkit cannot make a window for says
// nothing and changes nothing.
void TestReopenWithNoRoomForAWindowSaysNothing() {
  DemoHarness harness;
  // A connection holds at most 256 windows, and a transaction at most 4,096
  // changes, which the demo's window and 255 fillers together pass: the
  // fillers are made in a later turn, once the demo's window is up, so the
  // demo's is the first window, the fillers the 2nd to the 256th, and the one
  // a `reopen` asks for the 257th.
  constexpr int kWindowsToFill = 255;
  const Pipe ready;
  ready.Put();
  bool filled = false;
  auto &platform = harness.Platform();
  harness.Script({Messages(), Messages(app::Reopen{}), Messages()});

  const Outcome outcome = RunTheDemoWatching(
      harness.App(),
      {.name = "pinned-places",
       .descriptor = ready.Descriptor(),
       .dispatch = [&] {
         if (filled || SentOf<app::CreateWindow>(platform).empty()) {
           return;
         }
         filled = true;
         MakeFillerWindows(harness.App(), kWindowsToFill);
       }});

  Expect(filled && outcome.status == 1 && outcome.lines.empty());
  Expect(SentOf<app::CreateWindow>(platform).size() == 256);
}

// Whether `node` is `above` or has it among its ancestors.
bool IsUnder(const FakePlatform &platform, std::uint32_t node,
             std::uint32_t above) {
  constexpr int kDepth = 8;
  for (int step = 0; step < kDepth && node != 0; ++step) {
    if (node == above) {
      return true;
    }
    node = ParentOf(platform, node);
  }
  return false;
}

// The box of the bar, 22 or 32 high, that holds `node`; the first made when
// none does.
app::SetBox BarAbove(const FakePlatform &platform, std::uint32_t node) {
  constexpr int kDepth = 8;
  std::uint32_t above = node;
  for (int step = 0; step < kDepth && above != 0; ++step) {
    const auto box = LastFor<app::SetBox>(platform, above);
    if (box.node == above && (box.item.height == 22 || box.item.height == 32)) {
      return box;
    }
    above = ParentOf(platform, above);
  }
  return {};
}

// Covers: toolkit-polish R40: the short bar's sample shows `No search` while
// the search is empty, in a bar overlaid at the frame's bottom leading corner
// and shown; the search shows as `Search: <text>`.
void TestTheShortBarSampleSaysNoSearchThenTheSearch() {
  Shown probe(kWindowParts);
  const FakePlatform &seen = probe.Platform();
  const std::uint32_t text =
      solibre::demo::testing::TextNode(seen, "No search");
  Expect(text != 0);
  if (text == 0) {
    return;
  }
  const auto bar = BarAbove(seen, text);
  Expect(bar.item.overlay == app::Overlay::kBottomStart && !bar.hidden);
  // The toolbar's search field is beside the `Action` button.
  const std::uint32_t action = ButtonWith(seen, "Action");
  std::uint32_t search = 0;
  for (const auto &set : SentOf<app::SetField>(seen)) {
    if (set.placeholder == "Search" &&
        IsUnder(seen, set.node, ParentOf(seen, action))) {
      search = set.node;
    }
  }
  Expect(action != 0 && search != 0);

  Demo demo;
  Expect(demo.window->ShowPage(kWindowParts).has_value());
  InTurns(demo.harness,
          {[] {}, [&] { EditField(demo.harness, kWindow, search, "", "abc"); },
           [] {}});

  Expect(LastTextOf(demo.harness.Platform(), text) == "Search: abc");
}

// Covers: toolkit-polish R40: the Full-width status bar section holds a small
// bar of `Leading`, `Center`, a separator and `Show message`, and beside it a
// large bar of `Large`; neither is a short, overlaid bar.
void TestTheFullWidthSamplesEndInASmallAndALargeBar() {
  Shown probe(kWindowParts);
  const FakePlatform &seen = probe.Platform();

  const std::uint32_t leading =
      solibre::demo::testing::TextNode(seen, "Leading");
  const std::uint32_t centre = solibre::demo::testing::TextNode(seen, "Center");
  const std::uint32_t show =
      solibre::demo::testing::TextNode(seen, "Show message");
  Expect(leading != 0 && centre != 0 && show != 0);
  const auto small = BarAbove(seen, leading);
  Expect(small.item.height == 22 &&
         small.item.overlay != app::Overlay::kBottomStart);
  Expect(BarAbove(seen, centre).node == small.node &&
         BarAbove(seen, show).node == small.node);
  const auto grown = LastFor<app::SetText>(seen, centre);
  Expect(grown.align == app::TextAlign::kCentre && grown.item.grow == 1);

  const auto texts = SentOf<app::SetText>(seen);
  const bool large = std::ranges::any_of(texts, [&seen](const auto &set) {
    return set.text == "Large" && BarAbove(seen, set.node).item.height == 32;
  });
  Expect(large);
}

// Covers: toolkit-polish R54: the Corners and edges section's three swatches,
// each with radius 12: `Top corners` with its two top corners, `One corner`
// with only its top-right, and `Top and right` with its border on its top and
// right edges and its top-right corner, as the short status bar has.
void TestTheCornersAndEdgesSwatchesChooseTheirCornersAndEdges() {
  Shown probe(kLayout);
  const FakePlatform &seen = probe.Platform();
  constexpr std::uint8_t kAllEdges = 15;
  constexpr std::uint8_t kTopAndRight = 3;
  constexpr std::uint8_t kTopCorners = 3;
  constexpr std::uint8_t kTopRight = 2;
  struct Expected {
    const char *text;
    std::uint8_t corners;
    std::uint8_t edges;
  };
  const std::array<Expected, 3> swatches{
      {{.text = "Top corners", .corners = kTopCorners, .edges = kAllEdges},
       {.text = "One corner", .corners = kTopRight, .edges = kAllEdges},
       {.text = "Top and right", .corners = kTopRight, .edges = kTopAndRight}}};

  std::uint32_t line = 0;
  for (const Expected &swatch : swatches) {
    const std::uint32_t box = ButtonWith(seen, swatch.text);
    Expect(box != 0, swatch.text);
    const auto set = LastFor<app::SetBox>(seen, box);
    Expect(set.container.radius == "12", swatch.text);
    Expect(set.container.radius_corners == swatch.corners, swatch.text);
    Expect(set.container.border_edges == swatch.edges, swatch.text);
    line = line == 0 ? ParentOf(seen, box) : line;
    Expect(ParentOf(seen, box) == line, swatch.text);
  }
}

// Covers: toolkit-polish R57: the Text area section's line holds two text
// areas 120 high, side by side in equal shares; the second has its focus ring
// off and holds its two lines; a caption says which draws what.
void TestTheTextPageHasTwoAreasAndOnlyTheSecondHasItsRingOff() {
  Shown probe(kText);
  const FakePlatform &seen = probe.Platform();
  std::vector<app::SetTextArea> areas;
  for (const auto &set : SentOf<app::SetTextArea>(seen)) {
    if (std::ranges::none_of(areas, [&set](const app::SetTextArea &known) {
          return known.node == set.node;
        })) {
      areas.push_back(LastFor<app::SetTextArea>(seen, set.node));
    }
  }
  Expect(areas.size() == 2);
  if (areas.size() != 2) {
    return;
  }
  Expect(areas.at(0).item.height == 120 && areas.at(1).item.height == 120);
  Expect(areas.at(0).item.grow == 1 && areas.at(1).item.grow == 1);
  Expect(ParentOf(seen, areas.at(0).node) == ParentOf(seen, areas.at(1).node));
  Expect(areas.at(0).item.focus_ring && !areas.at(1).item.focus_ring);
  const auto &sealed = seen.text.sealed;
  Expect(std::ranges::find(sealed,
                           "This area draws no focus ring.\n"
                           "Its caret shows focus.") != sealed.end());
  Expect(solibre::demo::testing::TextNode(
             seen,
             "Focus each area: the first draws a focus ring, the second only "
             "its caret.") != 0);
}

// Covers: toolkit-polish R40: a click on `Show message` shows `Saved` in the
// small bar, for 3 seconds.
void TestTheShowMessageLinkShowsSavedInTheSmallBar() {
  Shown probe(kWindowParts);
  const std::uint32_t show =
      solibre::demo::testing::TextNode(probe.Platform(), "Show message");
  const std::uint32_t leading =
      solibre::demo::testing::TextNode(probe.Platform(), "Leading");
  Expect(show != 0 && leading != 0);
  const auto small = BarAbove(probe.Platform(), leading);

  Demo demo;
  Expect(demo.window->ShowPage(kWindowParts).has_value());
  Expect(demo.harness.Run(
             {Messages(ClickOn(ParentOf(probe.Platform(), show)))}) == 1);

  FakePlatform &platform = demo.harness.Platform();
  const std::uint32_t saved =
      solibre::demo::testing::TextNode(platform, "Saved");
  Expect(saved != 0);
  Expect(BarAbove(platform, saved).node == small.node);
  const std::uint32_t message = ParentOf(platform, saved);
  Expect(!LastFor<app::SetBox>(platform, message).hidden);

  platform.Advance(seconds(3));
  demo.harness.Script({Messages()});
  Expect(demo.harness.App().Run() == 1);
  Expect(LastFor<app::SetBox>(platform, message).hidden);
}

// Covers: slider-follow-ups R35: the demo's first turn stays under the limit of
// changes a turn can send, with room for more widgets. A separator counts 4
// changes, and a second window counts towards the same limit.
void TestTheFirstTurnLeavesRoomUnderTheLimitOfChanges() {
  constexpr int kEach = 4;
  constexpr int kSpare = 64 / kEach;
  Demo demo;
  const auto window =
      demo.harness.App().CreateWindow("Probe", {.width = 200, .height = 200});
  Expect(window.has_value());
  if (!window) {
    return;
  }
  const auto column = window->get().SetContent(std::make_unique<Column>());
  Expect(column.has_value());
  if (!column) {
    return;
  }

  int added = 0;
  while (added < kSpare &&
         column->get().Add(std::make_unique<Separator>()).has_value()) {
    ++added;
  }

  Expect(added == kSpare,
         "the demo's first turn leaves room for only about " +
             std::to_string(added * kEach) +
             " changes under PendingChanges' limit of 4096, less than the " +
             std::to_string(kSpare * kEach) + " kept spare\n");
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestTheViewMenuFollowsEditWithACheckMarkAndAPlainItem();
  TestPickingTheCheckMarkClearsItsMark();
  TestPickingTheCheckMarkAgainSetsItsMark();
  TestPickingThePlainItemDoesNothing();
  TestTheCornersAndEdgesSwatchesChooseTheirCornersAndEdges();
  TestTheTextPageHasTwoAreasAndOnlyTheSecondHasItsRingOff();
  TestTheShortBarSampleSaysNoSearchThenTheSearch();
  TestTheFullWidthSamplesEndInASmallAndALargeBar();
  TestTheShowMessageLinkShowsSavedInTheSmallBar();
  TestSearchingSwitchShowsTheControlsPageAtItsSwitchSection();
  TestAChildRowScrollsItsPageToTheSection();
  TestTheSidebarsAboutRowOpensTheAboutWindowOnce();
  TestTheSwitchDecidesWhatAClickOnAParentRowDoes();
  TestTheSidebarModeSelectIsNamedAndOffersTheFourModes();
  TestPickingAModeSetsTheSidebarsMode();
  TestAPageWithTheWrongNumberOfSectionsIsRefused();
  TestAllFruitTicksTheFruitAndTheCaptionNamesThem();
  TestChoosingASizeChangesTheSizeCaption();
  TestMovingTheVolumeSliderChangesItsCaption();
  TestTheSliderSectionHasASteppedADisabledAndAVerticalSlider();
  TestTheSliderSectionHasUprightSteppedAndDisabledSliders();
  TestTheSliderSectionsMarkedSlidersShowEveryMark();
  TestAPressOnAMarkedSliderIsNotHeldToItsMarks();
  TestTheLockedSliderShowsItsChoicesTogether();
  TestTheLockedSliderMovesOnlyFromMarkToMark();
  TestTheFirstTurnLeavesRoomUnderTheLimitOfChanges();
  TestThePopUpsAnswerIsSaidInItsCaption();
  TestTheButtonSectionHasADeleteAndADisabledDelete();
  TestTheCheckboxLineHasADisabledOffAndADisabledOnCheckbox();
  TestTheFieldEnabledSwitchDisablesTheLinkedLabelsField();
  TestTheGroupEnabledSwitchEnablesTheShippingColumn();
  TestThePlaceholderIconSwitchClearsAndShowsTheImage();
  TestTheHoverMeButtonCarriesItsTooltip();
  TestTheDemoSaysWhenThereIsNoDisplayToConnectTo();
  TestTheDemoSaysWhenItCannotMakeTheWindow();
  TestTheDemoSaysWhyTheConnectionFailed();
  TestTheDemoSaysNothingWhenTheConnectionEndsInOrder();
  TestTheDemoSaysWhenItCannotWatchThePinnedPlacesConfigAndRunsOn();
  TestTheDemoShowsThePinsInItsOpenWindowAndFollowsTheirChanges();
  TestClosingTheDemoWindowDoesNotExitItAndSaysNothing();
  TestReopenOpensTheWindowAgainInItsInitialState();
  TestReopenWithNoRoomForAWindowSaysNothing();
  TestTheWindowIsDemoSizedAndResizable();
  TestOnlyTheTextFieldTakesTheFirstFocus();
  TestTheFreezeButtonSleepsTenSecondsOnceForEachClick();
  TestClosingTheWindowDoesNotEndTheLoop();
  TestTheDemoIsNotMadeOnAnApplicationThatIsNotConnected();
  TestTheDemoHasOneEditMenuOfUndoAndRedo();
  return check_status();
}
