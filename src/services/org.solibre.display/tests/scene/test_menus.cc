// Covers: desktop R22, R29, R49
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
  return {id, std::move(title), true, std::move(shortcut)};
}

MenuItemSpec Separator() { return {0, "", true, ""}; }

MenuSpec Menu(std::string title, std::vector<MenuItemSpec> items) {
  return {std::move(title), std::move(items)};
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

  std::vector<MenuItemSpec> items;
  for (std::uint32_t at = 1; at <= 32; ++at) {
    items.push_back(Item(at));
  }
  Expect(Passes(Only(Menu("Menu", items))));
  items.push_back(Item(33));
  Expect(Fails(Only(Menu("Menu", items)), Rule::kTooManyMenuItems));
}

void TestSeparatorsCountAsItems() {
  std::vector<MenuItemSpec> items(32, Separator());
  Expect(Passes(Only(Menu("Menu", items))));
  items.push_back(Separator());
  Expect(Fails(Only(Menu("Menu", items)), Rule::kTooManyMenuItems));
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

void TestMatchGivesTheEnabledItemWithThatShortcutAndNoOther() {
  AppMenus menus;
  MenuItemSpec off = Item(3, "Off", "Super+L");
  off.enabled = false;
  Expect(menus.Set(
      0, Menu("A", {Item(1, "A", "Super+K"), Item(2, "B", "Super+Shift+K"), off,
                    Item(4, "No shortcut")})));
  Expect(menus.Match(Shortcut{'K', false}) == std::optional<std::uint32_t>(1));
  Expect(menus.Match(Shortcut{'K', true}) == std::optional<std::uint32_t>(2));
  Expect(!menus.Match(Shortcut{'L', false}).has_value());
  Expect(!menus.Match(Shortcut{'M', false}).has_value());
}

void TestEveryMenuRuleHasAProblemText() {
  for (const Rule rule :
       {Rule::kTooManyMenus, Rule::kMenuTitleInvalid, Rule::kTooManyMenuItems,
        Rule::kMenuItemInvalid, Rule::kMenuItemRepeated, Rule::kShortcutInvalid,
        Rule::kShortcutRepeated}) {
    Expect(!scene::Describe(rule).empty());
  }
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestAShortcutIsSuperOrSuperShiftThenALetterOrDigit();
  TestAnyOtherShortcutIsInvalid();
  TestSuperQAndSuperWAreRefused();
  TestDisplayTextIsValidUtf8WithNoControlOrBidiControl();
  TestDisplayTextIsRefusedWhenItIsNotValidUtf8();
  TestAnAppHoldsAtMostEightMenusOf32ItemsEach();
  TestSeparatorsCountAsItems();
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
  TestMatchGivesTheEnabledItemWithThatShortcutAndNoOther();
  TestEveryMenuRuleHasAProblemText();
  return check_status();
}
