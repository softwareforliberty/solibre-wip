// Covers: desktop R51
//
// The desktop's messages as the toolkit's values: given to a handler as they
// come, kept until a handler is set (the newest of each app, the newest whole
// focused set) and given to it then, and a `dismiss` before its handler
// dropped.
#include "core/desktop_events.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../support.h"
#include "protocol/app.h"
#include "solibre/toolkit/types.h"

// The numbers are places in dock order, counts and item ids.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

// jscpd:ignore-start (each file names the symbols it uses)
namespace app = solibre::display::protocol::app;
using solibre::testing::Expect;
using solibre::toolkit::AppRunState;
using solibre::toolkit::AppStateInfo;
using solibre::toolkit::FocusedAppInfo;
using solibre::toolkit::FoundAppInfo;
using solibre::toolkit::MenuInfo;
using solibre::toolkit::MenuItemInfo;
using solibre::toolkit::detail::DesktopEvents;
// jscpd:ignore-end

app::FoundApp Found(std::uint32_t place, const std::string &name) {
  return app::FoundApp{place,         3, "org." + name, name, "/bundle/" + name,
                       name + "-icon"};
}

app::AppState State(std::uint32_t place, app::RunState state,
                    std::uint32_t windows) {
  return app::AppState{place, state, windows};
}

// A focused set of the app with one menu of one item, the whole of it.
void FocusSet(DesktopEvents &events, std::int32_t place, bool settings,
              const std::string &menu) {
  events.On(app::FocusedApp{place, settings});
  events.On(app::FocusedMenu{0, menu, 1});
  events.On(app::FocusedMenuItems{
      0, 0, 1, {app::MenuItem{7, "Open", true, "Super+O"}}});
  events.On(app::FocusedMenuItemsEnd{0, 0});
  events.On(app::FocusedMenusEnd{});
}

// What `FocusSet` with the same arguments gives.
FocusedAppInfo OneMenu(std::size_t place, bool settings,
                       const std::string &menu) {
  return FocusedAppInfo{
      place,
      settings,
      {MenuInfo{menu, {MenuItemInfo{7, "Open", true, "Super+O"}}}}};
}

// Whether the `place`th of `all` is `expected`, and there is one.
template <typename T>
bool Is(const std::vector<T> &all, std::size_t place, const T &expected) {
  return place < all.size() && all.at(place) == expected;
}

// Records what each handler was given.
struct Heard {
  std::vector<FoundAppInfo> found;
  std::vector<AppStateInfo> states;
  std::vector<FocusedAppInfo> focused;
  int dismissed = 0;
};

void Listen(DesktopEvents &events, Heard &heard) {
  events.OnFoundApp(
      [&heard](const FoundAppInfo &info) { heard.found.push_back(info); });
  events.OnAppState(
      [&heard](const AppStateInfo &info) { heard.states.push_back(info); });
  events.OnFocusedApp(
      [&heard](const FocusedAppInfo &info) { heard.focused.push_back(info); });
  events.OnDismiss([&heard] { ++heard.dismissed; });
}

void TestMessagesAreGivenAsTheValuesTheyCarryWhenHandlersAreSet() {
  DesktopEvents events;
  Heard heard;
  Listen(events, heard);

  events.On(Found(2, "files"));
  events.On(State(2, app::RunState::kNotResponding, 4));
  FocusSet(events, 2, true, "File");
  events.On(app::Dismiss{});

  Expect(heard.found.size() == 1);
  Expect(Is(
      heard.found, 0,
      FoundAppInfo{2, 3, "org.files", "files", "/bundle/files", "files-icon"}));
  Expect(heard.states.size() == 1);
  Expect(Is(heard.states, 0, AppStateInfo{2, AppRunState::kNotResponding, 4}));
  Expect(heard.focused.size() == 1);
  Expect(
      Is(heard.focused, 0,
         FocusedAppInfo{
             2,
             true,
             {MenuInfo{"File", {MenuItemInfo{7, "Open", true, "Super+O"}}}}}));
  Expect(heard.dismissed == 1);
}

void TestEveryRunStateIsMapped() {
  DesktopEvents events;
  Heard heard;
  Listen(events, heard);
  events.On(State(0, app::RunState::kStopped, 0));
  events.On(State(0, app::RunState::kStarting, 0));
  events.On(State(0, app::RunState::kRunning, 1));
  events.On(State(0, app::RunState::kNotResponding, 1));
  Expect(heard.states.size() == 4);
  Expect(Is(heard.states, 0, AppStateInfo{0, AppRunState::kStopped, 0}));
  Expect(Is(heard.states, 1, AppStateInfo{0, AppRunState::kStarting, 0}));
  Expect(Is(heard.states, 2, AppStateInfo{0, AppRunState::kRunning, 1}));
  Expect(Is(heard.states, 3, AppStateInfo{0, AppRunState::kNotResponding, 1}));
}

void TestWhatCameBeforeAHandlerIsGivenWhenItIsSet() {
  DesktopEvents events;
  events.On(Found(1, "b"));
  events.On(Found(0, "a"));
  events.On(State(1, app::RunState::kRunning, 2));
  events.On(State(0, app::RunState::kStarting, 0));
  FocusSet(events, 1, false, "Edit");

  Heard heard;
  Listen(events, heard);

  // In dock order, whatever the order they came in.
  Expect(heard.found.size() == 2);
  Expect(Is(heard.found, 0,
            FoundAppInfo{0, 3, "org.a", "a", "/bundle/a", "a-icon"}));
  Expect(Is(heard.found, 1,
            FoundAppInfo{1, 3, "org.b", "b", "/bundle/b", "b-icon"}));
  Expect(heard.states.size() == 2);
  Expect(Is(heard.states, 0, AppStateInfo{0, AppRunState::kStarting, 0}));
  Expect(Is(heard.states, 1, AppStateInfo{1, AppRunState::kRunning, 2}));
  Expect(heard.focused.size() == 1);
  Expect(Is(heard.focused, 0, OneMenu(1, false, "Edit")));
}

void TestOnlyTheNewestOfEachAppIsKept() {
  DesktopEvents events;
  events.On(Found(0, "old"));
  events.On(Found(0, "new"));
  events.On(State(0, app::RunState::kStarting, 0));
  events.On(State(0, app::RunState::kRunning, 3));
  FocusSet(events, 0, false, "First");
  FocusSet(events, 1, true, "Second");

  Heard heard;
  Listen(events, heard);

  Expect(heard.found.size() == 1);
  Expect(Is(heard.found, 0,
            FoundAppInfo{0, 3, "org.new", "new", "/bundle/new", "new-icon"}));
  Expect(heard.states.size() == 1);
  Expect(Is(heard.states, 0, AppStateInfo{0, AppRunState::kRunning, 3}));
  Expect(heard.focused.size() == 1);
  Expect(Is(heard.focused, 0, OneMenu(1, true, "Second")));
}

void TestWhatWasGivenIsNotGivenAgain() {
  DesktopEvents events;
  events.On(Found(0, "a"));
  Heard first;
  Listen(events, first);
  Heard second;
  Listen(events, second);
  Expect(first.found.size() == 1);
  Expect(second.found.empty());
}

void TestAFocusedSetIsGatheredIntoOneCall() {
  DesktopEvents events;
  Heard heard;
  Listen(events, heard);

  events.On(app::FocusedApp{3, false});
  Expect(heard.focused.empty());
  events.On(app::FocusedMenu{0, "One", 0});
  events.On(app::FocusedMenu{1, "Two", 1});
  events.On(app::FocusedMenuItems{1, 0, 1, {app::MenuItem{0, "", true, ""}}});
  events.On(app::FocusedMenuItemsEnd{1, 0});
  Expect(heard.focused.empty());
  events.On(app::FocusedMenusEnd{});

  Expect(heard.focused.size() == 1);
  Expect(Is(heard.focused, 0,
            FocusedAppInfo{
                3,
                false,
                {MenuInfo{"One", {}},
                 MenuInfo{"Two", {MenuItemInfo{0, std::nullopt, true, ""}}}}}));
}

// Covers: file-tracking R42: a menu's items come in batches, each added to the
// menu it targets, and a batch of a list no submenu item opens is left out.
void TestABatchedMenuIsGatheredIntoOneCall() {
  DesktopEvents events;
  Heard heard;
  Listen(events, heard);
  events.On(app::FocusedApp{2, false});
  events.On(app::FocusedMenu{0, "File", 3});
  events.On(app::FocusedMenuItems{0, 0, 3, {app::MenuItem{1, "A", true, ""}}});
  events.On(app::FocusedMenuItems{
      0,
      0,
      3,
      {app::MenuItem{2, "B", true, ""}, app::MenuItem{0, "", true, ""}}});
  events.On(app::FocusedMenuItemsEnd{0, 0});
  events.On(app::FocusedMenuItems{0, 2, 1, {app::MenuItem{9, "C", true, ""}}});
  events.On(app::FocusedMenuItemsEnd{0, 2});
  events.On(app::FocusedMenusEnd{});
  Expect(heard.focused.size() == 1);
  Expect(Is(
      heard.focused, 0,
      FocusedAppInfo{2,
                     false,
                     {MenuInfo{"File",
                               {MenuItemInfo{1, "A", true, ""},
                                MenuItemInfo{2, "B", true, ""},
                                MenuItemInfo{0, std::nullopt, true, ""}}}}}));
}

// Covers: file-tracking R42: a focused set the desktop can't hold for want of
// memory is dropped whole, and it keeps the set it last showed.
void TestASetThatCannotBeHeldIsDroppedAndTheLastKept() {
  solibre::toolkit::testing::SwitchedMemory memory;
  DesktopEvents events(memory);
  Heard heard;
  Listen(events, heard);
  FocusSet(events, 3, false, "One");
  Expect(heard.focused.size() == 1);

  events.On(app::FocusedApp{4, false});
  events.On(app::FocusedMenu{0, "Two", 1});
  memory.Fail(true);
  events.On(app::FocusedMenuItems{
      0, 0, 1, {app::MenuItem{7, "Open", true, "Super+O"}}});
  memory.Fail(false);
  events.On(app::FocusedMenuItemsEnd{0, 0});
  events.On(app::FocusedMenusEnd{});
  Expect(heard.focused.size() == 1);

  FocusSet(events, 5, false, "Three");
  Expect(heard.focused.size() == 2);
}

// Covers: file-tracking R29, R36: a submenu item reaches the desktop with the
// items of its list, which follows the menu's own.
void TestASubmenuItemIsGivenWithItsItems() {
  DesktopEvents events;
  Heard heard;
  Listen(events, heard);
  events.On(app::FocusedApp{2, false});
  events.On(app::FocusedMenu{0, "File", 1});
  events.On(app::FocusedMenuItems{
      0, 0, 1, {app::MenuItem{5, "Recent", true, "", false, false, true}}});
  events.On(app::FocusedMenuItemsEnd{0, 0});
  events.On(app::FocusedMenuItems{
      0,
      5,
      2,
      {app::MenuItem{6, "A", true, ""}, app::MenuItem{7, "B", true, ""}}});
  events.On(app::FocusedMenuItemsEnd{0, 5});
  events.On(app::FocusedMenusEnd{});
  Expect(heard.focused.size() == 1);
  const MenuItemInfo recent = heard.focused.at(0).menus.at(0).items.at(0);
  Expect(recent.is_submenu);
  Expect(recent.submenu.size() == 2);
  Expect(recent.submenu.at(1).item == 7);
}

// Covers: toolkit-polish R46: a checkable item's mark reaches the desktop,
// and an item that isn't checkable has none.
void TestACheckableItemsMarkIsGivenAndOthersHaveNone() {
  DesktopEvents events;
  Heard heard;
  Listen(events, heard);
  events.On(app::FocusedApp{0, false});
  events.On(app::FocusedMenu{0, "View", 3});
  events.On(app::FocusedMenuItems{
      0,
      0,
      3,
      {app::MenuItem{1, "Bars", true, "", true, true},
       app::MenuItem{2, "Tabs", true, "", true, false},
       app::MenuItem{3, "Plain", true, "", false, false}}});
  events.On(app::FocusedMenuItemsEnd{0, 0});
  events.On(app::FocusedMenusEnd{});

  Expect(heard.focused.size() == 1);
  const auto &items = heard.focused.at(0).menus.at(0).items;
  Expect(items.at(0).checked == std::optional<bool>(true));
  Expect(items.at(1).checked == std::optional<bool>(false));
  Expect(!items.at(2).checked.has_value());
}

void TestNoFocusedAppIsNoPlace() {
  DesktopEvents events;
  Heard heard;
  Listen(events, heard);
  events.On(app::FocusedApp{-1, false});
  events.On(app::FocusedMenusEnd{});
  Expect(heard.focused.size() == 1);
  Expect(Is(heard.focused, 0, FocusedAppInfo{}));
}

void TestASetThatBeganAfterAnEarlierOneStartsAgainFromNothing() {
  DesktopEvents events;
  Heard heard;
  Listen(events, heard);
  FocusSet(events, 0, true, "Old");
  events.On(app::FocusedApp{1, false});
  events.On(app::FocusedMenusEnd{});
  Expect(heard.focused.size() == 2);
  Expect(Is(heard.focused, 0, OneMenu(0, true, "Old")));
  Expect(Is(heard.focused, 1, FocusedAppInfo{1, false, {}}));
}

void TestADismissBeforeItsHandlerIsDropped() {
  DesktopEvents events;
  events.On(app::Dismiss{});
  Heard heard;
  Listen(events, heard);
  Expect(heard.dismissed == 0);
  events.On(app::Dismiss{});
  Expect(heard.dismissed == 1);
}

void TestAnEmptyHandlerKeepsWhatCame() {
  DesktopEvents events;
  events.On(Found(0, "a"));
  events.OnFoundApp({});
  Heard heard;
  Listen(events, heard);
  Expect(heard.found.size() == 1);
}

void TestClearTakesTheHandlersAwayAndKeepsAgain() {
  DesktopEvents events;
  Heard heard;
  Listen(events, heard);
  events.Clear();
  events.On(Found(0, "a"));
  events.On(app::Dismiss{});
  Expect(heard.found.empty() && heard.dismissed == 0);

  Heard later;
  Listen(events, later);
  Expect(later.found.size() == 1);
}

void TestAHandlerMaySetAnotherWhileItIsCalled() {
  DesktopEvents events;
  Heard heard;
  events.OnFoundApp([&](const FoundAppInfo &info) {
    heard.found.push_back(info);
    events.OnFoundApp({});
  });
  events.On(Found(0, "a"));
  events.On(Found(1, "b"));
  Expect(heard.found.size() == 1);
}

// Covers: toolkit-parts R37: an app with no icon has none, not an empty name.
void TestAnAppWithNoIconHasNone() {
  DesktopEvents events;
  Heard heard;
  Listen(events, heard);
  events.On(app::FoundApp{0, 1, "org.a", "a", "/bundle/a", ""});
  Expect(heard.found.size() == 1);
  Expect(!heard.found.at(0).icon.has_value());
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestASubmenuItemIsGivenWithItsItems();
  TestASetThatCannotBeHeldIsDroppedAndTheLastKept();
  TestMessagesAreGivenAsTheValuesTheyCarryWhenHandlersAreSet();
  TestEveryRunStateIsMapped();
  TestWhatCameBeforeAHandlerIsGivenWhenItIsSet();
  TestOnlyTheNewestOfEachAppIsKept();
  TestWhatWasGivenIsNotGivenAgain();
  TestAFocusedSetIsGatheredIntoOneCall();
  TestABatchedMenuIsGatheredIntoOneCall();
  TestACheckableItemsMarkIsGivenAndOthersHaveNone();
  TestNoFocusedAppIsNoPlace();
  TestASetThatBeganAfterAnEarlierOneStartsAgainFromNothing();
  TestADismissBeforeItsHandlerIsDropped();
  TestAnEmptyHandlerKeepsWhatCame();
  TestClearTakesTheHandlersAwayAndKeepsAgain();
  TestAHandlerMaySetAnotherWhileItIsCalled();
  TestAnAppWithNoIconHasNone();
  return check_status();
}
