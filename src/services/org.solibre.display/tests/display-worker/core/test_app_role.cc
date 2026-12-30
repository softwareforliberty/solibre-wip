// Covers: desktop R27, R28, R33, R34, R39; system-settings R7, R8, R28;
// toolkit-parts R32
//
// What the app is to its worker: the desktop's requests only from the
// desktop, the desktop's messages only for it, and each message relayed as
// the other side's.
#include "core/app_role.h"

#include <optional>
#include <utility>
#include <variant>
#include <vector>

#include "../../../../../../tests/support/check.h"
#include "../../../../../../tests/support/cxx/expect.h"
#include "core/app_outbox.h"
#include "protocol/app.h"
#include "protocol/worker.h"

// The ids and counts are the cases' own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::AppRole;
using solibre::display::DesktopRequest;
using solibre::testing::Expect;
namespace app = solibre::display::protocol::app;
namespace worker = solibre::display::protocol::worker;

// The request the app's message is for a role that takes it, and a request
// that no case names when it isn't one.
DesktopRequest Request(const AppRole &role, const app::FromApp &message) {
  const auto given = role.ToCore(message);
  Expect(given.has_value());
  const std::optional<DesktopRequest> request = given.value_or(std::nullopt);
  Expect(request.has_value());
  return request.value_or(worker::Activate{999});
}

// The app's message that the core's is, for a role that is sent it, and a
// `close` that no case names when it isn't.
app::FromWorker Relayed(const AppRole &role, const worker::FromCore &message) {
  const auto given = role.ToApp(message);
  std::optional<app::FromWorker> relayed;
  if (given.has_value()) {
    const std::optional<app::FromWorker> &inner = *given;
    if (inner.has_value()) {
      relayed = solibre::display::CopyOf(*inner);
    }
  }
  Expect(relayed.has_value());
  if (!relayed.has_value()) {
    return app::Close{999};
  }
  return std::move(*relayed);
}

// The app's batch that the core's first batch of the focused set is, for a
// role that is sent it: menu 1's own list, of three items in all, of which
// these come.
app::FocusedMenuItems RelayedBatch(const AppRole &role,
                                   std::vector<worker::MenuItem> items) {
  return std::get<app::FocusedMenuItems>(Relayed(
      role,
      worker::FocusedMenuItems{
          .target = 1, .list = 0, .count = 3, .items = std::move(items)}));
}

// Covers: desktop R34, R39
void TestTheDesktopsRequestsGoToTheCoreAsTheCoresOwn() {
  const AppRole role(true);
  Expect(std::get<worker::Activate>(Request(role, app::Activate{3})).app == 3);
  Expect(std::get<worker::QuitApp>(Request(role, app::QuitApp{4})).app == 4);
  Expect(
      std::get<worker::OpenSettings>(Request(role, app::OpenSettings{5})).app ==
      5);
  const auto pick =
      std::get<worker::Pick>(Request(role, app::Pick{.app = 6, .item = 70}));
  Expect(pick.app == 6 && pick.item == 70);
  Expect(std::get<worker::RaiseWindow>(Request(role, app::RaiseWindow{8}))
             .window == 8);
}

// Covers: desktop R34
void TestAnAppThatIsNotTheDesktopMayNotMakeTheDesktopsRequests() {
  const AppRole role;
  Expect(!role.ToCore(app::Activate{3}).has_value());
  Expect(!role.ToCore(app::QuitApp{3}).has_value());
  Expect(!role.ToCore(app::OpenSettings{3}).has_value());
  Expect(!role.ToCore(app::Pick{.app = 3, .item = 1}).has_value());
}

// Covers: text-editor R16: every app may raise a window (which the worker
// checks is its own).
void TestAnyAppMayRaiseAWindow() {
  for (const bool desktop : {false, true}) {
    const AppRole role(desktop);
    Expect(std::get<worker::RaiseWindow>(Request(role, app::RaiseWindow{4}))
               .window == 4);
  }
}

// Covers: text-editor R14: an app that isn't the desktop asks to open a
// path, which goes to the core as it is.
void TestAnAppThatIsNotTheDesktopMayOpenADocument() {
  const AppRole role;
  Expect(std::get<worker::OpenDocument>(
             Request(role, app::OpenDocument{"/home/a.txt"}))
             .path == "/home/a.txt");
}

// Covers: text-editor R14: the desktop's `open-document` is a protocol error.
void TestTheDesktopMayNotOpenADocument() {
  const AppRole role(true);
  Expect(!role.ToCore(app::OpenDocument{"/home/a.txt"}).has_value());
}

// Covers: text-editor R14: the path is absolute and at most 4,095 bytes.
void TestTheDocumentsPathIsAbsoluteAndAtMost4095Bytes() {
  const AppRole role;
  Expect(!role.ToCore(app::OpenDocument{"a.txt"}).has_value());
  Expect(!role.ToCore(app::OpenDocument{""}).has_value());
  Expect(
      role.ToCore(app::OpenDocument{"/" + std::string(4094, 'a')}).has_value());
  Expect(!role.ToCore(app::OpenDocument{"/" + std::string(4095, 'a')})
              .has_value());
}

// Covers: toolkit-parts R32: the desktop asks the core to open an app's About,
// and an app that is not the desktop may not.
void TestTheDesktopsOpenAboutGoesToTheCoreAndAnAppsIsAProblem() {
  const AppRole desktop(true);
  Expect(std::get<worker::OpenAbout>(Request(desktop, app::OpenAbout{7})).app ==
         7);
  const AppRole other;
  Expect(!other.ToCore(app::OpenAbout{7}).has_value());
}

// Covers: toolkit-parts R32: any app is sent `about`.
void TestAnyAppIsSentAbout() {
  for (const bool desktop : {false, true}) {
    const AppRole role(desktop);
    Expect(std::holds_alternative<app::About>(Relayed(role, worker::About{})));
  }
}

void TestAnyOtherMessageOfTheAppIsNotARequest() {
  for (const bool desktop : {false, true}) {
    const AppRole role(desktop);
    const auto other = role.ToCore(app::Pong{1});
    Expect(other.has_value());
    Expect(!other.value_or(std::nullopt).has_value());
  }
}

// Covers: desktop R28: any app is sent these four.
void TestAnyAppIsSentQuitReopenSettingsAndPicked() {
  for (const bool desktop : {false, true}) {
    const AppRole role(desktop);
    Expect(std::holds_alternative<app::Quit>(Relayed(role, worker::Quit{})));
    Expect(
        std::holds_alternative<app::Reopen>(Relayed(role, worker::Reopen{})));
    Expect(std::holds_alternative<app::Settings>(
        Relayed(role, worker::Settings{})));
    Expect(std::get<app::Picked>(Relayed(role, worker::Picked{9})).item == 9);
  }
}

// Covers: toolkit-polish R46: the desktop is sent each item's check as it
// was declared.
void TestTheDesktopIsSentAnItemsCheck() {
  const AppRole role(true);
  const auto batch = RelayedBatch(
      role, {worker::MenuItem{.item = 4,
                              .title = "Wrap",
                              .enabled = true,
                              .shortcut = "",
                              .checkable = true,
                              .checked = true},
             worker::MenuItem{.item = 5,
                              .title = "Ruler",
                              .enabled = true,
                              .shortcut = "",
                              .checkable = true,
                              .checked = false},
             worker::MenuItem{
                 .item = 6, .title = "Open", .enabled = true, .shortcut = ""}});
  Expect(batch.items.size() == 3);
  Expect(batch.items.at(0).checkable && batch.items.at(0).checked);
  Expect(batch.items.at(1).checkable && !batch.items.at(1).checked);
  Expect(!batch.items.at(2).checkable && !batch.items.at(2).checked);
}

// Covers: file-tracking R42: the desktop is sent the focused set's batches,
// each with its target, list, count and the items' submenu mark.
void TestTheDesktopIsSentTheFocusedSetsBatches() {
  const AppRole role(true);
  const auto menu = std::get<app::FocusedMenu>(Relayed(
      role, worker::FocusedMenu{.menu = 1, .title = "File", .count = 3}));
  Expect(menu.count == 3);
  const auto batch = RelayedBatch(role, {worker::MenuItem{.item = 4,
                                                          .title = "Recent",
                                                          .enabled = true,
                                                          .shortcut = "",
                                                          .checkable = false,
                                                          .checked = false,
                                                          .submenu = true}});
  Expect(batch.target == 1 && batch.list == 0 && batch.count == 3);
  Expect(batch.items.size() == 1 && batch.items.at(0).submenu);
  const auto end = std::get<app::FocusedMenuItemsEnd>(
      Relayed(role, worker::FocusedMenuItemsEnd{.target = 1, .list = 4}));
  Expect(end.target == 1 && end.list == 4);
}

// Covers: desktop R27, R33, R34: the desktop is sent the found apps, their
// states and the focused set, as the app interface's.
void TestTheDesktopIsSentItsMessagesAsTheAppInterfacesOwn() {
  const AppRole role(true);
  const auto found = std::get<app::FoundApp>(
      Relayed(role, worker::FoundApp{.app = 2,
                                     .count = 5,
                                     .id = "org.a.2",
                                     .name = "App 2",
                                     .bundle = "/applications/a2",
                                     .icon = "icon"}));
  Expect(found.app == 2 && found.count == 5 && found.id == "org.a.2");
  Expect(found.name == "App 2" && found.bundle == "/applications/a2");
  Expect(found.icon == "icon");
  const auto state = std::get<app::AppState>(Relayed(
      role, worker::AppState{
                .app = 2, .state = worker::RunState::kRunning, .windows = 3}));
  Expect(state.state == app::RunState::kRunning && state.windows == 3);
  const auto focused = std::get<app::FocusedApp>(
      Relayed(role, worker::FocusedApp{.app = -1, .settings = true}));
  Expect(focused.app == -1 && focused.settings);
  const auto menu = std::get<app::FocusedMenu>(Relayed(
      role, worker::FocusedMenu{.menu = 1, .title = "File", .count = 1}));
  Expect(menu.menu == 1 && menu.title == "File" && menu.count == 1);
  const auto batch = std::get<app::FocusedMenuItems>(
      Relayed(role, worker::FocusedMenuItems{
                        .target = 1,
                        .list = 0,
                        .count = 1,
                        .items = {worker::MenuItem{.item = 4,
                                                   .title = "Open",
                                                   .enabled = true,
                                                   .shortcut = "Super+O"}}}));
  const app::MenuItem item =
      batch.items.empty() ? app::MenuItem{} : batch.items.at(0);
  Expect(item.item == 4 && item.title == "Open" && item.enabled);
  Expect(item.shortcut == "Super+O");
  Expect(std::holds_alternative<app::FocusedMenusEnd>(
      Relayed(role, worker::FocusedMenusEnd{})));
  Expect(
      std::holds_alternative<app::Dismiss>(Relayed(role, worker::Dismiss{})));
}

// Covers: desktop R34: the core never sends an app the desktop's messages.
void TestAnAppThatIsNotTheDesktopIsSentNoneOfTheDesktopsMessages() {
  const AppRole role;
  Expect(!role.ToApp(worker::FoundApp{.app = 0,
                                      .count = 1,
                                      .id = "a",
                                      .name = "A",
                                      .bundle = "",
                                      .icon = ""})
              .has_value());
  Expect(!role
              .ToApp(worker::AppState{
                  .app = 0, .state = worker::RunState::kStopped, .windows = 0})
              .has_value());
  Expect(
      !role.ToApp(worker::FocusedApp{.app = 0, .settings = false}).has_value());
  Expect(!role.ToApp(worker::FocusedMenu{.menu = 0, .title = "m", .count = 0})
              .has_value());
  Expect(!role.ToApp(worker::FocusedMenusEnd{}).has_value());
  Expect(!role.ToApp(worker::Dismiss{}).has_value());
}

void TestAnyOtherMessageOfTheCoreIsNotRelayed() {
  const AppRole role(true);
  const auto other = role.ToApp(worker::Focus{.window = 1, .focused = true});
  Expect(other.has_value() && !other->has_value());
}

// Covers: system-settings R7: a role that holds the theme right sends a
// `set-variant` to the core as the core's own.
void TestAnAppWithTheThemeRightAsksTheCoreForAVariant() {
  for (const bool desktop : {false, true}) {
    AppRole role(desktop);
    role.SetThemeRight(true);
    Expect(role.ThemeRight());
    const auto dark = std::get<worker::SetVariant>(
        Request(role, app::SetVariant{app::ThemeVariant::kDark}));
    Expect(dark.variant == worker::ThemeVariant::kDark);
    const auto light = std::get<worker::SetVariant>(
        Request(role, app::SetVariant{app::ThemeVariant::kLight}));
    Expect(light.variant == worker::ThemeVariant::kLight);
  }
}

// Covers: system-settings R7: a `set-variant` from an app without the right,
// the desktop included, is a protocol error.
void TestASetVariantFromAnAppWithoutTheThemeRightIsAProblem() {
  for (const bool desktop : {false, true}) {
    const AppRole role(desktop);
    Expect(!role.ThemeRight());
    Expect(!role.ToCore(app::SetVariant{app::ThemeVariant::kDark}).has_value());
  }
  AppRole revoked;
  revoked.SetThemeRight(true);
  revoked.SetThemeRight(false);
  Expect(
      !revoked.ToCore(app::SetVariant{app::ThemeVariant::kLight}).has_value());
}

// Covers: system-settings R8: the core's `variant` becomes the app's only for
// an app that holds the right.
void TestTheCoresVariantIsTheAppsOnlyForAnAppWithTheThemeRight() {
  AppRole role;
  Expect(!role.ToApp(worker::Variant{.variant = worker::ThemeVariant::kDark,
                                     .requested = false})
              .value_or(std::nullopt)
              .has_value());
  role.SetThemeRight(true);
  const auto dark = std::get<app::Variant>(
      Relayed(role, worker::Variant{.variant = worker::ThemeVariant::kDark,
                                    .requested = false}));
  Expect(dark.variant == app::ThemeVariant::kDark);
  const auto light = std::get<app::Variant>(
      Relayed(role, worker::Variant{.variant = worker::ThemeVariant::kLight,
                                    .requested = true}));
  Expect(light.variant == app::ThemeVariant::kLight);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestAnAppWithTheThemeRightAsksTheCoreForAVariant();
  TestASetVariantFromAnAppWithoutTheThemeRightIsAProblem();
  TestTheCoresVariantIsTheAppsOnlyForAnAppWithTheThemeRight();
  TestTheDesktopsRequestsGoToTheCoreAsTheCoresOwn();
  TestAnAppThatIsNotTheDesktopMayNotMakeTheDesktopsRequests();
  TestAnyAppMayRaiseAWindow();
  TestAnAppThatIsNotTheDesktopMayOpenADocument();
  TestTheDesktopMayNotOpenADocument();
  TestTheDocumentsPathIsAbsoluteAndAtMost4095Bytes();
  TestTheDesktopsOpenAboutGoesToTheCoreAndAnAppsIsAProblem();
  TestAnyAppIsSentAbout();
  TestAnyOtherMessageOfTheAppIsNotARequest();
  TestAnyAppIsSentQuitReopenSettingsAndPicked();
  TestTheDesktopIsSentAnItemsCheck();
  TestTheDesktopIsSentTheFocusedSetsBatches();
  TestTheDesktopIsSentItsMessagesAsTheAppInterfacesOwn();
  TestAnAppThatIsNotTheDesktopIsSentNoneOfTheDesktopsMessages();
  TestAnyOtherMessageOfTheCoreIsNotRelayed();
  return check_status();
}
