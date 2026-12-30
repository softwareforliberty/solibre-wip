// Covers: desktop R34, R51
//
// The desktop's calls through the public API, over a fake worker: each refused
// off the desktop's connection, each handler given what came before it and
// what comes after, the requests sent in the next transaction, and the windows
// of the bar, the dock and the menus.
// jscpd:ignore-start (each file names the headers it uses, as the include check
// asks)
#include "solibre/toolkit/desktop.h"

#include <algorithm>
#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../fake_platform.h"
#include "harness.h"
#include "protocol/app.h"
#include "solibre/toolkit/application.h"
#include "solibre/toolkit/button.h"
#include "solibre/toolkit/error.h"
#include "solibre/toolkit/pop_up_menu.h"
#include "solibre/toolkit/types.h"
#include "solibre/toolkit/window.h"
// jscpd:ignore-end

// The numbers are places in dock order, sizes and ids.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

// jscpd:ignore-start (each file names the symbols it uses)
namespace app = solibre::display::protocol::app;
using solibre::testing::Expect;
using solibre::toolkit::Application;
using solibre::toolkit::AppRunState;
using solibre::toolkit::AppStateInfo;
using solibre::toolkit::Button;
using solibre::toolkit::Desktop;
using solibre::toolkit::DesktopWindowKind;
using solibre::toolkit::Error;
using solibre::toolkit::FocusedAppInfo;
using solibre::toolkit::FoundAppInfo;
using solibre::toolkit::Point;
using solibre::toolkit::PopUpMenu;
using solibre::toolkit::Size;
using solibre::toolkit::Window;
using solibre::toolkit::testing::Harness;
using solibre::toolkit::testing::Is;
using solibre::toolkit::testing::Messages;
using solibre::toolkit::testing::SentOf;
using Batches = std::vector<solibre::toolkit::testing::Batch>;
// jscpd:ignore-end

// Runs `act` in the first turn, after the handshake and its `environment`.
int RunAfterHandshake(Harness &harness, std::function<void()> act,
                      const Batches &later = {}) {
  harness.App().Post(std::move(act));
  return harness.Run(later);
}

// Runs `act` in the second turn, after the first batch of `later`.
int RunAfterFirstBatch(Harness &harness, std::function<void()> act,
                       const Batches &later) {
  harness.App().Post(
      [&harness, act = std::move(act)] { harness.App().Post(act); });
  return harness.Run(later);
}

// A bar window of the desktop, with a button as its content, node 1.
// A pop-up menu of one item, which a menu window shows.
std::unique_ptr<PopUpMenu<int>> OneItemMenu(Application &application) {
  auto menu = std::make_unique<PopUpMenu<int>>(application);
  Expect(menu->AddItem("Item", "", 1).has_value());
  return menu;
}

struct Bar {
  Window *window = nullptr;
  Button *button = nullptr;
};

// Both are null when the bar could not be made.
Bar MakeBar(Desktop &desktop) {
  auto window =
      desktop.CreateWindow(DesktopWindowKind::kBar, Point{.x = 0, .y = 0},
                           Size{.width = 1280, .height = 28});
  Expect(window.has_value());
  if (!window) {
    return Bar{};
  }
  auto button = window->get().SetContent(std::make_unique<Button>("File"));
  Expect(button.has_value());
  return Bar{.window = &window->get(),
             .button = button ? &button->get() : nullptr};
}

// Whether `desktop` makes a menu window anchored to the bar's button.
bool MakesAMenu(Desktop &desktop, const Bar &bar, PopUpMenu<int> &items) {
  return bar.button != nullptr &&
         desktop.CreateMenuWindow(*bar.button, items.Core()).has_value();
}

// Covers: desktop R51: every call that asks something of the core is refused
// off the desktop's connection, and sends and makes nothing.
void TestEveryCallIsRefusedOffTheDesktopsConnection() {
  Harness harness;
  Desktop desktop(harness.App());
  const auto items = OneItemMenu(harness.App());
  Window &normal = harness.MakeWindow();
  Button *content = nullptr;
  if (auto set = normal.SetContent(std::make_unique<Button>("Button")); set) {
    content = &set->get();
  }
  Expect(content != nullptr);

  const int status = RunAfterHandshake(harness, [&] {
    Expect(Is(desktop.Activate(0), Error::kNotDesktop));
    Expect(Is(desktop.QuitApp(0), Error::kNotDesktop));
    Expect(Is(desktop.OpenSettings(0), Error::kNotDesktop));
    Expect(Is(desktop.ShowAbout(0), Error::kNotDesktop));
    Expect(Is(desktop.Pick(0, 1), Error::kNotDesktop));
    Expect(Is(desktop.RaiseWindow(normal), Error::kNotDesktop));
    Expect(Is(desktop.CreateWindow(DesktopWindowKind::kBar, {.x = 0, .y = 0},
                                   {.width = 10, .height = 10}),
              Error::kNotDesktop));
    Expect(Is(desktop.CreateWindow(DesktopWindowKind::kDock, {.x = 0, .y = 0},
                                   {.width = 10, .height = 10}),
              Error::kNotDesktop));
    if (content != nullptr) {
      Expect(Is(desktop.CreateMenuWindow(*content, items->Core()),
                Error::kNotDesktop));
    }
  });

  Expect(status == 1);
  Expect(harness.Platform().Count<app::Activate>() == 0);
  Expect(harness.Platform().Count<app::QuitApp>() == 0);
  Expect(harness.Platform().Count<app::OpenSettings>() == 0);
  Expect(harness.Platform().Count<app::Pick>() == 0);
  Expect(harness.Platform().Count<app::RaiseWindow>() == 0);
  Expect(SentOf<app::CreateWindow>(harness.Platform()).size() == 1);
}

// Covers: desktop R51: before the first `environment` the connection is not
// known to be the desktop's.
void TestACallBeforeTheEnvironmentIsRefusedAsNotTheDesktops() {
  Harness harness(true);
  Desktop desktop(harness.App());
  Expect(Is(desktop.Activate(0), Error::kNotDesktop));
}

// Covers: desktop R51: each handler is given the desktop's messages as they
// come, and a focused set whole.
void TestHandlersAreGivenWhatComesAfterTheyAreSet() {
  Harness harness(true);
  Desktop desktop(harness.App());
  std::vector<FoundAppInfo> found;
  std::vector<AppStateInfo> states;
  std::vector<FocusedAppInfo> focused;
  int dismissed = 0;

  const int status = RunAfterHandshake(
      harness,
      [&] {
        desktop.OnFoundApp(
            [&found](const FoundAppInfo &info) { found.push_back(info); });
        desktop.OnAppState(
            [&states](const AppStateInfo &info) { states.push_back(info); });
        desktop.OnFocusedApp([&focused](const FocusedAppInfo &info) {
          focused.push_back(info);
        });
        desktop.OnDismiss([&dismissed] { ++dismissed; });
      },
      {Messages(app::FoundApp{.app = 0,
                              .count = 1,
                              .id = "org.files",
                              .name = "Files",
                              .bundle = "/files",
                              .icon = "files"},
                app::AppState{
                    .app = 0, .state = app::RunState::kRunning, .windows = 2},
                app::FocusedApp{.app = 0, .settings = true},
                app::FocusedMenu{.menu = 0, .title = "File", .count = 1},
                app::FocusedMenuItems{.target = 0,
                                      .list = 0,
                                      .count = 1,
                                      .items = {app::MenuItem{.item = 5,
                                                              .title = "Open",
                                                              .enabled = true,
                                                              .shortcut = ""}}},
                app::FocusedMenuItemsEnd{.target = 0, .list = 0},
                app::FocusedMenusEnd{}, app::Dismiss{})});

  Expect(status == 1);
  Expect(found.size() == 1 && found.front().name == "Files");
  Expect(states.size() == 1 && states.front().state == AppRunState::kRunning &&
         states.front().windows == 2);
  Expect(focused.size() == 1 && focused.front().settings &&
         focused.front().menus.size() == 1 &&
         focused.front().menus.front().items.size() == 1);
  Expect(dismissed == 1);
}

// Covers: desktop R51, S8, S31: what came before a handler is given to it
// when it is set, a `dismiss` that came is dropped.
void TestHandlersAreGivenWhatCameBeforeTheyWereSet() {
  Harness harness(true);
  Desktop desktop(harness.App());
  std::vector<std::string> heard;

  const int status = RunAfterFirstBatch(
      harness,
      [&] {
        desktop.OnDismiss([&heard] { heard.emplace_back("dismiss"); });
        desktop.OnFocusedApp([&heard](const FocusedAppInfo &info) {
          heard.push_back("focused " + std::to_string(info.menus.size()));
        });
        desktop.OnAppState([&heard](const AppStateInfo &info) {
          heard.push_back("state " + std::to_string(info.windows));
        });
        desktop.OnFoundApp([&heard](const FoundAppInfo &info) {
          heard.push_back("found " + info.name);
        });
      },
      {Messages(app::FoundApp{.app = 1,
                              .count = 2,
                              .id = "org.b",
                              .name = "B",
                              .bundle = "/b",
                              .icon = ""},
                app::FoundApp{.app = 0,
                              .count = 2,
                              .id = "org.a",
                              .name = "A",
                              .bundle = "/a",
                              .icon = ""},
                app::AppState{
                    .app = 0, .state = app::RunState::kStarting, .windows = 0},
                app::AppState{
                    .app = 0, .state = app::RunState::kRunning, .windows = 3},
                app::FocusedApp{.app = 0, .settings = false},
                app::FocusedMenu{.menu = 0, .title = "Menu", .count = 0},
                app::FocusedMenusEnd{}, app::Dismiss{})});

  Expect(status == 1);
  // In the order the handlers were set, each given its own in dock order.
  Expect(heard == (std::vector<std::string>{"focused 1", "state 3", "found A",
                                            "found B"}));
}

// Covers: desktop R51: a `Desktop` that is gone hears nothing, and what comes
// is kept for the next.
void TestADestroyedDesktopHearsNothingAndWhatComesIsKept() {
  Harness harness(true);
  std::vector<std::string> heard;
  auto desktop = std::make_unique<Desktop>(harness.App());
  desktop->OnFoundApp([&heard](const FoundAppInfo &info) {
    heard.push_back("first " + info.name);
  });
  std::unique_ptr<Desktop> next;

  // The first `Desktop` goes in the first turn, before the app is found; the
  // next one hears of it in the second.
  const int status = RunAfterHandshake(
      harness,
      [&] {
        desktop.reset();
        next = std::make_unique<Desktop>(harness.App());
        harness.App().Post([&] {
          next->OnFoundApp([&heard](const FoundAppInfo &info) {
            heard.push_back("next " + info.name);
          });
        });
      },
      {Messages(app::FoundApp{.app = 0,
                              .count = 1,
                              .id = "org.a",
                              .name = "A",
                              .bundle = "/a",
                              .icon = ""})});

  Expect(status == 1);
  Expect(heard == (std::vector<std::string>{"next A"}));
}

// Covers: desktop R51: the requests are sent in the next transaction, in
// order, and the worker's bounds are kept.
void TestRequestsAreSentInTheNextTransaction() {
  Harness harness(true);
  Desktop desktop(harness.App());
  Window &normal = harness.MakeWindow();

  const int status = RunAfterHandshake(harness, [&] {
    Expect(desktop.Activate(1).has_value());
    Expect(desktop.QuitApp(2).has_value());
    Expect(desktop.OpenSettings(3).has_value());
    Expect(desktop.ShowAbout(5).has_value());
    Expect(desktop.Pick(4, 50).has_value());
    Expect(desktop.RaiseWindow(normal).has_value());
    Expect(Is(desktop.Activate(16), Error::kOutOfRange));
    Expect(Is(desktop.Pick(0, 0), Error::kOutOfRange));
  });

  Expect(status == 1);
  const auto activations = SentOf<app::Activate>(harness.Platform());
  Expect(activations.size() == 1 && activations.front().app == 1);
  const auto quits = SentOf<app::QuitApp>(harness.Platform());
  Expect(quits.size() == 1 && quits.front().app == 2);
  const auto settings = SentOf<app::OpenSettings>(harness.Platform());
  Expect(settings.size() == 1 && settings.front().app == 3);
  const auto abouts = SentOf<app::OpenAbout>(harness.Platform());
  Expect(abouts.size() == 1 && abouts.front().app == 5);
  const auto picks = SentOf<app::Pick>(harness.Platform());
  Expect(picks.size() == 1 && picks.front().app == 4 &&
         picks.front().item == 50);
  const auto raises = SentOf<app::RaiseWindow>(harness.Platform());
  Expect(raises.size() == 1 && raises.front().window == 1);
}

// Covers: desktop R39, R51: the window of a bar, a dock or a menu is not
// raised.
void TestRaisingADesktopWindowGivesOutOfRange() {
  Harness harness(true);
  Desktop desktop(harness.App());

  const int status = RunAfterHandshake(harness, [&] {
    const auto items = OneItemMenu(harness.App());
    const Bar bar = MakeBar(desktop);
    auto dock =
        desktop.CreateWindow(DesktopWindowKind::kDock, {.x = 0, .y = 700},
                             {.width = 600, .height = 60});
    Expect(dock.has_value());
    if (bar.button == nullptr || !dock) {
      return;
    }
    auto menu = desktop.CreateMenuWindow(*bar.button, items->Core());
    Expect(menu.has_value());
    Expect(Is(desktop.RaiseWindow(*bar.window), Error::kOutOfRange));
    Expect(Is(desktop.RaiseWindow(dock->get()), Error::kOutOfRange));
    if (menu) {
      Expect(Is(desktop.RaiseWindow(menu->get()), Error::kOutOfRange));
    }
  });

  Expect(status == 1);
  Expect(harness.Platform().Count<app::RaiseWindow>() == 0);
}

// Covers: desktop R35: the bar and the dock are made at a place, each
// once.
void TestTheBarAndTheDockAreMadeAtAPlaceEachOnce() {
  Harness harness(true);
  Desktop desktop(harness.App());

  const int status = RunAfterHandshake(harness, [&] {
    Expect(desktop
               .CreateWindow(DesktopWindowKind::kBar, {.x = 0, .y = 0},
                             {.width = 1280, .height = 28})
               .has_value());
    Expect(desktop
               .CreateWindow(DesktopWindowKind::kDock, {.x = 300, .y = 650},
                             {.width = 680, .height = 60})
               .has_value());
    Expect(Is(desktop.CreateWindow(DesktopWindowKind::kBar, {.x = 0, .y = 0},
                                   {.width = 10, .height = 10}),
              Error::kTooManyDesktopWindows));
    Expect(Is(desktop.CreateWindow(DesktopWindowKind::kDock, {.x = 0, .y = 0},
                                   {.width = 10, .height = 10}),
              Error::kTooManyDesktopWindows));
  });

  Expect(status == 1);
  const auto creations = SentOf<app::CreateWindow>(harness.Platform());
  Expect(creations.size() == 2);
  Expect(creations.size() == 2 &&
         creations.at(0).kind == app::WindowKind::kBar);
  Expect(creations.size() == 2 && creations.at(0).width == 1280 &&
         creations.at(0).height == 28);
  Expect(creations.size() == 2 && creations.at(0).anchor == -1);
  Expect(creations.size() == 2 &&
         creations.at(1).kind == app::WindowKind::kDock);
  Expect(creations.size() == 2 && creations.at(1).x == 300 &&
         creations.at(1).y == 650);
}

// Covers: desktop R35: a window below its kind's floor, or off the
// screen, is not made, and a refused one does not count against the limit.
void TestADesktopWindowThatBreaksARuleIsNotMade() {
  Harness harness(true);
  Desktop desktop(harness.App());

  const int status = RunAfterHandshake(harness, [&] {
    Expect(Is(desktop.CreateWindow(DesktopWindowKind::kBar, {.x = 0, .y = 0},
                                   {.width = 0, .height = 28}),
              Error::kWindowTooSmall));
    Expect(Is(desktop.CreateWindow(DesktopWindowKind::kBar, {.x = -1, .y = 0},
                                   {.width = 10, .height = 28}),
              Error::kOutOfRange));
    Expect(Is(desktop.CreateWindow(DesktopWindowKind::kBar, {.x = 0, .y = 0},
                                   {.width = 5000, .height = 28}),
              Error::kWindowTooWide));
    Expect(desktop
               .CreateWindow(DesktopWindowKind::kBar, {.x = 0, .y = 0},
                             {.width = 1, .height = 1})
               .has_value());
  });

  Expect(status == 1);
  Expect(SentOf<app::CreateWindow>(harness.Platform()).size() == 1);
}

// Covers: desktop R35: a menu window is anchored to a widget of the bar,
// sized to its content, and the desktop has three (a menu, its submenu's
// window and the dock's own, file-tracking R36).
void TestAMenuWindowIsAnchoredToAWidgetOfTheBar() {
  Harness harness(true);
  Desktop desktop(harness.App());
  const auto items = OneItemMenu(harness.App());

  const int status = RunAfterHandshake(harness, [&] {
    const Bar bar = MakeBar(desktop);
    if (bar.button == nullptr) {
      return;
    }
    for (int made = 0; made < 3; ++made) {
      Expect(desktop.CreateMenuWindow(*bar.button, items->Core()).has_value());
    }
    Expect(Is(desktop.CreateMenuWindow(*bar.button, items->Core()),
              Error::kTooManyDesktopWindows));
  });

  Expect(status == 1);
  const auto creations = SentOf<app::CreateWindow>(harness.Platform());
  Expect(creations.size() == 4);
  for (std::size_t each = 1; each < creations.size(); ++each) {
    Expect(creations.at(each).kind == app::WindowKind::kMenu);
    Expect(creations.at(each).anchor == 1);
    Expect(creations.at(each).width == 0 && creations.at(each).height == 0);
  }
}

// Covers: toolkit-parts R27: a menu window made over a pop-up menu carries its
// items, and the window's answer is the menu's `OnAnswer`, the item's value or
// none, once.
void TestAMenuWindowOverAPopUpMenuCarriesItsItemsAndAnswers() {
  Harness harness(true);
  Desktop desktop(harness.App());
  PopUpMenu<int> menu(harness.App());
  Expect(menu.AddItem("First", "", 10).has_value());
  Expect(menu.AddSeparator().has_value());
  Expect(menu.AddItem("Third", "", 30).has_value());
  PopUpMenu<int> empty(harness.App());
  std::vector<std::optional<int>> answers;
  menu.OnAnswer(
      [&answers](std::optional<int> value) { answers.push_back(value); });

  // The bar is window 1; the menu window is 2.
  const int status = RunAfterHandshake(
      harness,
      [&] {
        const Bar bar = MakeBar(desktop);
        if (bar.button == nullptr) {
          return;
        }
        Expect(Is(desktop.CreateMenuWindow(*bar.button, empty.Core()),
                  Error::kOutOfRange));
        Expect(desktop.CreateMenuWindow(*bar.button, menu.Core()).has_value());
      },
      {Messages(app::PopUpAnswer{.pop_up = 2, .item = 3},
                app::PopUpAnswer{.pop_up = 2, .item = 1},
                app::PopUpAnswer{.pop_up = 9, .item = 1})});

  Expect(status == 1);
  const auto creations = SentOf<app::CreateWindow>(harness.Platform());
  Expect(creations.size() == 2);
  Expect(creations.at(1).kind == app::WindowKind::kMenu);
  Expect(creations.at(1).items.size() == 3);
  Expect(creations.at(1).items.at(2).title == "Third");
  // The worker builds the menu from the items: the toolkit sends no node
  // message of window 2 (ADR 0027).
  for (const auto &set : SentOf<app::SetBox>(harness.Platform())) {
    Expect(set.window != 2);
  }
  Expect(answers == (std::vector<std::optional<int>>{30}));
}

// A menu of First (value 10) and Second (20), as the submenu tests make.
void FillTwoItems(PopUpMenu<int> &menu) {
  Expect(menu.AddItem("First", "", 10).has_value());
  Expect(menu.AddItem("Second", "", 20).has_value());
}

// Whether `desktop` makes a menu window of `menu` below the bar's button, whose
// second item opens the submenu of `items`.
bool MakesWithSubmenu(Desktop &desktop, const Bar &bar, PopUpMenu<int> &menu,
                      std::vector<solibre::toolkit::MenuWindowItem> items,
                      std::function<void(std::size_t, std::size_t)> pick) {
  return bar.button != nullptr &&
         desktop
             .CreateMenuWindow(*bar.button, menu.Core(),
                               {solibre::toolkit::MenuWindowSubmenu{
                                   .at = 1, .items = std::move(items)}},
                               std::move(pick))
             .has_value();
}

// Runs the harness, which makes a bar and a menu window of `menu` below its
// button whose second item opens the submenu of `items`, and has `later`
// answered.
int RunMakingASubmenu(Harness &harness, Desktop &desktop, PopUpMenu<int> &menu,
                      std::vector<solibre::toolkit::MenuWindowItem> items,
                      std::function<void(std::size_t, std::size_t)> pick,
                      const Batches &later = {}) {
  return RunAfterHandshake(
      harness,
      [&] {
        const Bar bar = MakeBar(desktop);
        Expect(MakesWithSubmenu(desktop, bar, menu, std::move(items),
                                std::move(pick)));
      },
      later);
}

// Covers: file-tracking R29, R36: a submenu names the item of its place as a
// submenu item, the window reserved for it, and its items as a list of the
// menu window after the menu's own.
void TestAMenuWindowSendsItsSubmenusAsListsAfterItsOwn() {
  Harness harness(true);
  Desktop desktop(harness.App());
  PopUpMenu<int> menu(harness.App());
  FillTwoItems(menu);

  const int status =
      RunMakingASubmenu(harness, desktop, menu,
                        {{.title = "A", .enabled = true, .shortcut = ""},
                         {.title = "", .enabled = true, .shortcut = ""},
                         {.title = "B", .enabled = false, .shortcut = ""}},
                        [](std::size_t, std::size_t) {});

  Expect(status == 1);
  const auto creations = SentOf<app::CreateWindow>(harness.Platform());
  Expect(creations.size() == 2);
  // The bar is window 1, the reserved window 2 and the menu window 3.
  Expect(creations.at(1).submenu_window == 2);
  Expect(creations.at(1).count == 2);
  const auto lists = SentOf<app::MenuItems>(harness.Platform());
  const auto sub = std::ranges::find_if(
      lists, [](const app::MenuItems &list) { return list.list == 2; });
  Expect(sub != lists.end());
  if (sub == lists.end()) {
    return;
  }
  Expect(sub->kind == 1 && sub->target == 3 && sub->count == 3);
  Expect(sub->items.at(0).title == "A" && !sub->items.at(2).enabled);
  const auto own = std::ranges::find_if(lists, [](const app::MenuItems &list) {
    return list.list == 0 && list.target == 3;
  });
  Expect(own != lists.end() && own->items.at(1).submenu);
}

// Covers: file-tracking R36: a pick in a submenu runs `on_submenu_pick` with
// the submenu's place and the item's, closes the menu window and gives the
// menu no answer; a pick of the menu's own item answers as it did.
void TestAPickInASubmenuIsReportedAndClosesTheMenuWindow() {
  Harness harness(true);
  Desktop desktop(harness.App());
  PopUpMenu<int> menu(harness.App());
  FillTwoItems(menu);
  std::vector<std::optional<int>> answers;
  menu.OnAnswer(
      [&answers](std::optional<int> value) { answers.push_back(value); });
  std::vector<std::pair<std::size_t, std::size_t>> picks;

  // The bar is window 1, the reserved window 2 and the menu window 3; the
  // submenu's items are 3 and 4, and the menu's own 1 and 2.
  const int status =
      RunMakingASubmenu(harness, desktop, menu,
                        {{.title = "A", .enabled = true, .shortcut = ""},
                         {.title = "B", .enabled = true, .shortcut = ""}},
                        [&picks](std::size_t at, std::size_t item) {
                          picks.emplace_back(at, item);
                        },
                        {Messages(app::PopUpAnswer{.pop_up = 3, .item = 4},
                                  app::PopUpAnswer{.pop_up = 9, .item = 3})});

  Expect(status == 1);
  Expect(picks.size() == 1 &&
         picks.at(0) == std::pair<std::size_t, std::size_t>(1, 1));
  Expect(answers.empty());
  Expect(SentOf<app::DestroyWindow>(harness.Platform()).size() == 1);
}

// Covers: file-tracking R36: an answer that comes after the menu window has
// closed reaches no one: nothing is picked and no window is closed.
void TestAnAnswerAfterTheMenuWindowClosedReachesNoOne() {
  Harness harness(true);
  Desktop desktop(harness.App());
  PopUpMenu<int> menu(harness.App());
  FillTwoItems(menu);
  std::size_t picks = 0;
  const int status = RunAfterHandshake(
      harness,
      [&] {
        const Bar bar = MakeBar(desktop);
        if (bar.button == nullptr) {
          return;
        }
        auto made = desktop.CreateMenuWindow(
            *bar.button, menu.Core(),
            {solibre::toolkit::MenuWindowSubmenu{
                .at = 1,
                .items = {{.title = "A", .enabled = true, .shortcut = ""}}}},
            [&picks](std::size_t, std::size_t) { ++picks; });
        Expect(made.has_value());
        if (made) {
          made->get().Close();
        }
      },
      {Messages(app::PopUpAnswer{.pop_up = 3, .item = 3})});

  Expect(status == 1);
  Expect(picks == 0);
}

// Covers: file-tracking R36: a place past the menu, a separator's, one given
// twice and a submenu with no item make nothing.
void TestASubmenuAtNoItemMakesNoWindow() {
  Harness harness(true);
  Desktop desktop(harness.App());
  PopUpMenu<int> menu(harness.App());
  FillTwoItems(menu);
  Expect(menu.AddSeparator().has_value());
  using solibre::toolkit::MenuWindowSubmenu;

  const int status = RunAfterHandshake(harness, [&] {
    const Bar bar = MakeBar(desktop);
    if (bar.button == nullptr) {
      return;
    }
    const auto makes = [&](const std::vector<MenuWindowSubmenu> &submenus) {
      return desktop.CreateMenuWindow(*bar.button, menu.Core(), submenus,
                                      [](std::size_t, std::size_t) {});
    };
    const std::vector<solibre::toolkit::MenuWindowItem> one{
        {.title = "A", .enabled = true, .shortcut = ""}};
    Expect(Is(makes({MenuWindowSubmenu{.at = 2, .items = one}}),
              Error::kOutOfRange));
    Expect(Is(makes({MenuWindowSubmenu{.at = 3, .items = one}}),
              Error::kOutOfRange));
    Expect(Is(makes({MenuWindowSubmenu{.at = 0, .items = one},
                     MenuWindowSubmenu{.at = 0, .items = one}}),
              Error::kOutOfRange));
    Expect(Is(makes({MenuWindowSubmenu{.at = 0, .items = {}}}),
              Error::kOutOfRange));
  });

  Expect(status == 1);
  Expect(SentOf<app::CreateWindow>(harness.Platform()).size() == 1);
}

// Covers: desktop R68: a widget outside the bar's window, or the bar's own
// root, is no anchor.
void TestAWidgetOutsideTheBarIsNoAnchor() {
  Harness harness(true);
  Desktop desktop(harness.App());
  const auto items = OneItemMenu(harness.App());
  Window &normal = harness.MakeWindow();
  auto outside = normal.SetContent(std::make_unique<Button>("Outside"));
  Expect(outside.has_value());
  if (!outside) {
    return;
  }

  const int status = RunAfterHandshake(harness, [&] {
    auto dock =
        desktop.CreateWindow(DesktopWindowKind::kDock, {.x = 0, .y = 700},
                             {.width = 600, .height = 60});
    Expect(dock.has_value());
    if (!dock) {
      return;
    }
    auto tile = dock->get().SetContent(std::make_unique<Button>("Tile"));
    Expect(tile.has_value());
    if (!tile) {
      return;
    }
    Expect(Is(desktop.CreateMenuWindow(outside->get(), items->Core()),
              Error::kAnchorNotInBar));
    // Before any bar there is none to anchor to either.
    Expect(Is(desktop.CreateMenuWindow(tile->get(), items->Core()),
              Error::kAnchorNotInBar));
    const Bar bar = MakeBar(desktop);
    Expect(Is(desktop.CreateMenuWindow(tile->get(), items->Core()),
              Error::kAnchorNotInBar));
    Expect(MakesAMenu(desktop, bar, *items));
  });

  Expect(status == 1);
  // The normal window, the dock, the bar and the one menu.
  Expect(SentOf<app::CreateWindow>(harness.Platform()).size() == 4);
}

// Covers: desktop R68: a widget that is in no window is no anchor.
void TestAWidgetInNoWindowIsNoAnchor() {
  Harness harness(true);
  Desktop desktop(harness.App());
  const Button loose("Loose");

  const int status = RunAfterHandshake(harness, [&] {
    const auto items = OneItemMenu(harness.App());
    const Bar bar = MakeBar(desktop);
    Expect(Is(desktop.CreateMenuWindow(loose, items->Core()),
              Error::kAnchorNotInBar));
    Expect(MakesAMenu(desktop, bar, *items));
  });

  Expect(status == 1);
}

// Covers: desktop R35: the desktop's windows count in the 256 a worker
// holds.
void TestTheDesktopsWindowsCountAgainstTheWindowLimit() {
  Harness harness(true);
  Desktop desktop(harness.App());
  for (int each = 0; each < 256; ++each) {
    (void)harness.MakeWindow({.width = 64, .height = 64},
                             {.width = 64, .height = 64});
  }

  const int status = RunAfterHandshake(harness, [&] {
    Expect(Is(desktop.CreateWindow(DesktopWindowKind::kBar, {.x = 0, .y = 0},
                                   {.width = 10, .height = 10}),
              Error::kTooManyWindows));
  });

  Expect(status == 1);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestAMenuWindowSendsItsSubmenusAsListsAfterItsOwn();
  TestAPickInASubmenuIsReportedAndClosesTheMenuWindow();
  TestASubmenuAtNoItemMakesNoWindow();
  TestAnAnswerAfterTheMenuWindowClosedReachesNoOne();
  TestEveryCallIsRefusedOffTheDesktopsConnection();
  TestACallBeforeTheEnvironmentIsRefusedAsNotTheDesktops();
  TestHandlersAreGivenWhatComesAfterTheyAreSet();
  TestHandlersAreGivenWhatCameBeforeTheyWereSet();
  TestADestroyedDesktopHearsNothingAndWhatComesIsKept();
  TestRequestsAreSentInTheNextTransaction();
  TestRaisingADesktopWindowGivesOutOfRange();
  TestTheBarAndTheDockAreMadeAtAPlaceEachOnce();
  TestADesktopWindowThatBreaksARuleIsNotMade();
  TestAMenuWindowIsAnchoredToAWidgetOfTheBar();
  TestAMenuWindowOverAPopUpMenuCarriesItsItemsAndAnswers();
  TestAWidgetOutsideTheBarIsNoAnchor();
  TestAWidgetInNoWindowIsNoAnchor();
  TestTheDesktopsWindowsCountAgainstTheWindowLimit();
  return check_status();
}
