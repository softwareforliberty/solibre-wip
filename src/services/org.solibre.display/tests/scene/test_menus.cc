// Covers: desktop R22, R29, R49
// Covers: toolkit-parts R24, R26, R27
//
// An app's further menus: the shortcut syntax, display text, and each Limits
// rule at and past its edge.
#include "scene/menus.h"

#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "scene/rules.h"

// The numbers are the spec's limits.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace scene = solibre::display::scene;
using scene::AppMenus;
using scene::MenuItemSpec;
using scene::MenuSpec;
using scene::Rule;
using scene::Shortcut;
using solibre::testing::Expect;

// The bytes as text, for the bidi controls that a literal would show.
std::string Bytes(std::initializer_list<unsigned char> bytes) {
  return {bytes.begin(), bytes.end()};
}

// An enabled item with an id, a title and a shortcut.
MenuItemSpec Item(std::uint32_t id, std::string title = "Item",
                  std::string shortcut = "") {
  return {.item = id,
          .title = std::move(title),
          .enabled = true,
          .shortcut = std::move(shortcut)};
}

MenuItemSpec Separator() {
  return {.item = 0, .title = "", .enabled = true, .shortcut = ""};
}

// `count` enabled items, with ids from 1.
std::vector<MenuItemSpec> Items(std::uint32_t count) {
  std::vector<MenuItemSpec> items;
  for (std::uint32_t id = 1; id <= count; ++id) {
    items.push_back(Item(id));
  }
  return items;
}

MenuSpec Menu(std::string title, std::vector<MenuItemSpec> items) {
  return {.title = std::move(title), .items = std::move(items)};
}

// Whether the set of menus fails with that rule.
bool Fails(const AppMenus &menus, Rule rule) {
  const auto check = scene::CheckMenus(menus);
  return !check.has_value() && check.error() == rule;
}

// A set of one menu of that spec.
AppMenus Only(MenuSpec spec) {
  AppMenus menus;
  Expect(menus.Set(0, std::move(spec)));
  return menus;
}

bool Passes(const AppMenus &menus) {
  return scene::CheckMenus(menus).has_value();
}

void TestAShortcutIsSuperOrSuperShiftThenALetterOrDigit() {
  const auto plain = scene::ParseShortcut("Super+K");
  Expect(plain.has_value() && plain->key == 'K' && !plain->shift);
  const auto shifted = scene::ParseShortcut("Super+Shift+9");
  Expect(shifted.has_value() && shifted->key == '9' && shifted->shift);
  Expect(scene::ParseShortcut("Super+A").has_value());
  Expect(scene::ParseShortcut("Super+Z").has_value());
  Expect(scene::ParseShortcut("Super+0").has_value());
}

void TestAnyOtherShortcutIsInvalid() {
  for (const char *text :
       {"", "K", "Super", "Super+", "Super+k", "Super+KK", "Super+-", "Ctrl+K",
        "super+K", "Super+shift+K", "Super+Shift+", "Super+ K",
        "Super+Shift+Shift+K", "Super+Alt+K", "Super+K ", " Super+K"}) {
    const auto parsed = scene::ParseShortcut(text);
    Expect(!parsed.has_value() && parsed.error() == Rule::kShortcutInvalid);
  }
}

void TestSuperQAndSuperWAreRefused() {
  for (const char *text : {"Super+Q", "Super+W"}) {
    const auto parsed = scene::ParseShortcut(text);
    Expect(!parsed.has_value() && parsed.error() == Rule::kShortcutInvalid);
  }
  Expect(scene::ParseShortcut("Super+Shift+Q").has_value());
  Expect(scene::ParseShortcut("Super+Shift+W").has_value());
}

void TestDisplayTextIsValidUtf8WithNoControlOrBidiControl() {
  Expect(scene::IsDisplayText(""));
  Expect(scene::IsDisplayText("Open \xC3\xA9 \xE2\x80\xA6 \xF0\x9F\x99\x82"));
  Expect(!scene::IsDisplayText(std::string("a\0b", 3)));
  Expect(!scene::IsDisplayText("a\nb"));
  Expect(!scene::IsDisplayText("a\tb"));
  Expect(!scene::IsDisplayText("a\x7F"));
  // U+0080 and U+009F, the C1 controls, but not U+00A0.
  Expect(!scene::IsDisplayText("\xC2\x80"));
  Expect(!scene::IsDisplayText("\xC2\x9F"));
  Expect(scene::IsDisplayText("\xC2\xA0"));
  // U+202A to U+202E and U+2066 to U+2069 are refused, their neighbours not.
  Expect(scene::IsDisplayText("\xE2\x80\xA9"));
  Expect(!scene::IsDisplayText(Bytes({0xE2, 0x80, 0xAA})));
  Expect(!scene::IsDisplayText(Bytes({0xE2, 0x80, 0xAE})));
  Expect(scene::IsDisplayText("\xE2\x80\xAF"));
  Expect(scene::IsDisplayText("\xE2\x81\xA5"));
  Expect(!scene::IsDisplayText(Bytes({0xE2, 0x81, 0xA6})));
  Expect(!scene::IsDisplayText("\xE2\x81\xA9"));
  Expect(scene::IsDisplayText("\xE2\x81\xAA"));
}

void TestDisplayTextIsRefusedWhenItIsNotValidUtf8() {
  for (const char *text :
       {"\x80", "\xBF", "\xC2", "\xC0\x80", "\xC1\xBF", "\xE0\x80\x80",
        "\xED\xA0\x80", "\xF0\x80\x80\x80", "\xF4\x90\x80\x80",
        "\xF5\x80\x80\x80", "\xFF", "a\xE2\x80", "\xE2\x82"}) {
    Expect(!scene::IsDisplayText(text));
  }
  Expect(scene::IsDisplayText("\xF4\x8F\xBF\xBF"));
}

void TestAnAppHoldsAtMostEightMenusOf32ItemsEach() {
  AppMenus menus;
  for (std::size_t at = 0; at < 8; ++at) {
    Expect(menus.Set(at, Menu("Menu", {})));
  }
  Expect(Passes(menus));
  Expect(menus.Set(8, Menu("Menu", {})));
  Expect(Fails(menus, Rule::kTooManyMenus));

  // No count of items bounds a menu: memory alone does (file-tracking R42).
  std::vector<MenuItemSpec> items;
  for (std::uint32_t at = 1; at <= 1000; ++at) {
    items.push_back(Item(at));
  }
  Expect(Passes(Only(Menu("Menu", items))));
}

void TestAMenuOfOnlySeparatorsHasNoCountLimitEither() {
  const std::vector<MenuItemSpec> items(1000, Separator());
  Expect(Passes(Only(Menu("Menu", items))));
}

void TestATitleIs1To64BytesOfDisplayText() {
  Expect(Passes(Only(Menu(std::string(64, 'x'), {}))));
  Expect(Fails(Only(Menu(std::string(65, 'x'), {})), Rule::kMenuTitleInvalid));
  Expect(Fails(Only(Menu("", {})), Rule::kMenuTitleInvalid));
  Expect(Fails(Only(Menu("a\nb", {})), Rule::kMenuTitleInvalid));
  Expect(Fails(Only(Menu(Bytes({0xE2, 0x80, 0xAE}), {})),
               Rule::kMenuTitleInvalid));
  // 32 two-byte characters are 64 bytes, and 33 are past them.
  std::string wide;
  for (int at = 0; at < 32; ++at) {
    wide += "\xC3\xA9";
  }
  Expect(Passes(Only(Menu(wide, {}))));
  wide += "\xC3\xA9";
  Expect(Fails(Only(Menu(wide, {})), Rule::kMenuTitleInvalid));
}

void TestAnItemTitleIsAtMost64BytesOfDisplayTextAndASeparatorsIsEmpty() {
  Expect(Passes(Only(Menu("M", {Item(1, std::string(64, 'x'))}))));
  Expect(Passes(Only(Menu("M", {Item(1, "")}))));
  Expect(Fails(Only(Menu("M", {Item(1, std::string(65, 'x'))})),
               Rule::kMenuItemInvalid));
  Expect(Fails(Only(Menu("M", {Item(1, "a\x01")})), Rule::kMenuItemInvalid));
  Expect(Fails(Only(Menu("M", {Item(1, "\xC0\x80")})), Rule::kMenuItemInvalid));
  Expect(Passes(Only(Menu("M", {Separator()}))));
  Expect(
      Fails(Only(Menu("M", {Item(0, "Not empty")})), Rule::kMenuItemInvalid));
}

void TestAnItemIdIsAtMost2ToThe31MinusOne() {
  Expect(Passes(Only(Menu("M", {Item(2147483647)}))));
  Expect(Fails(Only(Menu("M", {Item(2147483648U)})), Rule::kMenuItemInvalid));
}

void TestItemIdsAreUniqueAcrossTheMenusAndSeparatorsAreExempt() {
  Expect(Fails(Only(Menu("M", {Item(1), Item(1)})), Rule::kMenuItemRepeated));
  AppMenus menus;
  Expect(menus.Set(0, Menu("A", {Item(1), Item(2)})));
  Expect(menus.Set(1, Menu("B", {Item(3), Item(2)})));
  Expect(Fails(menus, Rule::kMenuItemRepeated));
  Expect(Passes(
      Only(Menu("M", {Separator(), Item(1), Separator(), Separator()}))));
}

void TestShortcutsAreValidAndUniqueAcrossTheMenus() {
  Expect(Passes(
      Only(Menu("M", {Item(1, "A", "Super+K"), Item(2, "B", "Super+Shift+K"),
                      Item(3, "C", "")}))));
  Expect(Fails(Only(Menu("M", {Item(1, "A", "Super+k")})),
               Rule::kShortcutInvalid));
  Expect(Fails(Only(Menu("M", {Item(1, "A", "Super+Q")})),
               Rule::kShortcutInvalid));
  Expect(Fails(Only(Menu("M", {Item(1, "A", "Super+W")})),
               Rule::kShortcutInvalid));
  Expect(
      Fails(Only(Menu("M", {Item(1, "A", "Super+K"), Item(2, "B", "Super+K")})),
            Rule::kShortcutRepeated));
  AppMenus menus;
  Expect(menus.Set(0, Menu("A", {Item(1, "A", "Super+K")})));
  Expect(menus.Set(1, Menu("B", {Item(2, "B", "Super+K")})));
  Expect(Fails(menus, Rule::kShortcutRepeated));
}

// A submenu item with these items under it.
MenuItemSpec Submenu(std::uint32_t id, std::vector<MenuItemSpec> items) {
  MenuItemSpec item = Item(id, "Sub");
  item.is_submenu = true;
  item.submenu = std::move(items);
  return item;
}

void TestASubmenuHoldsItemsWhoseIdsAndShortcutsAreUniqueAcrossTheMenus() {
  Expect(Passes(Only(
      Menu("M", {Submenu(1, {Item(2), Item(3, "C", "Super+K")}), Item(4)}))));
  Expect(Fails(Only(Menu("M", {Submenu(1, {Item(2)}), Item(2)})),
               Rule::kMenuItemRepeated));
  Expect(
      Fails(Only(Menu("M", {Submenu(1, {Item(1)})})), Rule::kMenuItemRepeated));
  Expect(Fails(Only(Menu("M", {Item(1, "A", "Super+K"),
                               Submenu(2, {Item(3, "C", "Super+K")})})),
               Rule::kShortcutRepeated));
}

void TestASubmenuInASubmenuIsRefused() {
  Expect(Fails(Only(Menu("M", {Submenu(1, {Submenu(2, {Item(3)})})})),
               Rule::kMenuItemInvalid));
}

void TestASubmenuItemHasNoShortcutAndAPlainItemNoSubmenu() {
  MenuItemSpec keyed = Submenu(1, {Item(2)});
  keyed.shortcut = "Super+K";
  Expect(Fails(Only(Menu("M", {keyed})), Rule::kShortcutInvalid));
  MenuItemSpec plain = Item(1);
  plain.submenu = {Item(2)};
  Expect(Fails(Only(Menu("M", {plain})), Rule::kMenuItemInvalid));
}

void TestAPopUpHoldsNoSubmenu() {
  const auto check = scene::CheckPopUpItems({Item(1), Submenu(2, {Item(3)})});
  Expect(!check.has_value() && check.error() == Rule::kMenuItemInvalid);
}

// Covers: file-tracking R29, R36: a menu window holds submenu items of plain
// items, no shortcut on a submenu item, ids once across the menu.
void TestAMenuWindowHoldsSubmenusOfPlainItems() {
  const auto fails = [](const std::vector<MenuItemSpec> &items, Rule rule) {
    const auto check = scene::CheckMenuWindowItems(items);
    return !check.has_value() && check.error() == rule;
  };
  Expect(scene::CheckMenuWindowItems({Item(1), Submenu(2, {Item(3)})})
             .has_value());
  Expect(fails({}, Rule::kMenuHasNoItems));
  Expect(fails({Item(1), Submenu(2, {Item(1)})}, Rule::kMenuItemRepeated));
  Expect(fails({Submenu(2, {Submenu(3, {Item(4)})})}, Rule::kMenuItemInvalid));
  MenuItemSpec keyed = Submenu(2, {Item(3)});
  keyed.shortcut = "Super+K";
  Expect(fails({keyed}, Rule::kShortcutInvalid));
  MenuItemSpec untitled = Submenu(2, {Item(3)});
  untitled.title = "";
  Expect(fails({untitled}, Rule::kMenuItemInvalid));
}

void TestASetIsCheckedAsAWholeSoNoStagingOrderMatters() {
  // Menu 1 repeats menu 0's id however the two came to be set.
  AppMenus first;
  Expect(first.Set(0, Menu("A", {Item(1)})));
  Expect(first.Set(1, Menu("B", {Item(1)})));
  AppMenus second = first;
  Expect(second.Set(0, Menu("A", {Item(5)})));
  Expect(Fails(first, Rule::kMenuItemRepeated));
  Expect(Passes(second));
}

void TestSetReplacesOrAddsAtTheEndAndRefusesPastTheCount() {
  AppMenus menus;
  Expect(!menus.Set(1, Menu("B", {})));
  Expect(menus.Menus().empty());
  Expect(menus.Set(0, Menu("A", {})));
  Expect(menus.Set(1, Menu("B", {})));
  Expect(!menus.Set(3, Menu("D", {})));
  Expect(menus.Menus().size() == 2);
  Expect(menus.Set(0, Menu("A2", {})));
  Expect(menus.Menus().size() == 2 && menus.Menus().at(0).title == "A2");
  // Set checks no Limits rule: that is CheckMenus's.
  Expect(menus.Set(2, Menu("", {Item(1), Item(1)})));
}

void TestRemoveFromRemovesThatMenuAndEveryLaterOne() {
  AppMenus menus;
  for (std::size_t at = 0; at < 4; ++at) {
    Expect(menus.Set(at, Menu("M" + std::to_string(at), {})));
  }
  menus.RemoveFrom(2);
  Expect(menus.Menus().size() == 2);
  menus.RemoveFrom(5);
  Expect(menus.Menus().size() == 2);
  menus.RemoveFrom(0);
  Expect(menus.Menus().empty());
}

void TestSettingsIsAFlagKeptApartFromTheMenus() {
  AppMenus menus;
  Expect(!menus.Settings());
  menus.SetSettings(true);
  Expect(menus.Settings());
  menus.RemoveFrom(0);
  Expect(menus.Settings());
  menus.SetSettings(false);
  Expect(!menus.Settings());
}

void TestFindGivesAnItemEnabledOrNotAndNeverASeparator() {
  AppMenus menus;
  MenuItemSpec off = Item(2, "Off");
  off.enabled = false;
  Expect(menus.Set(0, Menu("A", {Item(1, "On"), off, Separator()})));
  const MenuItemSpec *const on = menus.Find(1);
  Expect(on != nullptr && on->title == "On");
  const MenuItemSpec *const disabled = menus.Find(2);
  Expect(disabled != nullptr && !disabled->enabled);
  Expect(menus.Find(0) == nullptr);
  Expect(menus.Find(3) == nullptr);
}

// Covers: file-tracking R29: a submenu's items are found and matched too.
void TestFindAndMatchLookIntoSubmenuItems() {
  AppMenus menus;
  MenuItemSpec recent = Item(1, "Recent");
  recent.is_submenu = true;
  recent.submenu = {Item(5, "One", "Super+K")};
  Expect(menus.Set(0, Menu("A", {recent})));
  const MenuItemSpec *const found = menus.Find(5);
  Expect(found != nullptr && found->title == "One");
  Expect(menus.Match(Shortcut{.key = 'K', .shift = false}) ==
         std::optional<std::uint32_t>(5));
}

void TestMatchGivesTheEnabledItemWithThatShortcutAndNoOther() {
  AppMenus menus;
  MenuItemSpec off = Item(3, "Off", "Super+L");
  off.enabled = false;
  Expect(menus.Set(
      0, Menu("A", {Item(1, "A", "Super+K"), Item(2, "B", "Super+Shift+K"), off,
                    Item(4, "No shortcut")})));
  Expect(menus.Match(Shortcut{.key = 'K', .shift = false}) ==
         std::optional<std::uint32_t>(1));
  Expect(menus.Match(Shortcut{.key = 'K', .shift = true}) ==
         std::optional<std::uint32_t>(2));
  Expect(!menus.Match(Shortcut{.key = 'L', .shift = false}).has_value());
  Expect(!menus.Match(Shortcut{.key = 'M', .shift = false}).has_value());
}

// Covers: toolkit-parts R26: a pop-up menu's items are 1 to 32, titles 1 to 64
// bytes of display text, shortcut texts at most 16 bytes of display text.
void TestAPopUpHoldsOneOrMoreItems() {
  Expect(scene::CheckPopUpItems({Item(1)}).has_value());
  Expect(scene::CheckPopUpItems(Items(1000)).has_value());
  const auto none = scene::CheckPopUpItems({});
  Expect(!none.has_value() && none.error() == Rule::kMenuHasNoItems);
}

void TestAPopUpItemsTitleIs1To64BytesOfDisplayTextAndASeparatorsIsEmpty() {
  Expect(scene::CheckPopUpItems({Item(1, std::string(64, 'a'))}).has_value());
  const auto empty = scene::CheckPopUpItems({Item(1, "")});
  Expect(!empty.has_value() && empty.error() == Rule::kMenuItemInvalid);
  const auto long_title =
      scene::CheckPopUpItems({Item(1, std::string(65, 'a'))});
  Expect(!long_title.has_value() &&
         long_title.error() == Rule::kMenuItemInvalid);
  const auto control = scene::CheckPopUpItems({Item(1, "a\tb")});
  Expect(!control.has_value() && control.error() == Rule::kMenuItemInvalid);
  const auto bidi =
      scene::CheckPopUpItems({Item(1, Bytes({0xE2, 0x80, 0xAE}))});
  Expect(!bidi.has_value() && bidi.error() == Rule::kMenuItemInvalid);
  // A separator is item 0 with no title; with one, it is invalid.
  Expect(scene::CheckPopUpItems(
             {Item(1),
              MenuItemSpec{
                  .item = 0, .title = "", .enabled = false, .shortcut = ""}})
             .has_value());
  const auto titled = scene::CheckPopUpItems({MenuItemSpec{
      .item = 0, .title = "x", .enabled = false, .shortcut = ""}});
  Expect(!titled.has_value() && titled.error() == Rule::kMenuItemInvalid);
  const auto high = scene::CheckPopUpItems({Item(2147483648U)});
  Expect(!high.has_value() && high.error() == Rule::kMenuItemInvalid);
  const auto repeated = scene::CheckPopUpItems({Item(4), Item(4)});
  Expect(!repeated.has_value() && repeated.error() == Rule::kMenuItemRepeated);
}

// A shortcut text of a pop-up binds no key (R26), so it is display text of at
// most 16 bytes and nothing more.
void TestAPopUpItemsShortcutTextIsAtMost16BytesOfDisplayText() {
  Expect(
      scene::CheckPopUpItems({Item(1, "Open", "Super+Shift+K")}).has_value());
  Expect(scene::CheckPopUpItems({Item(1, "Open", "Whatever")}).has_value());
  Expect(scene::CheckPopUpItems({Item(1, "Open", std::string(16, 'k'))})
             .has_value());
  const auto long_text =
      scene::CheckPopUpItems({Item(1, "Open", std::string(17, 'k'))});
  Expect(!long_text.has_value() && long_text.error() == Rule::kShortcutInvalid);
  const auto control = scene::CheckPopUpItems({Item(1, "Open", "a\nb")});
  Expect(!control.has_value() && control.error() == Rule::kShortcutInvalid);
  // The same shortcut text on two items is no rule: it binds nothing.
  Expect(scene::CheckPopUpItems({Item(1, "A", "x"), Item(2, "B", "x")})
             .has_value());
}

// Covers: toolkit-parts R24, ADR 0027: the look's sizes, and the largest
// pop-up's width, which the worker builds within.
void TestTheMenuLooksSizesGiveTheLargestPopUpWidth() {
  Expect(scene::kMenuItemHeight == 24);
  Expect(scene::kMenuSeparatorHeight == 9);
  Expect(scene::kMenuPadding == 4);
  Expect(scene::kMenuLeastWidth == 160);
  Expect(scene::kMenuMostWidth == 480);
}

// An item that is checkable and checked or not.
MenuItemSpec Checkable(std::uint32_t id, bool checked) {
  MenuItemSpec item = Item(id);
  item.checkable = true;
  item.checked = checked;
  return item;
}

// Covers: toolkit-polish R46, R50: a checked item that is not checkable is
// refused in a pop-up and in any other menu, a checkable one is not.
void TestACheckedItemMustBeCheckable() {
  MenuItemSpec checked = Item(1);
  checked.checked = true;
  const auto popped = scene::CheckPopUpItems({checked, Item(2)});
  Expect(!popped.has_value() && popped.error() == Rule::kCheckedNotCheckable);
  AppMenus menus;
  Expect(menus.Set(0, Menu("A", {Item(5), checked})));
  Expect(Fails(menus, Rule::kCheckedNotCheckable));
  AppMenus plain;
  Expect(plain.Set(
      0, Menu("A", {Item(5), Checkable(6, true), Checkable(7, false)})));
  Expect(Passes(plain));
  Expect(scene::CheckPopUpItems({Checkable(1, true), Item(2)}).has_value());
}

// Covers: toolkit-polish R48: a menu keeps the check gutter when any item is
// checkable, checked or not.
void TestAMenuHasTheGutterWhenAnyItemIsCheckable() {
  Expect(!scene::HasCheckGutter({Item(1), Item(2)}));
  Expect(!scene::HasCheckGutter({}));
  Expect(scene::HasCheckGutter({Item(1), Checkable(2, false)}));
  Expect(scene::HasCheckGutter({Checkable(1, true), Separator()}));
}

// Whether the batch fails with that rule.
bool BatchFails(const std::vector<MenuItemSpec> &batch, bool in_submenu,
                Rule rule) {
  const auto check = scene::CheckItemBatch(batch, in_submenu);
  return !check.has_value() && check.error() == rule;
}

// Covers: file-tracking R42: a batch is checked alone, item by item.
void TestABatchIsCheckedItemByItem() {
  Expect(scene::CheckItemBatch(Items(3), false).has_value());
  Expect(scene::CheckItemBatch(Items(0), false).has_value());
  Expect(
      BatchFails({Item(1), Item(2), Item(1)}, false, Rule::kMenuItemRepeated));
  Expect(
      BatchFails({Item(1), Item(0x80000000U)}, false, Rule::kMenuItemInvalid));
  Expect(BatchFails({Item(1, "A", "Super+Q")}, false, Rule::kShortcutInvalid));
  const std::vector<MenuItemSpec> good{Item(1, "A", "Super+Shift+K")};
  Expect(scene::CheckItemBatch(good, false).has_value());
}

// A submenu item with an id and a title.
MenuItemSpec SubmenuItem(std::uint32_t id, std::string shortcut = "") {
  MenuItemSpec item = Item(id, "More", std::move(shortcut));
  item.is_submenu = true;
  return item;
}

// Covers: file-tracking R42: a submenu item takes no shortcut, and a
// submenu's list holds no submenu item.
void TestABatchKeepsSubmenusFlat() {
  const std::vector<MenuItemSpec> plain{SubmenuItem(1)};
  Expect(scene::CheckItemBatch(plain, false).has_value());
  Expect(
      BatchFails({SubmenuItem(1, "Super+A")}, false, Rule::kShortcutInvalid));
  Expect(BatchFails({Item(1), SubmenuItem(2)}, true, Rule::kMenuItemInvalid));
  Expect(scene::CheckItemBatch(Items(2), true).has_value());
}

// Covers: file-tracking R42: a menu's head is checked as it begins.
void TestAMenuHeadIsOneOfEightWithATitle() {
  Expect(scene::CheckMenuHead(0, "File").has_value());
  Expect(scene::CheckMenuHead(7, "File").has_value());
  const auto too_many = scene::CheckMenuHead(8, "File");
  Expect(!too_many.has_value() && too_many.error() == Rule::kTooManyMenus);
  const auto empty = scene::CheckMenuHead(0, "");
  Expect(!empty.has_value() && empty.error() == Rule::kMenuTitleInvalid);
  const auto long_title = scene::CheckMenuHead(0, std::string(65, 'a'));
  Expect(!long_title.has_value() &&
         long_title.error() == Rule::kMenuTitleInvalid);
}

// Covers: toolkit-showcase R25: the look's check column is 16 units.
void TestTheCheckColumnIs16Units() { Expect(scene::kMenuCheckColumn == 16); }

void TestEveryMenuRuleHasAProblemText() {
  for (const Rule rule : {Rule::kTooManyMenus, Rule::kMenuTitleInvalid,
                          Rule::kMenuItemInvalid, Rule::kMenuItemRepeated,
                          Rule::kShortcutInvalid, Rule::kShortcutRepeated,
                          Rule::kMenuHasNoItems, Rule::kCheckedNotCheckable}) {
    Expect(!scene::Describe(rule).empty());
  }
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestASubmenuHoldsItemsWhoseIdsAndShortcutsAreUniqueAcrossTheMenus();
  TestASubmenuInASubmenuIsRefused();
  TestASubmenuItemHasNoShortcutAndAPlainItemNoSubmenu();
  TestAPopUpHoldsNoSubmenu();
  TestAMenuWindowHoldsSubmenusOfPlainItems();
  TestAShortcutIsSuperOrSuperShiftThenALetterOrDigit();
  TestAnyOtherShortcutIsInvalid();
  TestSuperQAndSuperWAreRefused();
  TestDisplayTextIsValidUtf8WithNoControlOrBidiControl();
  TestDisplayTextIsRefusedWhenItIsNotValidUtf8();
  TestAnAppHoldsAtMostEightMenusOf32ItemsEach();
  TestAMenuOfOnlySeparatorsHasNoCountLimitEither();
  TestATitleIs1To64BytesOfDisplayText();
  TestAnItemTitleIsAtMost64BytesOfDisplayTextAndASeparatorsIsEmpty();
  TestAnItemIdIsAtMost2ToThe31MinusOne();
  TestItemIdsAreUniqueAcrossTheMenusAndSeparatorsAreExempt();
  TestShortcutsAreValidAndUniqueAcrossTheMenus();
  TestASetIsCheckedAsAWholeSoNoStagingOrderMatters();
  TestSetReplacesOrAddsAtTheEndAndRefusesPastTheCount();
  TestRemoveFromRemovesThatMenuAndEveryLaterOne();
  TestSettingsIsAFlagKeptApartFromTheMenus();
  TestFindGivesAnItemEnabledOrNotAndNeverASeparator();
  TestFindAndMatchLookIntoSubmenuItems();
  TestMatchGivesTheEnabledItemWithThatShortcutAndNoOther();
  TestAPopUpHoldsOneOrMoreItems();
  TestAPopUpItemsTitleIs1To64BytesOfDisplayTextAndASeparatorsIsEmpty();
  TestAPopUpItemsShortcutTextIsAtMost16BytesOfDisplayText();
  TestTheMenuLooksSizesGiveTheLargestPopUpWidth();
  TestACheckedItemMustBeCheckable();
  TestAMenuHasTheGutterWhenAnyItemIsCheckable();
  TestABatchIsCheckedItemByItem();
  TestABatchKeepsSubmenusFlat();
  TestAMenuHeadIsOneOfEightWithATitle();
  TestTheCheckColumnIs16Units();
  TestEveryMenuRuleHasAProblemText();
  return check_status();
}
