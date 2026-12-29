// Covers: desktop R27, R49, R50
//
// An app's further menus through the public API, over a fake worker: what
// each call sends, what each rule gives and changes nothing of, the menus sent
// again on a new session, and `picked` calling its item's handler.
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../fake_platform.h"
#include "../menu_lists.h"
#include "harness.h"
#include "protocol/app.h"
#include "solibre/toolkit/application.h"
#include "solibre/toolkit/error.h"
#include "solibre/toolkit/menu.h"

// The numbers are the menu Limits and arbitrary values in them.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace app = solibre::display::protocol::app;

// Covers: file-tracking Q2 (ADR 0016): `Menu` has the layout it had before
// submenus: its application, its key and its items, and nothing more.
static_assert(sizeof(solibre::toolkit::Menu) ==
              2 * sizeof(void *) + sizeof(std::vector<std::unique_ptr<int>>));

using solibre::testing::Expect;
using solibre::toolkit::Error;
using solibre::toolkit::Menu;
using solibre::toolkit::MenuItem;
using solibre::toolkit::Submenu;
using solibre::toolkit::testing::Harness;
using solibre::toolkit::testing::Is;
using solibre::toolkit::testing::Messages;
using solibre::toolkit::testing::SentOf;

Menu &AddMenu(Harness &harness, const std::string &title) {
  auto menu = harness.App().AddMenu(title);
  Expect(menu.has_value());
  return menu->get();
}

MenuItem &AddItem(Menu &menu, const std::string &title,
                  const std::string &shortcut = "") {
  auto item = menu.AddItem(title, shortcut);
  Expect(item.has_value());
  return item->get();
}

// Runs two turns, and gives the menus sent.
std::vector<solibre::toolkit::testing::Listed<app::SetMenu>> RunTwoTurns(
    Harness &harness) {
  Expect(harness.Run({Messages(), Messages()}) == 1);
  return SentOf<app::SetMenu>(harness.Platform());
}

// Covers: desktop R49: the menus are sent at the next transaction, whole,
// each once.
void TestMenusAreSentInTheNextTransactionWithTheirItems() {
  Harness harness;
  Menu &file = AddMenu(harness, "File");
  MenuItem &open = AddItem(file, "Open", "Super+O");
  Expect(file.AddSeparator().has_value());
  Expect(open.SetEnabled(false).has_value());
  Menu &edit = AddMenu(harness, "Edit");
  Expect(edit.SetTitle("Change").has_value());

  const auto sets = RunTwoTurns(harness);
  Expect(sets.size() == 2);
  Expect(sets.at(0).menu == 0 && sets.at(0).title == "File");
  Expect(sets.at(0).items.size() == 2);
  Expect(sets.at(0).items.at(0).title == "Open");
  Expect(!sets.at(0).items.at(0).enabled);
  Expect(sets.at(0).items.at(0).shortcut == "Super+O");
  Expect(sets.at(0).items.at(1).item == 0);
  Expect(sets.at(1).menu == 1 && sets.at(1).title == "Change");
  Expect(harness.Platform().Count<app::Commit>() == 1);
}

// Covers: toolkit-polish R46: SetChecked makes the item checkable, sends
// its mark, and IsChecked gives it back.
void TestACheckedItemIsSentCheckableAndReadBack() {
  Harness harness;
  Menu &view = AddMenu(harness, "View");
  MenuItem &bars = AddItem(view, "Bars");
  const MenuItem &plain = AddItem(view, "Plain");
  Expect(!bars.IsChecked());
  Expect(bars.SetChecked(true).has_value());

  const auto sets = RunTwoTurns(harness);
  Expect(sets.size() == 1);
  Expect(sets.at(0).items.at(0).checkable && sets.at(0).items.at(0).checked);
  Expect(!sets.at(0).items.at(1).checkable);
  Expect(bars.IsChecked() && !plain.IsChecked());
}

// Covers: desktop R49: a rule broken gives its error, and nothing is sent of
// the call.
void TestACallThatBreaksARuleGivesItsErrorAndSendsNothing() {
  Harness harness;
  Menu &menu = AddMenu(harness, "Menu");
  MenuItem &item = AddItem(menu, "Item", "Super+K");
  Expect(Is(harness.App().AddMenu(""), Error::kMenuTitleInvalid));
  Expect(Is(menu.SetTitle(std::string(65, 'x')), Error::kMenuTitleInvalid));
  Expect(Is(menu.AddItem("Other", "Super+Q"), Error::kShortcutInvalid));
  Expect(Is(menu.AddItem("Other", "Super+K"), Error::kShortcutRepeated));
  Expect(Is(menu.AddItem(std::string(65, 'x')), Error::kMenuItemInvalid));
  Expect(Is(item.SetShortcut("Super+W"), Error::kShortcutInvalid));
  Expect(Is(item.SetTitle(std::string(65, 'x')), Error::kMenuItemInvalid));
  for (int each = 0; each < 7; ++each) {
    Expect(harness.App().AddMenu("Menu").has_value());
  }
  Expect(Is(harness.App().AddMenu("Ninth"), Error::kTooManyMenus));
  for (int each = 0; each < 31; ++each) {
    Expect(menu.AddItem("Item").has_value());
  }
  // No count of items bounds a menu (file-tracking R42).
  Expect(menu.AddItem("Last").has_value());

  const auto sets = RunTwoTurns(harness);
  Expect(sets.size() == 8);
  Expect(sets.at(0).items.size() == 33);
  Expect(sets.at(0).items.at(0).title == "Item");
  Expect(sets.at(0).items.at(0).shortcut == "Super+K");
}

// Covers: desktop R49 (S24): a menu removed goes alone; a later menu's objects
// are still the app's, and the worker is sent that menu at its new place.
void TestRemovingAMenuLeavesTheLaterMenusAndTheirObjectsValid() {
  Harness harness;
  Menu &first = AddMenu(harness, "First");
  Menu &second = AddMenu(harness, "Second");
  Menu &third = AddMenu(harness, "Third");
  MenuItem &kept = AddItem(third, "Kept");
  // The menus are sent in the first turn, and changed in the second.
  harness.App().Post([&] {
    harness.App().Post([&] {
      second.Remove();
      Expect(kept.SetTitle("Still").has_value());
      Expect(third.AddItem("More").has_value());
      Expect(first.SetTitle("Same").has_value());
    });
  });

  const auto sets = RunTwoTurns(harness);
  Expect(sets.size() == 5);
  const auto removes = SentOf<app::RemoveMenu>(harness.Platform());
  Expect(removes.size() == 1 && removes.at(0).menu == 1);
  Expect(sets.at(3).menu == 0 && sets.at(3).title == "Same");
  Expect(sets.at(4).menu == 1 && sets.at(4).title == "Third");
  Expect(sets.at(4).items.size() == 2);
  Expect(sets.at(4).items.at(0).title == "Still");
  Expect(sets.at(4).items.at(1).title == "More");
  Expect(harness.Platform().Count<app::Commit>() == 2);
}

// jscpd:ignore-start (each case makes the same menu and submenu)
// Covers: file-tracking R29: a submenu item is sent in its menu's list, and
// its items follow as a list of their own named by the item's id.
void TestASubmenuItemIsSentWithAListOfItsOwn() {
  Harness harness;
  Menu &file = AddMenu(harness, "File");
  auto made = file.AddSubmenu("Open Recent");
  Expect(made.has_value());
  Submenu &recent = made->second.get();
  Expect(recent.AddItem("One").has_value());
  Expect(recent.AddSeparator().has_value());

  const auto sets = RunTwoTurns(harness);
  Expect(sets.size() == 1 && sets.at(0).count == 1);
  Expect(sets.at(0).items.size() == 1 && sets.at(0).items.at(0).submenu);
  Expect(sets.at(0).items.at(0).title == "Open Recent");
  const auto id = sets.at(0).items.at(0).item;
  const auto batches = SentOf<app::MenuItems>(harness.Platform());
  Expect(batches.size() == 2 && batches.at(1).list == id);
  Expect(batches.at(1).count == 2 && batches.at(1).items.size() == 2);
  Expect(batches.at(1).items.at(0).title == "One");
  Expect(batches.at(1).items.at(1).item == 0);
  const auto ends = SentOf<app::MenuItemsEnd>(harness.Platform());
  Expect(ends.size() == 2 && ends.at(0).list == 0 && ends.at(1).list == id);
}

// Covers: file-tracking R29: RemoveAt takes away an item, a separator or a
// submenu item with its list, the later entries move up, and a place with no
// entry gives `kOutOfRange` and changes nothing.
void TestRemovingAnEntryMovesTheLaterOnesUp() {
  Harness harness;
  Menu &file = AddMenu(harness, "File");
  MenuItem &first = AddItem(file, "First");
  Expect(file.AddSeparator().has_value());
  auto made = file.AddSubmenu("Recent");
  Expect(made.has_value());
  Expect(made->second.get().AddItem("One").has_value());
  MenuItem &last = AddItem(file, "Last");
  Expect(file.Size() == 4);

  Expect(file.RemoveAt(1).has_value());
  Expect(file.RemoveAt(1).has_value());
  Expect(Is(file.RemoveAt(2), Error::kOutOfRange));
  Expect(file.Size() == 2);
  Expect(last.SetTitle("Final").has_value());
  Expect(first.SetTitle("Start").has_value());

  const auto sets = RunTwoTurns(harness);
  Expect(sets.size() == 1 && sets.at(0).items.size() == 2);
  Expect(sets.at(0).items.at(0).title == "Start");
  Expect(sets.at(0).items.at(1).title == "Final");
  Expect(SentOf<app::MenuItems>(harness.Platform()).size() == 1);
}

// Covers: file-tracking R29: a submenu's RemoveAt and Size work as a menu's,
// and its list is sent again, whole, once changed.
void TestRemovingAnEntryOfASubmenuSendsItsListAgain() {
  Harness harness;
  Menu &file = AddMenu(harness, "File");
  auto made = file.AddSubmenu("Recent");
  Expect(made.has_value());
  Submenu &recent = made->second.get();
  Expect(recent.AddItem("One").has_value());
  Expect(recent.AddSeparator().has_value());
  MenuItem &two = recent.AddItem("Two")->get();
  Expect(recent.Size() == 3 && file.Size() == 1);

  Expect(recent.RemoveAt(1).has_value());
  Expect(Is(recent.RemoveAt(2), Error::kOutOfRange));
  Expect(recent.Size() == 2 && two.SetTitle("Second").has_value());

  Expect(harness.Run({Messages(), Messages()}) == 1);
  const auto batches = SentOf<app::MenuItems>(harness.Platform());
  Expect(batches.size() == 2 && batches.at(1).items.size() == 2);
  Expect(batches.at(1).items.at(1).title == "Second");
}

// Covers: file-tracking R29: a submenu item takes no shortcut.
void TestASubmenuItemTakesNoShortcut() {
  Harness harness;
  auto made = AddMenu(harness, "File").AddSubmenu("Recent");
  Expect(made.has_value());
  Expect(Is(made->first.get().SetShortcut("Super+K"), Error::kOutOfRange));
  Expect(made->first.get().SetShortcut("").has_value());
}
// jscpd:ignore-end

// Covers: desktop R50: a new session is sent the menus and `set-app` again.
void TestANewSessionIsSentTheMenusAndSetAppAgain() {
  Harness harness;
  Menu &menu = AddMenu(harness, "Menu");
  AddItem(menu, "Item", "Super+K");
  harness.App().OnSettings([] {});

  Expect(harness.Run({Messages(), Messages(app::Session{2})}) == 1);

  const auto sets = SentOf<app::SetMenu>(harness.Platform());
  Expect(sets.size() == 2);
  Expect(sets.at(1).title == "Menu" && sets.at(1).items.size() == 1);
  const auto settings = SentOf<app::SetApp>(harness.Platform());
  Expect(settings.size() == 2);
  Expect(settings.at(0).settings && settings.at(1).settings);
}

// Covers: desktop R49: `picked` calls the handler of its item, and an item
// that is not the app's calls none.
void TestAPickedItemCallsItsHandler() {
  Harness harness;
  Menu &menu = AddMenu(harness, "Menu");
  MenuItem &first = AddItem(menu, "First");
  MenuItem &second = AddItem(menu, "Second");
  int firsts = 0;
  int seconds = 0;
  first.OnPicked([&firsts] { ++firsts; });
  second.OnPicked([&seconds] { ++seconds; });

  // Items are numbered from 1 in the order they were added.
  Expect(harness.Run({Messages(app::Picked{1}, app::Picked{2}, app::Picked{1},
                               app::Picked{99})}) == 1);

  Expect(firsts == 2 && seconds == 1);
}

// Covers: desktop R49: a handler may remove its own menu.
void TestAHandlerMayRemoveItsOwnMenu() {
  Harness harness;
  Menu &menu = AddMenu(harness, "Menu");
  MenuItem &item = AddItem(menu, "Item");
  int picked = 0;
  item.OnPicked([&] {
    ++picked;
    menu.Remove();
  });

  Expect(harness.Run({Messages(app::Picked{1}, app::Picked{1})}) == 1);

  Expect(picked == 1);
}

// Covers: desktop R49: menus can be made before the application is connected,
// and are sent once it is.
void TestAnUnconnectedApplicationTakesMenus() {
  solibre::toolkit::Application application;
  auto menu = application.AddMenu("Menu");
  Expect(menu.has_value());
  Expect(menu->get().AddItem("Item").has_value());
  Expect(Is(application.AddMenu(""), Error::kMenuTitleInvalid));
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestMenusAreSentInTheNextTransactionWithTheirItems();
  TestACheckedItemIsSentCheckableAndReadBack();
  TestACallThatBreaksARuleGivesItsErrorAndSendsNothing();
  TestRemovingAMenuLeavesTheLaterMenusAndTheirObjectsValid();
  TestASubmenuItemIsSentWithAListOfItsOwn();
  TestRemovingAnEntryMovesTheLaterOnesUp();
  TestRemovingAnEntryOfASubmenuSendsItsListAgain();
  TestASubmenuItemTakesNoShortcut();
  TestANewSessionIsSentTheMenusAndSetAppAgain();
  TestAPickedItemCallsItsHandler();
  TestAHandlerMayRemoveItsOwnMenu();
  TestAnUnconnectedApplicationTakesMenus();
  return check_status();
}
