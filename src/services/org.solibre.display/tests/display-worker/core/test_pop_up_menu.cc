// Covers: toolkit-parts R24, R25, R28, R27
//
// A pop-up menu the worker builds from items: its messages are accepted by the
// scene's rules and make one button per item that has one and a separator per
// separator, a press on an enabled item's button picks that item, anything
// else picks none, Escape closes it, and no menu is made from items the rules
// refuse. A menu is never wider than 480 units: its titles, then its
// shortcuts, end in an ellipsis when they are cut.
#include "core/pop_up_menu.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "../../../../../../tests/support/check.h"
#include "../../../../../../tests/support/cxx/expect.h"
#include "core/scene_tree.h"
#include "protocol/app.h"
#include "scene/menus.h"

// The ids and sizes are the cases' own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace app = solibre::display::protocol::app;
namespace scene = solibre::display::scene;
using solibre::display::NodeId;
using solibre::display::PopUpMenu;
using solibre::display::SceneTrees;
using solibre::testing::Expect;

using Items = std::vector<scene::MenuItemSpec>;

// The ids of the nodes of a kind the messages add, in order.
std::vector<NodeId> Added(const std::vector<app::FromApp> &messages,
                          app::NodeKind kind) {
  std::vector<NodeId> found;
  for (const app::FromApp &message : messages) {
    if (const auto *add = std::get_if<app::NodeAdd>(&message);
        add != nullptr && add->kind == kind) {
      found.push_back(add->node);
    }
  }
  return found;
}

Items SomeItems() {
  return {
      {.item = 7, .title = "Copy", .enabled = true, .shortcut = "Super+C"},
      {.item = 0, .title = "", .enabled = true, .shortcut = ""},
      {.item = 8, .title = "Paste", .enabled = false, .shortcut = "Super+V"},
      {.item = 9, .title = "Delete", .enabled = true, .shortcut = ""}};
}

PopUpMenu Menu() {
  auto made = PopUpMenu::Make(SomeItems());
  Expect(made.has_value());
  return *made;
}

// Creates the window 1 in `trees`, which a menu's messages build into.
void CreateTheWindow(SceneTrees &trees) {
  const app::CreateWindow create{.window = 1,
                                 .title = "menu",
                                 .width = 200,
                                 .height = 120,
                                 .min_width = 64,
                                 .min_height = 64,
                                 .resizable = false,
                                 .kind = app::WindowKind::kNormal,
                                 .x = 0,
                                 .y = 0,
                                 .anchor = -1};
  Expect(trees.Apply(create).has_value());
}

// Covers: toolkit-parts R24
void TestTheMessagesAreAcceptedAndMakeTheMenusNodes() {
  SceneTrees trees(1);
  CreateTheWindow(trees);
  const std::vector<app::FromApp> messages = Menu().Build(1);
  for (const app::FromApp &message : messages) {
    Expect(trees.Apply(message).has_value());
  }
  static_cast<void>(trees.Commit());
  const auto *window = trees.Committed(1);
  Expect(window != nullptr);
  // Window, column; Copy: button, row, 2 labels; separator: 2; Paste: button,
  // row, 2 labels; Delete: button, row, 1 label.
  Expect(window != nullptr && window->tree.Size() == 2 + 4 + 2 + 4 + 3);
  Expect(Added(messages, app::NodeKind::kButton).size() == 3);
}

// Covers: toolkit-parts R25
void TestAPressOnAnEnabledItemsButtonPicksItAndNothingElseDoes() {
  PopUpMenu menu = Menu();
  const auto buttons = Added(menu.Build(1), app::NodeKind::kButton);
  Expect(buttons.size() == 3);
  Expect(menu.Press(buttons.at(0)) == 7U);
  Expect(!menu.Press(buttons.at(1)).has_value());  // Paste is disabled.
  Expect(menu.Press(buttons.at(2)) == 9U);
  Expect(!menu.Press(0).has_value());
  Expect(!menu.Press(1).has_value());
}

// Covers: toolkit-parts R25
void TestEscapeClosesAndNoOtherKeyDoes() {
  Expect(PopUpMenu::Closes(0xff1b));
  Expect(!PopUpMenu::Closes(0xff0d));
}

// Covers: toolkit-parts R24, R26: the rules of an app's pop-up are checked
// before a menu is made.
void TestNoMenuIsMadeFromItemsTheRulesRefuse() {
  Expect(!PopUpMenu::Make({}).has_value());
  Items repeated = SomeItems();
  repeated.at(3).item = 7;
  Expect(!PopUpMenu::Make(repeated).has_value());
  Items too_long = SomeItems();
  too_long.at(0).title = std::string(65, 'a');
  Expect(!PopUpMenu::Make(too_long).has_value());
  Expect(PopUpMenu::Make(SomeItems()).has_value());
}

// Covers: toolkit-parts R24: the root is at most 480 units wide and its
// texts end in an ellipsis where they are cut, the title first.
void TestTheLargestMenuIsWithinTheBoundsAndItsTextsAreCutWithAnEllipsis() {
  // The most items a pop-up holds, each with the longest title (R26).
  constexpr std::uint32_t kMostItems = 32;
  constexpr std::size_t kLongestTitle = 64;
  Items items;
  for (std::uint32_t i = 1; i <= kMostItems; ++i) {
    items.push_back({.item = i,
                     .title = std::string(kLongestTitle, 'W'),
                     .enabled = true,
                     .shortcut = "Super+Shift+W"});
  }
  auto made = PopUpMenu::Make(items);
  Expect(made.has_value());
  const auto messages = made->Build(1);
  std::optional<app::SetBox> root;
  std::size_t texts = 0;
  for (const app::FromApp &message : messages) {
    if (const auto *box = std::get_if<app::SetBox>(&message);
        box != nullptr && box->node == 1) {
      root = *box;
    }
    if (const auto *text = std::get_if<app::SetText>(&message)) {
      ++texts;
      Expect(text->overflow == app::Overflow::kEllipsis);
      Expect(text->wrap == app::TextWrap::kNone);
      Expect(text->item.min_width == 0);
    }
  }
  Expect(root.has_value());
  Expect(root.has_value() && root->item.max_width == scene::kMenuMostWidth);
  Expect(texts == 64);
}

// Covers: toolkit-parts R28: a separator is a 1-unit line in `menu.separator`
// that the worker draws.
void TestASeparatorIsAOneUnitLineOfTheSeparatorColor() {
  const auto messages = Menu().Build(1);
  std::size_t lines = 0;
  for (const app::FromApp &message : messages) {
    if (const auto *box = std::get_if<app::SetBox>(&message);
        box != nullptr && box->container.fill == "menu.separator") {
      ++lines;
      Expect(box->item.height == 1);
    }
  }
  Expect(lines == 1);
}

// The texts a menu's messages set, in order, with the widths of their items.
std::vector<app::SetText> TextsOf(const std::vector<app::FromApp> &messages) {
  std::vector<app::SetText> texts;
  for (const app::FromApp &message : messages) {
    if (const auto *text = std::get_if<app::SetText>(&message)) {
      texts.push_back(*text);
    }
  }
  return texts;
}

// Covers: toolkit-showcase R25: a menu with a checked item has a 16-unit
// column before every title, holding a check mark for a checked item and
// nothing for the others.
void TestACheckedItemMakesACheckColumnBeforeEveryTitle() {
  Items items = SomeItems();
  items.at(0).checkable = true;
  items.at(0).checked = true;
  auto made = PopUpMenu::Make(items);
  Expect(made.has_value());
  const auto texts = TextsOf(made->Build(1));
  // Per item, its mark, title and, with one, shortcut: Copy 3, Paste 3,
  // Delete 2.
  Expect(texts.size() == 8);
  std::size_t marks = 0;
  std::size_t checks = 0;
  for (const app::SetText &text : texts) {
    if (text.item.max_width == scene::kMenuCheckColumn) {
      ++marks;
      Expect(text.item.width == scene::kMenuCheckColumn);
      Expect(text.item.shrink == 0);
      checks += text.text == "\xE2\x9C\x93" ? 1 : 0;
      Expect(text.text.empty() || text.text == "\xE2\x9C\x93");
    }
  }
  Expect(marks == 3);
  Expect(checks == 1);
}

// Covers: toolkit-polish R48: a checkable item reserves the gutter on every
// item even when nothing is checked.
void TestACheckableItemReservesTheGutterUnchecked() {
  Items items = SomeItems();
  items.at(2).checkable = true;
  auto made = PopUpMenu::Make(items);
  Expect(made.has_value());
  std::size_t marks = 0;
  for (const app::SetText &text : TextsOf(made->Build(1))) {
    marks += text.item.max_width == scene::kMenuCheckColumn ? 1 : 0;
  }
  Expect(marks == 3);
}

// Covers: toolkit-polish R50: a checkable item's button has the role
// menu-item-checkbox, the others menu-item.
void TestACheckableItemsButtonHasTheCheckboxRole() {
  Items items = SomeItems();
  items.at(2).checkable = true;
  auto made = PopUpMenu::Make(items);
  Expect(made.has_value());
  std::size_t boxes = 0;
  for (const app::FromApp &message : made->Build(1)) {
    if (const auto *button = std::get_if<app::SetButton>(&message)) {
      boxes += button->item.role == "menu-item-checkbox" ? 1 : 0;
    }
  }
  Expect(boxes == 1);
}

// The button nodes of the checkable items, in order, and of the others.
struct ButtonNodes {
  std::vector<std::uint32_t> checkable;
  std::vector<std::uint32_t> plain;
};

ButtonNodes ButtonsOf(const std::vector<app::FromApp> &messages) {
  ButtonNodes nodes;
  for (const app::FromApp &message : messages) {
    if (const auto *button = std::get_if<app::SetButton>(&message)) {
      (button->item.role == "menu-item-checkbox" ? nodes.checkable
                                                 : nodes.plain)
          .push_back(button->node);
    }
  }
  return nodes;
}

// Covers: toolkit-polish R50: a checkable item's button node holds its checked
// or unchecked state, a plain item's holds none, and a rebuilt menu with the
// marks swapped holds the swapped states.
void TestACheckableItemsNodeHoldsItsCheckedState() {
  Items items = SomeItems();
  items.at(0).checkable = true;
  items.at(0).checked = true;
  items.at(3).checkable = true;
  auto made = PopUpMenu::Make(items);
  Expect(made.has_value());
  const ButtonNodes first = ButtonsOf(made->Build(1));
  Expect(first.checkable.size() == 2 && !first.plain.empty());
  Expect(made->CheckedState(first.checkable.at(0)) == std::optional(true));
  Expect(made->CheckedState(first.checkable.at(1)) == std::optional(false));
  Expect(!made->CheckedState(first.plain.at(0)).has_value());

  items.at(0).checked = false;
  items.at(3).checked = true;
  auto swapped = PopUpMenu::Make(items);
  Expect(swapped.has_value());
  const ButtonNodes second = ButtonsOf(swapped->Build(1));
  Expect(second.checkable.size() == 2);
  Expect(swapped->CheckedState(second.checkable.at(0)) == std::optional(false));
  Expect(swapped->CheckedState(second.checkable.at(1)) == std::optional(true));
}

// Covers: toolkit-showcase R25: a menu with no checked item has no column.
void TestAMenuWithNoCheckedItemHasNoCheckColumn() {
  Expect(TextsOf(Menu().Build(1)).size() == 5);
}

// Covers: toolkit-showcase R25: a checked item's menu is accepted by the
// scene's rules, its marks included.
void TestACheckedMenusMessagesAreAcceptedByTheRules() {
  Items items = SomeItems();
  items.at(2).checkable = true;
  items.at(2).checked = true;
  auto made = PopUpMenu::Make(items);
  Expect(made.has_value());
  SceneTrees trees(1);
  CreateTheWindow(trees);
  for (const app::FromApp &message : made->Build(1)) {
    Expect(trees.Apply(message).has_value());
  }
}

// Covers: toolkit-showcase R25: the items an app sends keep their check.
void TestTheWireItemsKeepTheirCheck() {
  const std::vector<app::MenuItem> items{{.item = 7,
                                          .title = "Copy",
                                          .enabled = true,
                                          .shortcut = "",
                                          .checkable = true,
                                          .checked = true},
                                         {.item = 8,
                                          .title = "Paste",
                                          .enabled = true,
                                          .shortcut = "",
                                          .checkable = true,
                                          .checked = false}};
  auto made = PopUpMenu::FromWire(items);
  Expect(made.has_value());
  std::size_t checks = 0;
  for (const app::SetText &text : TextsOf(made->Build(1))) {
    checks += text.text == "\xE2\x9C\x93" ? 1 : 0;
  }
  Expect(checks == 1);
}

// Covers: file-tracking R43: 30 items of 24 units, titled "Item 0" on.
Items ManyItems() {
  Items items;
  for (std::uint32_t i = 0; i < 30; ++i) {
    items.push_back({.item = i + 1,
                     .title = "Item " + std::to_string(i),
                     .enabled = true,
                     .shortcut = ""});
  }
  return items;
}

// Covers: file-tracking R43: the room is 8 for the padding, 24 for the arrow
// row below and 9 items of 24.
void TestATallMenuBuildsOnlyTheItemsItsRoomShows() {
  auto made = PopUpMenu::Make(ManyItems());
  made->Fit(8 + 24 + (9 * 24));
  Expect(Added(made->Build(1), app::NodeKind::kButton).size() == 9);
}

// The titles the messages set, in order.
std::vector<std::string> TitlesOf(const std::vector<app::FromApp> &messages) {
  std::vector<std::string> titles;
  for (const app::SetText &text : TextsOf(messages)) {
    titles.push_back(text.text);
  }
  return titles;
}

constexpr const char *kDown = "\xE2\x96\xBC";

// Covers: file-tracking R43: the shown room is 8 + 24 + 9 * 24, and the `▼`
// row stands under the items while items lie below.
void TestATallMenuHasAnArrowRowWhereItemsLieBeyond() {
  auto made = PopUpMenu::Make(ManyItems());
  made->Fit(8 + 24 + (9 * 24));
  const auto titles = TitlesOf(made->Build(1));
  Expect(titles.size() == 10);
  Expect(titles.front() == "Item 0");
  Expect(titles.back() == kDown);
}

// Covers: file-tracking R43: the arrow is `menu.text`, centered in a row as
// high as an item, which is a box and no button.
void TestAnArrowIsCenteredInMenuTextInARowAsHighAsAnItem() {
  auto made = PopUpMenu::Make(ManyItems());
  made->Fit(8 + 24 + (9 * 24));
  const auto messages = made->Build(1);
  std::size_t arrows = 0;
  for (const app::SetText &text : TextsOf(messages)) {
    if (text.text == kDown) {
      ++arrows;
      Expect(text.colour == "menu.text");
    }
  }
  Expect(arrows == 1);
  std::size_t rows = 0;
  for (const app::FromApp &message : messages) {
    const auto *box = std::get_if<app::SetBox>(&message);
    if (box != nullptr && box->justify == app::Justify::kCentre &&
        box->align == app::Align::kCentre) {
      ++rows;
      Expect(box->item.height == 24);
    }
  }
  Expect(rows == 1);
  Expect(Added(messages, app::NodeKind::kButton).size() == 9);
}

constexpr const char *kUp = "\xE2\x96\xB2";

// Covers: file-tracking R43: a scroll moves the shown items, the `▲` row
// shows above them, and the menu is to be built again.
void TestAScrollShowsLaterItemsUnderAnArrowRowAbove() {
  auto made = PopUpMenu::Make(ManyItems());
  made->Fit(8 + 24 + (9 * 24));
  static_cast<void>(made->Build(1));
  Expect(!made->Stale());
  made->Scroll(48);
  Expect(made->Stale());
  const auto titles = TitlesOf(made->Build(1));
  Expect(!made->Stale());
  Expect(titles.size() == 10);
  Expect(titles.front() == kUp);
  Expect(titles.at(1) == "Item 2");
  Expect(titles.back() == kDown);
}

// Covers: file-tracking R43: a menu built again takes its last column out and
// numbers its new nodes after every node it made before.
void TestBuildingAgainReplacesTheColumnWithNewNodes() {
  auto made = PopUpMenu::Make(ManyItems());
  made->Fit(8 + 24 + (9 * 24));
  const auto first = made->Build(1);
  made->Scroll(48);
  const auto again = made->Build(1);
  const auto *removal = std::get_if<app::NodeRemove>(again.data());
  Expect(removal != nullptr);
  Expect(removal != nullptr && removal->node == 1);
  NodeId last = 0;
  for (const NodeId node : Added(first, app::NodeKind::kText)) {
    last = std::max(last, node);
  }
  for (const NodeId node : Added(again, app::NodeKind::kBox)) {
    Expect(node > last);
  }
}

// Covers: file-tracking R43, R36: a submenu's top is level with its item's top
// as shown, below the 5 of border and padding and the `▲` row once the menu
// is scrolled; an item scrolled out of view has none.
void TestAScrolledMenuGivesTheTopOfAnItemAsShown() {
  auto made = PopUpMenu::Make(ManyItems());
  made->Fit(8 + 24 + (9 * 24));
  static_cast<void>(made->Build(1));
  Expect(made->TopOf(1) == 5.0);
  made->Scroll(48);
  static_cast<void>(made->Build(1));
  Expect(!made->TopOf(1).has_value() && !made->TopOf(2).has_value());
  Expect(made->TopOf(3) == 5.0 + 24);
  Expect(made->TopOf(4) == 5.0 + 24 + 24);
}

// Covers: file-tracking R43: the room is 248 high, so the `▼` row, the last 24
// units inside the 4 of padding and the 1 of border, is from 219 to 243.
void TestRestingOnAnArrowRowStepsTheItemsEvery50Milliseconds() {
  constexpr std::int64_t kMs = 1000;
  auto made = PopUpMenu::Make(ManyItems());
  made->Fit(248);
  static_cast<void>(made->Build(1));
  made->Rest(100, 1000 * kMs);
  Expect(!made->NextDeadline().has_value());
  made->Rest(230, 2000 * kMs);
  Expect(made->NextDeadline() == 2050 * kMs);
  Expect(made->Step(2050 * kMs));
  Expect(made->Stale());
  made->Rest(100, 2060 * kMs);
  Expect(!made->NextDeadline().has_value());
}

// Covers: file-tracking R43: a menu that scrolls is as tall as its room, and
// one that fits is as tall as its items.
void TestAScrollingMenuIsAsTallAsItsRoom() {
  const auto heights = [](PopUpMenu &menu) {
    std::vector<int> found;
    for (const app::FromApp &message : menu.Build(1)) {
      if (const auto *box = std::get_if<app::SetBox>(&message);
          box != nullptr && box->item.height > 0) {
        found.push_back(box->item.height);
      }
    }
    return found;
  };
  auto tall = PopUpMenu::Make(ManyItems());
  tall->Fit(248);
  const auto tall_heights = heights(*tall);
  Expect(std::ranges::count(tall_heights, 248) == 1);
  auto small = Menu();
  small.Fit(248);
  Expect(std::ranges::count(heights(small), 248) == 0);
}

Items WithASubmenu() {
  Items items = SomeItems();
  scene::MenuItemSpec recent{
      .item = 10, .title = "Open Recent", .enabled = true, .shortcut = ""};
  recent.is_submenu = true;
  recent.submenu = {
      {.item = 11, .title = "One", .enabled = true, .shortcut = ""},
      {.item = 12, .title = "Two", .enabled = true, .shortcut = ""}};
  items.push_back(recent);
  return items;
}

// As `WithASubmenu`, and a disabled submenu item, 13, after it.
Items WithADisabledSubmenuToo() {
  Items items = WithASubmenu();
  scene::MenuItemSpec off{
      .item = 13, .title = "Off", .enabled = false, .shortcut = ""};
  off.is_submenu = true;
  off.submenu = {
      {.item = 14, .title = "Never", .enabled = true, .shortcut = ""}};
  items.push_back(off);
  return items;
}

// Covers: file-tracking R36: a submenu item is drawn as an item, its title at
// the left and `›` at the right in its shortcut's place and color, with no
// shortcut.
void TestASubmenuItemDrawsAnArrowInItsShortcutsPlace() {
  auto made = PopUpMenu::MakeMenuWindow(WithASubmenu());
  Expect(made.has_value());
  const auto texts = TextsOf(made->Build(1));
  // Copy 2, Paste 2, Delete 1, Open Recent 2.
  Expect(texts.size() == 7);
  Expect(texts.at(5).text == "Open Recent");
  Expect(texts.at(6).text == "\xE2\x80\xBA");
  Expect(texts.at(6).colour == "menu.shortcut");
}

// Covers: file-tracking R36: an enabled submenu item's button opens its
// submenu and picks nothing; a disabled one does neither.
void TestASubmenuItemsButtonOpensItsSubmenuAndPicksNothing() {
  auto made = PopUpMenu::MakeMenuWindow(WithADisabledSubmenuToo());
  Expect(made.has_value());
  const auto buttons = Added(made->Build(1), app::NodeKind::kButton);
  Expect(buttons.size() == 5);
  Expect(!made->OpensSubmenu(buttons.at(0)).has_value());
  Expect(made->OpensSubmenu(buttons.at(3)) == 10U);
  Expect(!made->Press(buttons.at(3)).has_value());
  Expect(!made->OpensSubmenu(buttons.at(4)).has_value());
  Expect(!made->Press(buttons.at(4)).has_value());
}

// Covers: file-tracking R36
void TestASubmenuItemHoldsItsItems() {
  auto made = PopUpMenu::MakeMenuWindow(WithASubmenu());
  Expect(made.has_value());
  const auto items = made->SubmenuOf(10).value_or(Items{});
  Expect(items.size() == 2);
  Expect(items.at(1).title == "Two");
  Expect(!made->SubmenuOf(7).has_value());
  Expect(!made->SubmenuOf(99).has_value());
}

// Covers: file-tracking R36: the submenu's top is level with its item's top,
// which lies below the border, the padding and the items before it.
void TestAnItemsTopIsBelowTheBorderThePaddingAndTheItemsBeforeIt() {
  auto made = PopUpMenu::MakeMenuWindow(WithASubmenu());
  Expect(made.has_value());
  static_cast<void>(made->Build(1));
  // Copy 24, a separator 9, Paste 24 and Delete 24 come first.
  Expect(made->TopOf(7) == 5.0);
  Expect(made->TopOf(8) == 5.0 + 24 + 9);
  Expect(made->TopOf(10) == 5.0 + 24 + 9 + 24 + 24);
  Expect(!made->TopOf(99).has_value());
}

// Covers: file-tracking R36: the row under the pointer, by the menu's own
// geometry: an item, a separator (item 0), or none on the padding and past the
// items; only an enabled submenu item opens a submenu.
void TestTheRowAtAHeightIsAnItemASeparatorOrNone() {
  auto made = PopUpMenu::MakeMenuWindow(WithADisabledSubmenuToo());
  Expect(made.has_value());
  static_cast<void>(made->Build(1));
  Expect(made->RowAt(10) == PopUpMenu::Row{.item = 7, .opens_submenu = false});
  Expect(made->RowAt(30) == PopUpMenu::Row{.item = 0, .opens_submenu = false});
  Expect(made->RowAt(100) == PopUpMenu::Row{.item = 10, .opens_submenu = true});
  Expect(made->RowAt(120) ==
         PopUpMenu::Row{.item = 13, .opens_submenu = false});
  Expect(!made->RowAt(2).has_value());
  Expect(!made->RowAt(200).has_value());
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestTheRowAtAHeightIsAnItemASeparatorOrNone();
  TestASubmenuItemHoldsItsItems();
  TestAnItemsTopIsBelowTheBorderThePaddingAndTheItemsBeforeIt();
  TestASubmenuItemsButtonOpensItsSubmenuAndPicksNothing();
  TestASubmenuItemDrawsAnArrowInItsShortcutsPlace();
  TestATallMenuBuildsOnlyTheItemsItsRoomShows();
  TestATallMenuHasAnArrowRowWhereItemsLieBeyond();
  TestAnArrowIsCenteredInMenuTextInARowAsHighAsAnItem();
  TestAScrolledMenuGivesTheTopOfAnItemAsShown();
  TestAScrollShowsLaterItemsUnderAnArrowRowAbove();
  TestBuildingAgainReplacesTheColumnWithNewNodes();
  TestRestingOnAnArrowRowStepsTheItemsEvery50Milliseconds();
  TestAScrollingMenuIsAsTallAsItsRoom();
  TestTheWireItemsKeepTheirCheck();
  TestACheckedItemMakesACheckColumnBeforeEveryTitle();
  TestACheckableItemReservesTheGutterUnchecked();
  TestACheckableItemsButtonHasTheCheckboxRole();
  TestACheckableItemsNodeHoldsItsCheckedState();
  TestAMenuWithNoCheckedItemHasNoCheckColumn();
  TestACheckedMenusMessagesAreAcceptedByTheRules();
  TestTheMessagesAreAcceptedAndMakeTheMenusNodes();
  TestAPressOnAnEnabledItemsButtonPicksItAndNothingElseDoes();
  TestEscapeClosesAndNoOtherKeyDoes();
  TestNoMenuIsMadeFromItemsTheRulesRefuse();
  TestTheLargestMenuIsWithinTheBoundsAndItsTextsAreCutWithAnEllipsis();
  TestASeparatorIsAOneUnitLineOfTheSeparatorColor();
  return check_status();
}
