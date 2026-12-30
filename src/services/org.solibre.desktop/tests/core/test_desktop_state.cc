// Covers: desktop R23, R24, R25, R26, R27, R36, R37, R38, R39
//
// What the desktop's state gives the views and asks of the program: the bar's
// titles, the menus' items, the open menu and what closes it, what a press on a
// title, an item or a tile does, the tiles' backgrounds, the dock once every
// app has come, and the one About.
#include "core/desktop_state.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "core/about_content.h"
#include "core/dock_model.h"
#include "core/menu_content.h"

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"

// The numbers are screen sizes, places and the dock's measures in screen units.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::desktop::AboutContent;
using solibre::desktop::Activate;
using solibre::desktop::App;
using solibre::desktop::AskAbout;
using solibre::desktop::Background;
using solibre::desktop::BarModel;
using solibre::desktop::Box;
using solibre::desktop::DesktopState;
using solibre::desktop::DockModel;
using solibre::desktop::Effects;
using solibre::desktop::Item;
using solibre::desktop::Menu;
using solibre::desktop::Nothing;
using solibre::desktop::OpenSettings;
using solibre::desktop::Pick;
using solibre::desktop::QuitApp;
using solibre::desktop::RaiseAbout;
using solibre::desktop::Run;
using solibre::desktop::ShowAbout;
using solibre::desktop::SystemInfo;
using solibre::desktop::Tile;
using solibre::testing::Expect;

template <typename Value>
void Ignore(const Value & /*effects*/) {}

// What a request holds, or a blank one when it holds another kind, so a wrong
// request fails the checks on it rather than ending the test.
template <typename Alternative>
Alternative As(const solibre::desktop::Request &request) {
  const auto *held = std::get_if<Alternative>(&request);
  return held != nullptr ? *held : Alternative{};
}

Item ItemAt(const Menu &menu, std::size_t row) {
  return row < menu.items.size() ? menu.items[row] : Item{};
}

App MakeApp(const std::string &name, Run run = Run::kStopped) {
  App app;
  app.id = "org.solibre." + name;
  app.name = name;
  app.bundle = "/applications/" + name + ".app";
  app.icon = name;
  app.run = run;
  return app;
}

// A desktop on a 1280 by 800 screen that has been told of Files and Notes,
// with nothing focused.
DesktopState MakeState() {
  DesktopState state{SystemInfo{
      .edition = "desktop", .release = "6.12.1", .machine = "x86_64"}};
  Ignore(state.OnScreen(1280, 800));
  Ignore(state.OnFoundApp(0, 2, MakeApp("Files")));
  Ignore(state.OnFoundApp(1, 2, MakeApp("Notes")));
  return state;
}

Menu FurtherMenu(const std::string &title) {
  Menu menu;
  menu.title = title;
  menu.items = {
      Item{.id = 10, .title = "Open", .enabled = true, .shortcut = "Super+O"},
      Item{.id = 0, .title = {}, .enabled = false, .shortcut = {}},
      Item{.id = 11, .title = "Close", .enabled = false, .shortcut = {}}};
  return menu;
}

// Files, with a File menu, is the focused app.
DesktopState MakeFocused(bool settings = true) {
  DesktopState state = MakeState();
  Ignore(state.OnFocusedApp(0, settings, {FurtherMenu("File")}));
  return state;
}

DockModel DockOf(const DesktopState &state) {
  return state.Dock().value_or(DockModel{});
}

Tile TileAt(const DesktopState &state, std::size_t place) {
  const DockModel dock = DockOf(state);
  return place < dock.tiles.size() ? dock.tiles[place] : Tile{};
}

std::string TitleAt(const DesktopState &state, std::size_t place) {
  const BarModel bar = state.Bar();
  return place < bar.titles.size() ? bar.titles[place] : std::string{};
}

void ExpectNothing(const Effects &effects) {
  Expect(!effects.close_menu);
  Expect(!effects.open_menu);
  Expect(std::holds_alternative<Nothing>(effects.request));
}

void ExpectClosesOnly(const Effects &effects) {
  Expect(effects.close_menu);
  Expect(!effects.open_menu);
  Expect(std::holds_alternative<Nothing>(effects.request));
}

// The bar's titles (R23).

void TestWithNoFocusedAppTheBarShowsOnlyTheSystemTitle() {
  const DesktopState state = MakeState();

  Expect(state.Bar().titles == std::vector<std::string>({"Solibre"}));
}

void TestAFocusedAppAddsItsNameAndItsFurtherMenusTitles() {
  DesktopState state = MakeState();
  Ignore(
      state.OnFocusedApp(1, false, {FurtherMenu("File"), FurtherMenu("Go")}));

  Expect(state.Bar().titles ==
         std::vector<std::string>({"Solibre", "Notes", "File", "Go"}));
}

void TestAFocusedPlaceNoFoundAppHasAddsNothing() {
  DesktopState state = MakeState();
  Ignore(state.OnFocusedApp(7, true, {FurtherMenu("File")}));

  Expect(state.Bar().titles == std::vector<std::string>({"Solibre"}));
  Expect(state.MenuAt(1).items.empty());
}

void TestTheBarFillsTheScreensWidthAndReportsTheOpenTitle() {
  DesktopState state = MakeFocused();

  Expect(state.Bar().box == Box(0, 0, 1280, 28));
  Expect(!state.Bar().open);
  Ignore(state.PressTitle(2));
  Expect(state.Bar().open == std::optional<std::size_t>(2));
}

// The menus' content (R24, R25).

void TestTheSystemMenuIsTitle0AndTheAppMenuTitle1() {
  const DesktopState state = MakeFocused();

  Expect(state.MenuAt(0).title == "Solibre");
  Expect(state.MenuAt(0).items.size() == 1);
  Expect(state.MenuAt(1).title == "Files");
  Expect(state.MenuAt(1).items.size() == 5);
  Expect(ItemAt(state.MenuAt(1), 0).title == "About Files");
}

void TestFurtherMenusFollowInTheOrderTheCoreSentThem() {
  DesktopState state = MakeState();
  Ignore(state.OnFocusedApp(0, true, {FurtherMenu("File"), FurtherMenu("Go")}));

  Expect(state.MenuAt(2).title == "File");
  Expect(state.MenuAt(2).items.size() == 3);
  Expect(state.MenuAt(3).title == "Go");
  Expect(state.MenuAt(4).items.empty());
}

void TestSettingsFollowsTheFocusedSetAndForceQuitTheAppsState() {
  DesktopState state = MakeFocused(false);
  Expect(!ItemAt(state.MenuAt(1), 2).enabled);
  Expect(ItemAt(state.MenuAt(1), 4).title == "Quit Files");

  Ignore(state.OnFocusedApp(0, true, {}));
  Expect(ItemAt(state.MenuAt(1), 2).enabled);

  state.OnAppState(0, Run::kNotResponding, 1);
  Expect(ItemAt(state.MenuAt(1), 4).title == "Force Quit Files");
  state.OnAppState(0, Run::kRunning, 1);
  Expect(ItemAt(state.MenuAt(1), 4).title == "Quit Files");
}

void TestForceQuitFollowsTheOpenMenusAppWhenItsStateChanges() {
  DesktopState state = MakeFocused();
  Ignore(state.PressTitle(1));

  state.OnAppState(0, Run::kNotResponding, 1);

  // The menu stays open and its content reads Force Quit.
  Expect(state.Open() == std::optional<std::size_t>(1));
  Expect(ItemAt(state.MenuAt(1), 4).title == "Force Quit Files");
}

// Opening and closing menus (R26).

void TestAPressOnATitleOpensItsMenuAndASecondPressClosesIt() {
  DesktopState state = MakeFocused();

  const Effects open = state.PressTitle(1);
  Expect(open.open_menu == std::optional<std::size_t>(1));
  Expect(!open.close_menu);
  Expect(state.Open() == std::optional<std::size_t>(1));

  ExpectClosesOnly(state.PressTitle(1));
  Expect(!state.Open());
}

void TestAPressOnAnotherTitleOpensThatMenuInPlaceOfTheOpenOne() {
  DesktopState state = MakeFocused();
  Ignore(state.PressTitle(0));

  const Effects other = state.PressTitle(2);

  Expect(other.open_menu == std::optional<std::size_t>(2));
  Expect(state.Open() == std::optional<std::size_t>(2));
}

void TestATitleThereIsNotOpensNothing() {
  DesktopState state = MakeState();

  ExpectNothing(state.PressTitle(1));
  Expect(!state.Open());
  ExpectNothing(state.PressTitle(99));
}

void TestHoveringATitleSwitchesTheMenuOnlyWhileAnotherIsOpen() {
  DesktopState state = MakeFocused();
  ExpectNothing(state.HoverTitle(1));

  Ignore(state.PressTitle(0));
  const Effects switched = state.HoverTitle(1);
  Expect(switched.open_menu == std::optional<std::size_t>(1));
  Expect(!switched.close_menu);
  Expect(state.Open() == std::optional<std::size_t>(1));
}

void TestHoveringTheOpenTitleOrOneThereIsNotDoesNothing() {
  DesktopState state = MakeFocused();
  Ignore(state.PressTitle(1));

  ExpectNothing(state.HoverTitle(1));
  ExpectNothing(state.HoverTitle(9));
}

void TestEscapeAndDismissCloseTheOpenMenuAndOtherwiseDoNothing() {
  DesktopState state = MakeFocused();
  ExpectNothing(state.Escape());
  ExpectNothing(state.OnDismiss());

  Ignore(state.PressTitle(2));
  ExpectClosesOnly(state.Escape());
  Expect(!state.Open());

  Ignore(state.PressTitle(2));
  ExpectClosesOnly(state.OnDismiss());
  Expect(!state.Open());
}

void TestAPressOnATileOrTheBarWithAMenuOpenOnlyClosesIt() {
  DesktopState state = MakeFocused();
  Ignore(state.PressTitle(1));
  ExpectClosesOnly(state.PressTile(1));
  Expect(!state.Open());

  Ignore(state.PressTitle(1));
  ExpectClosesOnly(state.PressBar());
  Expect(!state.Open());

  ExpectNothing(state.PressBar());
}

void TestAChangeOfTheFocusedAppClosesTheOpenMenu() {
  DesktopState state = MakeFocused();
  Ignore(state.PressTitle(1));

  const Effects effects = state.OnFocusedApp(1, true, {FurtherMenu("File")});

  ExpectClosesOnly(effects);
  Expect(!state.Open());
}

void TestAFocusedSetThatChangesNoTitleLeavesTheMenuOpen() {
  DesktopState state = MakeFocused(false);
  Ignore(state.PressTitle(1));

  const Effects effects = state.OnFocusedApp(0, true, {FurtherMenu("File")});

  ExpectNothing(effects);
  Expect(state.Open() == std::optional<std::size_t>(1));
}

// Covers: toolkit-polish R46: a mark the app sets while its menu is open shows
// at once, so the open menu is opened again with the new items.
void TestAChangeOfTheOpenMenusItemsOpensItAgain() {
  DesktopState state = MakeFocused(false);
  Ignore(state.PressTitle(2));
  Menu changed = FurtherMenu("File");
  changed.items.at(0).checked = true;

  const Effects effects = state.OnFocusedApp(0, false, {changed});

  Expect(effects.open_menu == std::optional<std::size_t>(2));
  Expect(state.Open() == std::optional<std::size_t>(2));
  Expect(state.MenuAt(2).items.at(0).checked == std::optional<bool>(true));
}

void TestAChangeOfTheBarsTitlesClosesTheOpenMenu() {
  DesktopState state = MakeFocused();
  Ignore(state.PressTitle(2));

  ExpectClosesOnly(state.OnFocusedApp(0, true, {FurtherMenu("Edit")}));
  Expect(!state.Open());
}

void TestLosingTheFocusedAppClosesTheOpenMenuToo() {
  DesktopState state = MakeFocused();
  Ignore(state.PressTitle(0));

  ExpectClosesOnly(state.OnFocusedApp(std::nullopt, false, {}));
  Expect(state.Bar().titles == std::vector<std::string>({"Solibre"}));
}

void TestANewNameOfTheFocusedAppChangesATitleAndClosesTheMenu() {
  DesktopState state = MakeFocused();
  Ignore(state.PressTitle(1));

  ExpectClosesOnly(state.OnFoundApp(0, 2, MakeApp("Folders")));
  Expect(TitleAt(state, 1) == "Folders");
}

void TestANewScreenSizeClosesTheOpenMenuAndTheSameSizeDoesNot() {
  DesktopState state = MakeFocused();
  Ignore(state.PressTitle(1));

  ExpectNothing(state.OnScreen(1280, 800));
  Expect(state.Open() == std::optional<std::size_t>(1));
  ExpectClosesOnly(state.OnScreen(1920, 1080));
  Expect(!state.Open());
}

// Picking an item (R27) and the About windows (R39).

// The effects close the menu and pick `item` of the app at place 0.
void ExpectPicks(const Effects &effects, std::uint32_t item) {
  Expect(effects.close_menu);
  Expect(std::holds_alternative<Pick>(effects.request));
  Expect(As<Pick>(effects.request).app == 0);
  Expect(As<Pick>(effects.request).item == item);
}

void TestAnAppsOwnItemPicksIt() {
  DesktopState state = MakeFocused();
  Ignore(state.PressTitle(2));

  ExpectPicks(state.PressItem(2, 0), 10);
  Expect(!state.Open());
}

void TestADisabledItemASeparatorAndARowThereIsNotDoNothing() {
  DesktopState state = MakeFocused();
  Ignore(state.PressTitle(2));

  ExpectNothing(state.PressItem(2, 2));
  ExpectNothing(state.PressItem(2, 1));
  ExpectNothing(state.PressItem(2, 3));
  ExpectNothing(state.PressItem(2, 99));
  // The menu stays open.
  Expect(state.Open() == std::optional<std::size_t>(2));
}

// A File menu of Open (10), a submenu Recent (12) of A (20), a separator and a
// disabled B (21), and a disabled submenu Off (13) of C (22).
DesktopState MakeFocusedWithSubmenus() {
  Item recent{.id = 12, .title = "Recent", .enabled = true, .shortcut = {}};
  recent.is_submenu = true;
  recent.submenu = {
      Item{.id = 20, .title = "A", .enabled = true, .shortcut = {}},
      Item{.id = 0, .title = {}, .enabled = false, .shortcut = {}},
      Item{.id = 21, .title = "B", .enabled = false, .shortcut = {}}};
  Item off{.id = 13, .title = "Off", .enabled = false, .shortcut = {}};
  off.is_submenu = true;
  off.submenu = {Item{.id = 22, .title = "C", .enabled = true, .shortcut = {}}};
  DesktopState state = MakeState();
  Ignore(state.OnFocusedApp(
      0, true,
      {Menu{
          .title = "File",
          .items = {
              Item{.id = 10, .title = "Open", .enabled = true, .shortcut = {}},
              recent, off}}}));
  return state;
}

// Covers: file-tracking R36: a pick in a submenu closes the menu and asks the
// app for the item as a menu item's pick does; a press on the submenu item
// itself, a separator, a disabled item and a place there is not do nothing.
void TestAPickInASubmenuPicksItsItem() {
  DesktopState state = MakeFocusedWithSubmenus();
  Ignore(state.PressTitle(2));

  ExpectPicks(state.PressSubmenuItem(2, 1, 0), 20);
  Expect(!state.Open());
}

void TestAPressThatPicksNothingInASubmenuLeavesTheMenuOpen() {
  DesktopState state = MakeFocusedWithSubmenus();
  Ignore(state.PressTitle(2));

  ExpectNothing(state.PressSubmenuItem(2, 1, 1));
  ExpectNothing(state.PressSubmenuItem(2, 1, 2));
  ExpectNothing(state.PressSubmenuItem(2, 1, 9));
  ExpectNothing(state.PressSubmenuItem(2, 0, 0));
  ExpectNothing(state.PressSubmenuItem(2, 2, 0));
  ExpectNothing(state.PressSubmenuItem(1, 1, 0));
  ExpectNothing(state.PressItem(2, 1));
  Expect(state.Open() == std::optional<std::size_t>(2));
}

void TestARowOfAMenuThatIsNotOpenDoesNothing() {
  DesktopState state = MakeFocused();

  ExpectNothing(state.PressItem(2, 0));
  Ignore(state.PressTitle(0));
  ExpectNothing(state.PressItem(2, 0));
  Expect(state.Open() == std::optional<std::size_t>(0));
}

void TestTheAppMenuQuitsAndOpensSettingsOfTheFocusedApp() {
  DesktopState state = MakeFocused();
  Ignore(state.PressTitle(1));
  const Effects settings = state.PressItem(1, 2);
  Expect(settings.close_menu);
  Expect(std::holds_alternative<OpenSettings>(settings.request));
  Expect(As<OpenSettings>(settings.request).app == 0);

  Ignore(state.PressTitle(1));
  const Effects quit = state.PressItem(1, 4);
  Expect(quit.close_menu);
  Expect(std::holds_alternative<QuitApp>(quit.request));
  Expect(As<QuitApp>(quit.request).app == 0);
}

void TestSettingsDoesNothingWhileTheAppDoesNotHandleIt() {
  DesktopState state = MakeFocused(false);
  Ignore(state.PressTitle(1));

  ExpectNothing(state.PressItem(1, 2));
  Expect(state.Open() == std::optional<std::size_t>(1));
}

void TestAboutSolibreShowsTheSystemsAbout() {
  DesktopState state = MakeFocused();
  Ignore(state.PressTitle(0));

  const Effects effects = state.PressItem(0, 0);

  Expect(effects.close_menu);
  Expect(std::holds_alternative<ShowAbout>(effects.request));
  const AboutContent content = As<ShowAbout>(effects.request).content;
  Expect(content.title == "About Solibre");
  Expect(content.lines ==
         std::vector<std::string>({"Edition desktop", "Linux 6.12.1 x86_64"}));
}

// Covers: toolkit-parts R32, desktop R39: an app's `About <name>` asks for
// that app's About, which the app shows itself.
void TestAboutAnAppAsksTheAppForItsAbout() {
  DesktopState state = MakeFocused();
  state.OnAppState(0, Run::kRunning, 1);
  Ignore(state.PressTitle(1));

  const Effects effects = state.PressItem(1, 0);

  Expect(effects.close_menu);
  Expect(std::holds_alternative<AskAbout>(effects.request));
  Expect(As<AskAbout>(effects.request).app == 0);
}

// Covers: toolkit-parts R32: an app that has gone has no About to show, so
// its item is disabled.
void TestAboutIsDisabledWhileTheAppIsGone() {
  DesktopState state = MakeFocused();
  state.OnAppState(0, Run::kStopped, 0);
  Ignore(state.PressTitle(1));

  Expect(!state.MenuAt(1).items.at(0).enabled);
  ExpectNothing(state.PressItem(1, 0));
}

Effects PickSystemAbout(DesktopState &state) {
  Ignore(state.PressTitle(0));
  return state.PressItem(0, 0);
}

// Covers: desktop R39: picking About Solibre again raises its window.
void TestPickingTheShownSystemAboutAgainRaisesIt() {
  DesktopState state = MakeFocused();
  Expect(std::holds_alternative<ShowAbout>(PickSystemAbout(state).request));

  Expect(std::holds_alternative<RaiseAbout>(PickSystemAbout(state).request));
  Expect(std::holds_alternative<RaiseAbout>(PickSystemAbout(state).request));
}

void TestAClosedSystemAboutIsShownAgainRatherThanRaised() {
  DesktopState state = MakeFocused();
  Ignore(PickSystemAbout(state));
  state.OnAboutClosed();

  Expect(std::holds_alternative<ShowAbout>(PickSystemAbout(state).request));
}

// The dock's tiles (R37, R38).

void TestATilesBackgroundIsActiveForTheFocusedAppRunningForOneThatRuns() {
  DesktopState state = MakeState();
  state.OnAppState(1, Run::kRunning, 1);
  Ignore(state.OnFocusedApp(0, false, {}));

  Expect(TileAt(state, 0).background == Background::kActive);
  Expect(TileAt(state, 1).background == Background::kRunning);
}

void TestEachStateButStoppedMakesAnUnfocusedTileRunning() {
  DesktopState state = MakeFocused();
  Expect(TileAt(state, 1).background == Background::kNone);

  state.OnAppState(1, Run::kStarting, 0);
  Expect(TileAt(state, 1).background == Background::kRunning);
  state.OnAppState(1, Run::kRunning, 1);
  Expect(TileAt(state, 1).background == Background::kRunning);
  state.OnAppState(1, Run::kNotResponding, 1);
  Expect(TileAt(state, 1).background == Background::kRunning);
  state.OnAppState(1, Run::kStopped, 0);
  Expect(TileAt(state, 1).background == Background::kNone);
}

void TestTheFocusedTilesBackgroundIsActiveWhateverItsState() {
  DesktopState state = MakeFocused();

  state.OnAppState(0, Run::kStopped, 0);

  Expect(TileAt(state, 0).background == Background::kActive);
}

void TestATileCarriesItsAppsNameIconAndFolderInDockOrder() {
  const DesktopState state = MakeState();

  Expect(DockOf(state).tiles.size() == 2);
  Expect(TileAt(state, 0).name == "Files");
  Expect(TileAt(state, 0).icon == "Files");
  Expect(TileAt(state, 0).bundle == "/applications/Files.app");
  Expect(TileAt(state, 1).name == "Notes");
}

void TestAPressOnATileActivatesItsAppAndOneThereIsNotNothing() {
  DesktopState state = MakeState();

  const Effects effects = state.PressTile(1);

  Expect(!effects.close_menu);
  Expect(std::holds_alternative<Activate>(effects.request));
  Expect(As<Activate>(effects.request).app == 1);
  ExpectNothing(state.PressTile(2));
}

void TestTheDockIsMadeOnceEveryFoundAppHasComeAndTheScreenIsKnown() {
  DesktopState state{SystemInfo{}};
  Expect(!state.Dock());
  Ignore(state.OnScreen(1280, 800));
  Expect(!state.Dock());
  Ignore(state.OnFoundApp(1, 2, MakeApp("Notes")));
  Expect(!state.HasEveryApp());
  Expect(!state.Dock());

  Ignore(state.OnFoundApp(0, 2, MakeApp("Files")));

  Expect(state.HasEveryApp());
  Expect(DockOf(state).box == Box(578, 732, 124, 64));
}

void TestNoFoundAppsGiveNoDock() {
  DesktopState state{SystemInfo{}};
  Ignore(state.OnScreen(1280, 800));

  Expect(!state.HasEveryApp());
  Expect(!state.Dock());
}

void TestWithoutAScreenThereIsNoDock() {
  DesktopState state{SystemInfo{}};
  Ignore(state.OnFoundApp(0, 1, MakeApp("Files")));

  Expect(state.HasEveryApp());
  Expect(!state.Dock());
}

void TestTheDockAndTheBarAreMadeAgainForANewScreenSize() {
  DesktopState state = MakeState();

  Ignore(state.OnScreen(1920, 1080));

  Expect(state.Bar().box == Box(0, 0, 1920, 28));
  Expect(DockOf(state).box == Box(898, 1012, 124, 64));
}

void TestAFoundAppOutsideTheCountIsIgnored() {
  DesktopState state{SystemInfo{}};

  Ignore(state.OnFoundApp(2, 2, MakeApp("Late")));
  Ignore(state.OnFoundApp(0, 0, MakeApp("None")));
  Ignore(state.OnFoundApp(0, 17, MakeApp("Many")));
  state.OnAppState(5, Run::kRunning, 1);

  Expect(state.Apps().empty());
  Expect(!state.HasEveryApp());
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestWithNoFocusedAppTheBarShowsOnlyTheSystemTitle();
  TestAFocusedAppAddsItsNameAndItsFurtherMenusTitles();
  TestAFocusedPlaceNoFoundAppHasAddsNothing();
  TestTheBarFillsTheScreensWidthAndReportsTheOpenTitle();
  TestTheSystemMenuIsTitle0AndTheAppMenuTitle1();
  TestFurtherMenusFollowInTheOrderTheCoreSentThem();
  TestSettingsFollowsTheFocusedSetAndForceQuitTheAppsState();
  TestForceQuitFollowsTheOpenMenusAppWhenItsStateChanges();
  TestAPressOnATitleOpensItsMenuAndASecondPressClosesIt();
  TestAPressOnAnotherTitleOpensThatMenuInPlaceOfTheOpenOne();
  TestATitleThereIsNotOpensNothing();
  TestHoveringATitleSwitchesTheMenuOnlyWhileAnotherIsOpen();
  TestHoveringTheOpenTitleOrOneThereIsNotDoesNothing();
  TestEscapeAndDismissCloseTheOpenMenuAndOtherwiseDoNothing();
  TestAPressOnATileOrTheBarWithAMenuOpenOnlyClosesIt();
  TestAChangeOfTheFocusedAppClosesTheOpenMenu();
  TestAFocusedSetThatChangesNoTitleLeavesTheMenuOpen();
  TestAChangeOfTheOpenMenusItemsOpensItAgain();
  TestAChangeOfTheBarsTitlesClosesTheOpenMenu();
  TestLosingTheFocusedAppClosesTheOpenMenuToo();
  TestANewNameOfTheFocusedAppChangesATitleAndClosesTheMenu();
  TestANewScreenSizeClosesTheOpenMenuAndTheSameSizeDoesNot();
  TestAnAppsOwnItemPicksIt();
  TestADisabledItemASeparatorAndARowThereIsNotDoNothing();
  TestAPickInASubmenuPicksItsItem();
  TestAPressThatPicksNothingInASubmenuLeavesTheMenuOpen();
  TestARowOfAMenuThatIsNotOpenDoesNothing();
  TestTheAppMenuQuitsAndOpensSettingsOfTheFocusedApp();
  TestSettingsDoesNothingWhileTheAppDoesNotHandleIt();
  TestAboutSolibreShowsTheSystemsAbout();
  TestAboutAnAppAsksTheAppForItsAbout();
  TestAboutIsDisabledWhileTheAppIsGone();
  TestPickingTheShownSystemAboutAgainRaisesIt();
  TestAClosedSystemAboutIsShownAgainRatherThanRaised();
  TestATilesBackgroundIsActiveForTheFocusedAppRunningForOneThatRuns();
  TestEachStateButStoppedMakesAnUnfocusedTileRunning();
  TestTheFocusedTilesBackgroundIsActiveWhateverItsState();
  TestATileCarriesItsAppsNameIconAndFolderInDockOrder();
  TestAPressOnATileActivatesItsAppAndOneThereIsNotNothing();
  TestTheDockIsMadeOnceEveryFoundAppHasComeAndTheScreenIsKnown();
  TestNoFoundAppsGiveNoDock();
  TestWithoutAScreenThereIsNoDock();
  TestTheDockAndTheBarAreMadeAgainForANewScreenSize();
  TestAFoundAppOutsideTheCountIsIgnored();
  return check_status();
}
