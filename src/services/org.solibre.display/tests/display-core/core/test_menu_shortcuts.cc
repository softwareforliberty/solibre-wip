// Covers: file-tracking R42
//
// The shortcuts the core keeps of the focused app's menus.
#include "core/menu_shortcuts.h"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "scene/menus.h"

#include "../../../../../../tests/support/check.h"
#include "../../../../../../tests/support/cxx/expect.h"

namespace {

using solibre::display::MenuShortcuts;
using solibre::display::scene::MenuItemSpec;
using solibre::display::scene::Shortcut;
using solibre::testing::Expect;

MenuItemSpec Item(std::uint32_t id, const std::string &shortcut,
                  bool enabled = true) {
  MenuItemSpec item;
  item.item = id;
  item.title = "Item";
  item.shortcut = shortcut;
  item.enabled = enabled;
  return item;
}

std::optional<std::uint32_t> Id(std::uint32_t id) { return id; }

void TestATableEndedMatchesItsItemsShortcuts() {
  MenuShortcuts shortcuts;
  shortcuts.Begin();
  shortcuts.Add({Item(1, "Super+K"), Item(2, "Super+Shift+K"), Item(3, "")});
  shortcuts.End();
  Expect(shortcuts.Match(Shortcut{.key = 'K', .shift = false}) == Id(1));
  Expect(shortcuts.Match(Shortcut{.key = 'K', .shift = true}) == Id(2));
  Expect(!shortcuts.Match(Shortcut{.key = 'L', .shift = false}).has_value());
}

void TestADisabledItemsShortcutIsLeftOut() {
  MenuShortcuts shortcuts;
  shortcuts.Begin();
  shortcuts.Add({Item(1, "Super+K", false)});
  shortcuts.End();
  Expect(!shortcuts.Match(Shortcut{.key = 'K', .shift = false}).has_value());
}

// A set cut short, begun and not ended, leaves the table as it was.
void TestASetCutShortLeavesTheOldTable() {
  MenuShortcuts shortcuts;
  shortcuts.Begin();
  shortcuts.Add({Item(1, "Super+K")});
  shortcuts.End();
  shortcuts.Begin();
  shortcuts.Add({Item(2, "Super+L")});
  Expect(shortcuts.Match(Shortcut{.key = 'K', .shift = false}) == Id(1));
  Expect(!shortcuts.Match(Shortcut{.key = 'L', .shift = false}).has_value());
  shortcuts.Begin();
  shortcuts.Add({Item(3, "Super+M")});
  shortcuts.End();
  Expect(!shortcuts.Match(Shortcut{.key = 'K', .shift = false}).has_value());
  Expect(shortcuts.Match(Shortcut{.key = 'M', .shift = false}) == Id(3));
}

// The first item with a shortcut keeps it, in any batch, so the table holds
// at most the 70 keys however many items there are.
void TestTheFirstItemWithAShortcutKeepsIt() {
  MenuShortcuts shortcuts;
  shortcuts.Begin();
  shortcuts.Add({Item(1, "Super+K"), Item(2, "Super+K"), Item(3, "Super+Q")});
  shortcuts.Add({Item(4, "Super+K"), Item(5, "Super+L")});
  shortcuts.End();
  Expect(shortcuts.Match(Shortcut{.key = 'K', .shift = false}) == Id(1));
  Expect(shortcuts.Match(Shortcut{.key = 'L', .shift = false}) == Id(5));
  Expect(!shortcuts.Match(Shortcut{.key = 'Q', .shift = false}).has_value());
}

// The items of a submenu have their shortcuts too (file-tracking R29).
void TestASubmenuItemsShortcutIsKept() {
  MenuItemSpec parent = Item(1, "");
  parent.is_submenu = true;
  parent.submenu = {Item(2, "Super+K"), Item(3, "Super+L", false)};
  MenuShortcuts shortcuts;
  shortcuts.Begin();
  shortcuts.Add({parent});
  shortcuts.End();
  Expect(shortcuts.Match(Shortcut{.key = 'K', .shift = false}) == Id(2));
  Expect(!shortcuts.Match(Shortcut{.key = 'L', .shift = false}).has_value());
}

}  // namespace

int main() {
  TestASubmenuItemsShortcutIsKept();
  TestATableEndedMatchesItsItemsShortcuts();
  TestADisabledItemsShortcutIsLeftOut();
  TestASetCutShortLeavesTheOldTable();
  TestTheFirstItemWithAShortcutKeepsIt();
  return check_status();
}
