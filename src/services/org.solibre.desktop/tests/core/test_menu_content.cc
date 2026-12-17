// Covers: desktop R24, R25
//
// The System menu and the app menu: their items in order, their shortcuts,
// Settings' state and Quit's reading while the app does not respond.
#include "core/menu_content.h"

#include <cstddef>
#include <string>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"

// The numbers are the rows of the menus.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::desktop::AppMenu;
using solibre::desktop::Item;
using solibre::desktop::kAboutItem;
using solibre::desktop::kQuitItem;
using solibre::desktop::kSeparatorItem;
using solibre::desktop::kSettingsItem;
using solibre::desktop::Menu;
using solibre::desktop::SystemMenu;
using solibre::testing::Expect;

// The item at `row`, or a blank one past the menu's end, so a menu that is too
// short fails the checks on it rather than ending the test.
Item ItemAt(const Menu &menu, std::size_t row) {
  return row < menu.items.size() ? menu.items[row] : Item{};
}

constexpr const char *kEllipsis = "\xE2\x80\xA6";

void TestTheSystemMenuIsSolibreWithOneAboutItem() {
  const Menu menu = SystemMenu();

  Expect(menu.title == "Solibre");
  Expect(menu.items.size() == 1);
  Expect(ItemAt(menu, 0).id == kAboutItem);
  Expect(ItemAt(menu, 0).title == "About Solibre");
  Expect(ItemAt(menu, 0).enabled);
  Expect(ItemAt(menu, 0).shortcut.empty());
}

void TestTheAppMenuHoldsAboutSettingsAndQuitBetweenSeparators() {
  const Menu menu = AppMenu("Files", true, false, false);

  Expect(menu.title == "Files");
  Expect(menu.items.size() == 5);
  Expect(ItemAt(menu, 0).id == kAboutItem);
  Expect(ItemAt(menu, 0).title == "About Files");
  Expect(ItemAt(menu, 0).shortcut.empty());
  Expect(ItemAt(menu, 1).id == kSeparatorItem);
  Expect(ItemAt(menu, 2).id == kSettingsItem);
  Expect(ItemAt(menu, 2).title == std::string("Settings") + kEllipsis);
  Expect(ItemAt(menu, 2).shortcut == "Super+,");
  Expect(ItemAt(menu, 3).id == kSeparatorItem);
  Expect(ItemAt(menu, 4).id == kQuitItem);
  Expect(ItemAt(menu, 4).title == "Quit Files");
  Expect(ItemAt(menu, 4).shortcut == "Super+Q");
}

void TestSettingsIsEnabledOnlyForAnAppThatHandlesIt() {
  Expect(ItemAt(AppMenu("Files", true, false, false), 2).enabled);
  Expect(!ItemAt(AppMenu("Files", false, false, false), 2).enabled);
}

// Covers: toolkit-parts R32: an app that has gone has no About to show.
void TestAboutIsDisabledForAnAppThatHasGone() {
  Expect(ItemAt(AppMenu("Files", true, false, false), 0).enabled);
  Expect(!ItemAt(AppMenu("Files", true, false, true), 0).enabled);
  Expect(ItemAt(AppMenu("Files", true, false, true), 4).enabled);
}

void TestSeparatorsAreNeverEnabledAndAboutAndQuitAlwaysAre() {
  const Menu menu = AppMenu("Files", false, false, false);

  Expect(!ItemAt(menu, 1).enabled);
  Expect(!ItemAt(menu, 3).enabled);
  Expect(ItemAt(menu, 0).enabled);
  Expect(ItemAt(menu, 4).enabled);
}

void TestQuitReadsForceQuitWhileTheAppDoesNotRespond() {
  const Menu hung = AppMenu("Files", true, true, false);

  Expect(ItemAt(hung, 4).title == "Force Quit Files");
  Expect(ItemAt(hung, 4).id == kQuitItem);
  Expect(ItemAt(hung, 4).enabled);
  // About reads as before, and the shortcut is still Quit's.
  Expect(ItemAt(hung, 0).title == "About Files");
  Expect(ItemAt(hung, 4).shortcut == "Super+Q");
}

void TestTheAppsNameIsTakenAsItIsGiven() {
  const Menu menu =
      AppMenu("\xD7\xA9\xD7\x9C\xD7\x95\xD7\x9D", false, false, false);

  Expect(menu.title == "\xD7\xA9\xD7\x9C\xD7\x95\xD7\x9D");
  Expect(ItemAt(menu, 0).title == "About \xD7\xA9\xD7\x9C\xD7\x95\xD7\x9D");
  Expect(ItemAt(menu, 4).title == "Quit \xD7\xA9\xD7\x9C\xD7\x95\xD7\x9D");
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestTheSystemMenuIsSolibreWithOneAboutItem();
  TestTheAppMenuHoldsAboutSettingsAndQuitBetweenSeparators();
  TestSettingsIsEnabledOnlyForAnAppThatHandlesIt();
  TestAboutIsDisabledForAnAppThatHasGone();
  TestSeparatorsAreNeverEnabledAndAboutAndQuitAlwaysAre();
  TestQuitReadsForceQuitWhileTheAppDoesNotRespond();
  TestTheAppsNameIsTakenAsItIsGiven();
  return check_status();
}
