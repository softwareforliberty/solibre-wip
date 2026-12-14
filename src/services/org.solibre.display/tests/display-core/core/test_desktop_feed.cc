// Covers: desktop R33, R34
//
// What the desktop is sent: only changes, a refused message proposed again, a
// focused set taken in part proposed again whole, and everything again after
// a reset.
#include "core/desktop_feed.h"

#include <cstddef>
#include <utility>
#include <variant>
#include <vector>

#include "core/app_model.h"
#include "core/found_apps.h"
#include "scene/menus.h"

#include "../../../../../../tests/support/check.h"
#include "../../../../../../tests/support/cxx/expect.h"

// The counts are the cases' own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::AppsView;
using solibre::display::DesktopAppState;
using solibre::display::DesktopFeed;
using solibre::display::DesktopFocusedApp;
using solibre::display::DesktopFocusedMenu;
using solibre::display::DesktopFocusedMenusEnd;
using solibre::display::DesktopFoundApp;
using solibre::display::DesktopMessage;
using solibre::display::FoundApp;
using solibre::display::FoundApps;
using solibre::display::RunState;
using solibre::testing::Expect;

FoundApps Two() {
  std::vector<FoundApp> apps(2);
  apps[0] = {"org.a.one", "One",     "one",        "icon",
             {},          "one.app", "/p/one.app", {}};
  apps[1] = {"org.a.two", "Two", "two", "", {}, "two.app", "/p/two.app", {}};
  return FoundApps(std::move(apps));
}

AppsView View() {
  AppsView view;
  view.apps.resize(2);
  return view;
}

void TakeAll(DesktopFeed &feed, const std::vector<DesktopMessage> &messages) {
  for (const DesktopMessage &message : messages) {
    feed.Taken(message);
  }
}

template <typename T>
const T *At(const std::vector<DesktopMessage> &messages, std::size_t index) {
  return index < messages.size() ? std::get_if<T>(&messages[index]) : nullptr;
}

void TestANewFeedProposesEverythingInOrder() {
  DesktopFeed feed;
  const auto messages = feed.Changes(Two(), View());
  // 2 found apps, 2 states, then the focused set: app and end.
  Expect(messages.size() == 6);
  const auto *first = At<DesktopFoundApp>(messages, 0);
  Expect(first != nullptr && first->app == 0 && first->count == 2 &&
         first->id == "org.a.one" && first->name == "One" &&
         first->bundle == "/p/one.app" && first->icon == "icon");
  Expect(At<DesktopFoundApp>(messages, 1) != nullptr);
  Expect(At<DesktopAppState>(messages, 2) != nullptr);
  Expect(At<DesktopAppState>(messages, 3) != nullptr);
  const auto *focused = At<DesktopFocusedApp>(messages, 4);
  Expect(focused != nullptr && focused->app == -1 && !focused->settings);
  Expect(At<DesktopFocusedMenusEnd>(messages, 5) != nullptr);
}

void TestOnlyChangesAreProposedOnceTheMessagesAreTaken() {
  DesktopFeed feed;
  TakeAll(feed, feed.Changes(Two(), View()));
  Expect(feed.Changes(Two(), View()).empty());
  AppsView view = View();
  view.apps[1].state = RunState::kRunning;
  view.apps[1].windows = 2;
  const auto messages = feed.Changes(Two(), view);
  Expect(messages.size() == 1);
  const auto *state = At<DesktopAppState>(messages, 0);
  Expect(state != nullptr && state->app == 1 &&
         state->state == RunState::kRunning && state->windows == 2);
}

void TestAPendingStartIsToldAsStarting() {
  DesktopFeed feed;
  TakeAll(feed, feed.Changes(Two(), View()));
  AppsView view = View();
  view.apps[0].state = RunState::kPending;
  const auto messages = feed.Changes(Two(), view);
  Expect(messages.size() == 1 && At<DesktopAppState>(messages, 0) != nullptr &&
         At<DesktopAppState>(messages, 0)->state == RunState::kStarting);
  TakeAll(feed, messages);
  view.apps[0].state = RunState::kStarting;
  Expect(feed.Changes(Two(), view).empty());
}

void TestAMessageTheOutputRefusedIsProposedAgain() {
  DesktopFeed feed;
  const auto first = feed.Changes(Two(), View());
  Expect(first.size() == 6);
  if (first.size() < 3) {
    return;
  }
  // Only the first found app and its state were taken.
  feed.Taken(first[0]);
  feed.Taken(first[2]);
  const auto again = feed.Changes(Two(), View());
  Expect(again.size() == 4);
  const auto *found = At<DesktopFoundApp>(again, 0);
  Expect(found != nullptr && found->app == 1);
  const auto *state = At<DesktopAppState>(again, 1);
  Expect(state != nullptr && state->app == 1);
}

void TestTheFocusedSetCarriesTheAppItsSettingsAndEachMenu() {
  DesktopFeed feed;
  TakeAll(feed, feed.Changes(Two(), View()));
  AppsView view = View();
  view.focused.app = 1;
  view.focused.menus.SetSettings(true);
  static_cast<void>(
      view.focused.menus.Set(0, {"Edit", {{7, "Copy", true, "Super+C"}}}));
  view.apps[1].focused = true;
  const auto messages = feed.Changes(Two(), view);
  Expect(messages.size() == 3);
  const auto *app = At<DesktopFocusedApp>(messages, 0);
  Expect(app != nullptr && app->app == 1 && app->settings);
  const auto *menu = At<DesktopFocusedMenu>(messages, 1);
  Expect(menu != nullptr && menu->menu == 0 && menu->spec.title == "Edit" &&
         menu->spec.items.size() == 1 && menu->spec.items[0].item == 7);
  Expect(At<DesktopFocusedMenusEnd>(messages, 2) != nullptr);
}

void TestAFocusedSetTakenInPartIsProposedAgainWhole() {
  DesktopFeed feed;
  TakeAll(feed, feed.Changes(Two(), View()));
  AppsView view = View();
  view.focused.app = 0;
  static_cast<void>(view.focused.menus.Set(0, {"Edit", {}}));
  const auto set = feed.Changes(Two(), view);
  Expect(set.size() == 3);
  if (set.size() < 2) {
    return;
  }
  feed.Taken(set[0]);
  feed.Taken(set[1]);
  const auto again = feed.Changes(Two(), view);
  Expect(again.size() == 3 && At<DesktopFocusedApp>(again, 0) != nullptr &&
         At<DesktopFocusedMenusEnd>(again, 2) != nullptr);
  TakeAll(feed, again);
  Expect(feed.Changes(Two(), view).empty());
}

void TestAChangedFocusedSetIsProposedWholeNotInParts() {
  DesktopFeed feed;
  AppsView view = View();
  TakeAll(feed, feed.Changes(Two(), view));
  static_cast<void>(view.focused.menus.Set(0, {"A", {}}));
  static_cast<void>(view.focused.menus.Set(1, {"B", {}}));
  TakeAll(feed, feed.Changes(Two(), view));
  view.focused.menus.RemoveFrom(1);
  const auto messages = feed.Changes(Two(), view);
  Expect(messages.size() == 3);
}

void TestAResetProposesEverythingAgain() {
  DesktopFeed feed;
  TakeAll(feed, feed.Changes(Two(), View()));
  feed.Reset();
  Expect(feed.Changes(Two(), View()).size() == 6);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestANewFeedProposesEverythingInOrder();
  TestOnlyChangesAreProposedOnceTheMessagesAreTaken();
  TestAPendingStartIsToldAsStarting();
  TestAMessageTheOutputRefusedIsProposedAgain();
  TestTheFocusedSetCarriesTheAppItsSettingsAndEachMenu();
  TestAFocusedSetTakenInPartIsProposedAgainWhole();
  TestAChangedFocusedSetIsProposedWholeNotInParts();
  TestAResetProposesEverythingAgain();
  return check_status();
}
