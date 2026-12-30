// Covers: desktop R27, R49, R50
//
// An app's further menus as the toolkit holds them: each call checked on the
// state it would make, `Menu::Remove` alone, and what the worker is not yet
// told as `set-menu`, `remove-menu` and `set-app` messages.
#include "core/menu_model.h"

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <expected>
#include <string>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../menu_lists.h"
#include "../support.h"
#include "core/ports.h"
#include "protocol/app.h"
#include "solibre/toolkit/error.h"

// The bytes the program has asked of the heap through `new`, which the
// work-proportional test below reads: the program's own replacement of
// `new` and `delete`, over `malloc`.
namespace {
// NOLINTNEXTLINE(readability-identifier-naming,cppcoreguidelines-avoid-non-const-global-variables)
std::size_t g_requested_bytes = 0;
}  // namespace

// The library's own declarations name the parameters with reserved names,
// which no program may use, hence the inconsistent names.
// NOLINTBEGIN(cppcoreguidelines-no-malloc,cppcoreguidelines-owning-memory,misc-new-delete-overloads,readability-inconsistent-declaration-parameter-name)
void *operator new(std::size_t bytes) {
  g_requested_bytes += bytes;
  // `new` of no bytes still gives a block of its own.
  void *block = std::malloc(bytes == 0 ? 1 : bytes);
  if (block == nullptr) {
    std::abort();
  }
  return block;
}
void operator delete(void *block) noexcept { std::free(block); }
void operator delete(void *block, std::size_t /*bytes*/) noexcept {
  std::free(block);
}
// NOLINTEND(cppcoreguidelines-no-malloc,cppcoreguidelines-owning-memory,misc-new-delete-overloads,readability-inconsistent-declaration-parameter-name)

// The numbers are the menu Limits and arbitrary values in them.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace app = solibre::display::protocol::app;
using solibre::testing::Expect;
using solibre::toolkit::Error;
using solibre::toolkit::detail::MenuModel;
using solibre::toolkit::detail::Outbound;
using solibre::toolkit::testing::As;
using solibre::toolkit::testing::CountOf;
using solibre::toolkit::testing::GatheredMenus;
using solibre::toolkit::testing::Is;

// One menu with the title, and its key.
std::uint32_t Menu(MenuModel &model, const std::string &title) {
  const auto key = model.AddMenu(title);
  Expect(key.has_value());
  return key.value_or(0);
}

// An item of the menu, and its id.
std::uint32_t Item(MenuModel &model, std::uint32_t menu,
                   const std::string &title, const std::string &shortcut = "") {
  const auto id = model.AddItem(menu, title, shortcut);
  Expect(id.has_value());
  return id.value_or(0);
}

bool Refused(const std::expected<void, Error> &result, Error error) {
  return !result.has_value() && result.error() == error;
}

bool Refused(const std::expected<std::uint32_t, Error> &result, Error error) {
  return !result.has_value() && result.error() == error;
}

// Covers: desktop R49: a menu is sent once, whole, at the flush.
void TestAMenuIsSentOnceWithItsItemsAtTheFlush() {
  MenuModel model;
  const auto file = Menu(model, "File");
  const auto open = Item(model, file, "Open", "Super+O");
  Expect(model.AddSeparator(file).has_value());
  Expect(model.SetItemEnabled(open, false).has_value());

  const std::vector<Outbound> sent = model.Flush();

  Expect(sent.size() == 3 && Is<app::SetMenu>(sent.at(0)));
  const auto &set = As<app::SetMenu>(sent.at(0));
  Expect(set.menu == 0 && set.title == "File");
  Expect(set.count == 2);
  Expect(Is<app::MenuItems>(sent.at(1)));
  const auto &batch = As<app::MenuItems>(sent.at(1));
  Expect(batch.kind == 0 && batch.target == 0 && batch.list == 0);
  Expect(batch.count == 2 && batch.items.size() == 2);
  Expect(batch.items.at(0).item == open && batch.items.at(0).title == "Open");
  Expect(!batch.items.at(0).enabled && batch.items.at(0).shortcut == "Super+O");
  Expect(batch.items.at(1).item == 0);
  Expect(Is<app::MenuItemsEnd>(sent.at(2)));
  Expect(As<app::MenuItemsEnd>(sent.at(2)).target == 0);
  Expect(model.Flush().empty());
}

// Covers: toolkit-polish R46: the first SetChecked, true or false, makes an
// item checkable, and what it sets is what is sent.
void TestTheFirstCheckMakesAnItemCheckableAndIsSent() {
  MenuModel model;
  const auto view = Menu(model, "View");
  const auto bars = Item(model, view, "Bars");
  const auto plain = Item(model, view, "Plain");
  Expect(model.SetItemChecked(bars, true).has_value());

  const std::vector<Outbound> sent = model.Flush();
  const auto set = GatheredMenus(sent).at(0);

  Expect(set.items.at(0).checkable && set.items.at(0).checked);
  Expect(!set.items.at(1).checkable && !set.items.at(1).checked);
  Expect(model.IsItemChecked(bars) && !model.IsItemChecked(plain));
}

// Covers: toolkit-polish R46: a false first call also makes the item
// checkable, and unchecking sends the menu again.
void TestAnItemCheckedFalseIsCheckableAndUncheckingSendsAgain() {
  MenuModel model;
  const auto view = Menu(model, "View");
  const auto bars = Item(model, view, "Bars");
  Expect(model.SetItemChecked(bars, false).has_value());
  const std::vector<Outbound> sent = model.Flush();
  Expect(GatheredMenus(sent).at(0).items.at(0).checkable);
  Expect(!GatheredMenus(sent).at(0).items.at(0).checked);

  Expect(model.SetItemChecked(bars, true).has_value());
  Expect(model.SetItemChecked(bars, false).has_value());
  const std::vector<Outbound> resent = model.Flush();
  Expect(CountOf<app::SetMenu>(resent) == 1 && Is<app::SetMenu>(resent.at(0)));
  Expect(!model.IsItemChecked(bars));
}

// Covers: desktop R49: only the menus changed are sent again, at their
// places.
void TestOnlyAChangedMenuIsSentAgain() {
  MenuModel model;
  const auto first = Menu(model, "One");
  const auto second = Menu(model, "Two");
  const auto item = Item(model, second, "Item");
  static_cast<void>(model.Flush());

  Expect(model.SetItemTitle(item, "Renamed").has_value());
  const std::vector<Outbound> sent = model.Flush();

  Expect(GatheredMenus(sent).size() == 1);
  Expect(GatheredMenus(sent).at(0).menu == 1);
  Expect(GatheredMenus(sent).at(0).items.at(0).title == "Renamed");
  Expect(model.SetMenuTitle(first, "First").has_value());
  Expect(model.SetItemShortcut(item, "Super+Shift+K").has_value());
  Expect(CountOf<app::SetMenu>(model.Flush()) == 2);
}

// Covers: desktop R49: a call that would break a rule changes nothing and
// gives the rule's error.
void TestACallThatBreaksAMenuRuleGivesItsErrorAndChangesNothing() {
  MenuModel model;
  Expect(Refused(model.AddMenu(""), Error::kMenuTitleInvalid));
  Expect(
      Refused(model.AddMenu(std::string(65, 'x')), Error::kMenuTitleInvalid));
  Expect(Refused(model.AddMenu("bad\ntitle"), Error::kMenuTitleInvalid));
  const auto menu = Menu(model, "Menu");
  const auto item = Item(model, menu, "Item", "Super+K");
  static_cast<void>(model.Flush());

  Expect(Refused(model.SetMenuTitle(menu, ""), Error::kMenuTitleInvalid));
  Expect(Refused(model.AddItem(menu, std::string(65, 'x'), ""),
                 Error::kMenuItemInvalid));
  Expect(Refused(model.AddItem(menu, "Other", "Super+Q"),
                 Error::kShortcutInvalid));
  Expect(Refused(model.AddItem(menu, "Other", "Super+W"),
                 Error::kShortcutInvalid));
  Expect(
      Refused(model.AddItem(menu, "Other", "Ctrl+K"), Error::kShortcutInvalid));
  Expect(Refused(model.AddItem(menu, "Other", "Super+K"),
                 Error::kShortcutRepeated));
  Expect(Refused(model.SetItemTitle(item, std::string(65, 'x')),
                 Error::kMenuItemInvalid));
  Expect(Refused(model.SetItemShortcut(item, "Super+Space"),
                 Error::kShortcutInvalid));
  Expect(Refused(model.SetItemShortcut(item + 100, "Super+J"),
                 Error::kMenuItemInvalid));
  Expect(
      Refused(model.AddItem(menu + 100, "Other", ""), Error::kMenuItemInvalid));

  // Nothing changed, so nothing is sent, and a replay holds what there was.
  Expect(model.Flush().empty());
  const std::vector<Outbound> replay = model.Replay();
  Expect(GatheredMenus(replay).size() == 1);
  Expect(GatheredMenus(replay).at(0).items.size() == 1);
  Expect(GatheredMenus(replay).at(0).items.at(0).title == "Item");
}

// Covers: desktop R49, file-tracking R42: at most 8 menus, and no count of
// items.
void TestTheCountOfMenusIsLimitedButNotOfItems() {
  MenuModel model;
  std::uint32_t last = 0;
  for (int each = 0; each < 8; ++each) {
    last = Menu(model, "Menu " + std::to_string(each));
  }
  Expect(Refused(model.AddMenu("Ninth"), Error::kTooManyMenus));
  for (int each = 0; each < 31; ++each) {
    static_cast<void>(Item(model, last, "Item " + std::to_string(each)));
  }
  Expect(model.AddSeparator(last).has_value());
  // No count of items bounds a menu: a list of 70 goes in three batches.
  for (int each = 0; each < 38; ++each) {
    static_cast<void>(Item(model, last, "More " + std::to_string(each)));
  }
  const std::vector<Outbound> sent = model.Flush();
  Expect(CountOf<app::SetMenu>(sent) == 8);
  Expect(CountOf<app::MenuItems>(sent) == 3);
  Expect(GatheredMenus(sent).back().items.size() == 70);
}

// Covers: file-tracking R42: an entry the port can't give room for gives
// kNoMemory and changes nothing; the same call succeeds once it can.
void TestAnEntryWithoutMemoryGivesNoMemoryAndChangesNothing() {
  solibre::toolkit::testing::SwitchedMemory memory;
  MenuModel model(memory);
  const std::uint32_t menu = Menu(model, "File");
  static_cast<void>(Item(model, menu, "New"));
  static_cast<void>(model.Flush());
  memory.Fail(true);
  Expect(Refused(model.AddItem(menu, "Open", ""), Error::kNoMemory));
  Expect(Refused(model.AddSeparator(menu), Error::kNoMemory));
  Expect(Refused(model.AddSubmenu(menu, "Recent"), Error::kNoMemory));
  Expect(Refused(model.SetItemTitle(1, "Newer"), Error::kNoMemory));
  Expect(model.Flush().empty());
  memory.Fail(false);
  Expect(model.AddItem(menu, "Open", "").has_value());
  Expect(GatheredMenus(model.Flush()).back().items.size() == 2);
}

// Covers: file-tracking R42: the port is asked for each entry's room, which
// goes back when the entry does; taking an entry away needs none.
void TestEachEntryHoldsRoomFromThePortUntilItGoes() {
  solibre::toolkit::testing::SwitchedMemory memory;
  {
    MenuModel model(memory);
    Expect(memory.Held() == 0);
    const std::uint32_t menu = Menu(model, "File");
    const std::size_t menu_only = memory.Held();
    Expect(menu_only > 0);
    static_cast<void>(Item(model, menu, "New"));
    Expect(memory.Held() > menu_only);
    memory.Fail(true);
    Expect(model.RemoveAt(menu, 0).has_value());
    memory.Fail(false);
    Expect(memory.Held() == menu_only);
    static_cast<void>(Item(model, menu, "Open"));
    model.RemoveMenu(menu);
    Expect(memory.Held() == 0);
    static_cast<void>(Menu(model, "Edit"));
  }
  Expect(memory.Held() == 0);
}

// Covers: file-tracking R42: a menu of 10,000 entries is built in the work its
// size asks, not its square: the bytes asked of the heap for it stay a few
// times the menu's own size (a copy of the menu on each add would ask for
// some 50 million entries' worth, thousands of times that).
void TestAMenuOfTenThousandEntriesIsBuiltInWorkProportionalToItsSize() {
  MenuModel model;
  const std::uint32_t menu = Menu(model, "Big");
  const std::size_t before = g_requested_bytes;
  for (int each = 0; each < 10000; ++each) {
    Expect(model.AddItem(menu, "Item " + std::to_string(each), "").has_value());
  }
  const std::size_t asked = g_requested_bytes - before;
  Expect(asked <= std::size_t{64} * 1024 * 1024);
  Expect(GatheredMenus(model.Flush()).back().items.size() == 10000);
}

// Covers: desktop R49: an item's shortcut may move to another item once the
// first has let it go.
void TestAShortcutIsFreedByItsItemLettingItGo() {
  MenuModel model;
  const auto menu = Menu(model, "Menu");
  const auto first = Item(model, menu, "First", "Super+K");
  const auto second = Item(model, menu, "Second");

  Expect(Refused(model.SetItemShortcut(second, "Super+K"),
                 Error::kShortcutRepeated));
  Expect(model.SetItemShortcut(first, "").has_value());
  Expect(model.SetItemShortcut(second, "Super+K").has_value());
}

// Covers: desktop R49 (S24): removing a menu takes that menu alone; the later
// menus move up a place, sent again there, and their items stay valid.
void TestRemovingAMenuTakesThatMenuAloneAndTheLaterOnesMoveUp() {
  MenuModel model;
  const auto first = Menu(model, "First");
  const auto second = Menu(model, "Second");
  const auto third = Menu(model, "Third");
  static_cast<void>(Item(model, second, "Gone"));
  const auto kept = Item(model, third, "Kept");
  static_cast<void>(model.Flush());

  model.RemoveMenu(second);
  const std::vector<Outbound> sent = model.Flush();

  Expect(CountOf<app::SetMenu>(sent) == 1);
  Expect(Is<app::RemoveMenu>(sent.at(0)));
  Expect(As<app::RemoveMenu>(sent.at(0)).menu == 1);
  Expect(Is<app::SetMenu>(sent.at(1)));
  Expect(As<app::SetMenu>(sent.at(1)).menu == 1);
  Expect(As<app::SetMenu>(sent.at(1)).title == "Third");
  // The later menu and its item are still the app's, at the new place.
  Expect(model.SetItemTitle(kept, "Still").has_value());
  Expect(model.AddItem(third, "More", "").has_value());
  const std::vector<Outbound> later = model.Flush();
  Expect(CountOf<app::SetMenu>(later) == 1 &&
         As<app::SetMenu>(later.at(0)).menu == 1);
  Expect(model.SetMenuTitle(first, "Same").has_value());
  // The gone menu is not found any more.
  Expect(Refused(model.SetMenuTitle(second, "Gone"), Error::kMenuTitleInvalid));
  model.RemoveMenu(second);
  Expect(CountOf<app::RemoveMenu>(model.Flush()) == 0);
}

// Covers: desktop R49: the last menu removed is a `remove-menu` alone, and a
// menu the worker never heard of is removed without a word.
void TestRemovingTheLastMenuSendsOneRemoveAndAnUnsentOneNothing() {
  MenuModel model;
  const auto first = Menu(model, "First");
  static_cast<void>(model.Flush());
  const auto second = Menu(model, "Second");

  model.RemoveMenu(second);
  Expect(model.Flush().empty());

  model.RemoveMenu(first);
  const std::vector<Outbound> sent = model.Flush();
  Expect(sent.size() == 1 && Is<app::RemoveMenu>(sent.at(0)));
  Expect(As<app::RemoveMenu>(sent.at(0)).menu == 0);
}

// Covers: desktop R49: a menu added after a removal in the same flush goes
// after the removal.
void TestAMenuAddedAfterARemovalIsSentAfterIt() {
  MenuModel model;
  static_cast<void>(Menu(model, "One"));
  const auto two = Menu(model, "Two");
  static_cast<void>(model.Flush());

  model.RemoveMenu(two);
  static_cast<void>(Menu(model, "Three"));
  const std::vector<Outbound> sent = model.Flush();

  Expect(CountOf<app::SetMenu>(sent) == 1);
  Expect(Is<app::RemoveMenu>(sent.at(0)) && Is<app::SetMenu>(sent.at(1)));
  Expect(As<app::SetMenu>(sent.at(1)).menu == 1);
  Expect(As<app::SetMenu>(sent.at(1)).title == "Three");
}

// Covers: desktop R49: a handler runs for its item, and may replace itself.
void TestPickingAnItemRunsItsHandler() {
  MenuModel model;
  const auto menu = Menu(model, "Menu");
  const auto item = Item(model, menu, "Item");
  const auto other = Item(model, menu, "Other");
  int picked = 0;
  int others = 0;
  model.SetHandler(item, [&] { ++picked; });
  model.SetHandler(other, [&] { ++others; });

  model.Picked(item);
  model.Picked(item);
  model.Picked(item + 100);
  model.Picked(0);

  Expect(picked == 2 && others == 0);
  model.SetHandler(item, [&] {
    ++picked;
    model.SetHandler(item, nullptr);
  });
  model.Picked(item);
  model.Picked(item);
  Expect(picked == 3);
  // A handler for an item that isn't there is never run.
  model.SetHandler(item + 100, [&] { ++others; });
  model.Picked(item + 100);
  Expect(others == 0);
}

// Covers: desktop R48, R50: whether the app handles Settings is sent once
// when it changes, and again with a replay only while it is true.
void TestTheSettingsFlagIsSentOnceWhenItChangesAndReplayedWhileTrue() {
  MenuModel model;
  model.SetSettings(false);
  Expect(model.Flush().empty());

  model.SetSettings(true);
  model.SetSettings(true);
  const std::vector<Outbound> sent = model.Flush();
  Expect(sent.size() == 1 && As<app::SetApp>(sent.at(0)).settings);
  Expect(model.Flush().empty());

  const std::vector<Outbound> replay = model.Replay();
  Expect(replay.size() == 1 && As<app::SetApp>(replay.at(0)).settings);
  Expect(model.Flush().empty());

  model.SetSettings(false);
  const std::vector<Outbound> off = model.Flush();
  Expect(off.size() == 1 && !As<app::SetApp>(off.at(0)).settings);
  Expect(model.Replay().empty());
}

// Covers: desktop R50: a worker that knows nothing is sent every menu at its
// place, then `set-app`, and what was waiting is not sent again.
void TestAReplayHoldsEveryMenuAtItsPlaceAndUsesUpWhatWasWaiting() {
  MenuModel model;
  const auto first = Menu(model, "First");
  const auto second = Menu(model, "Second");
  static_cast<void>(Item(model, first, "A"));
  static_cast<void>(Item(model, second, "B"));
  model.SetSettings(true);
  static_cast<void>(model.Flush());
  model.RemoveMenu(first);

  const std::vector<Outbound> replay = model.Replay();

  Expect(replay.size() == 4);
  Expect(As<app::SetMenu>(replay.at(0)).menu == 0);
  Expect(As<app::SetMenu>(replay.at(0)).title == "Second");
  Expect(Is<app::SetApp>(replay.at(3)));
  Expect(model.Flush().empty());
  // A new menu goes after the replayed ones.
  static_cast<void>(Menu(model, "Third"));
  Expect(As<app::SetMenu>(model.Flush().at(0)).menu == 1);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestAMenuIsSentOnceWithItsItemsAtTheFlush();
  TestTheFirstCheckMakesAnItemCheckableAndIsSent();
  TestOnlyAChangedMenuIsSentAgain();
  TestAnItemCheckedFalseIsCheckableAndUncheckingSendsAgain();
  TestACallThatBreaksAMenuRuleGivesItsErrorAndChangesNothing();
  TestTheCountOfMenusIsLimitedButNotOfItems();
  TestAnEntryWithoutMemoryGivesNoMemoryAndChangesNothing();
  TestEachEntryHoldsRoomFromThePortUntilItGoes();
  TestAMenuOfTenThousandEntriesIsBuiltInWorkProportionalToItsSize();
  TestAShortcutIsFreedByItsItemLettingItGo();
  TestRemovingAMenuTakesThatMenuAloneAndTheLaterOnesMoveUp();
  TestRemovingTheLastMenuSendsOneRemoveAndAnUnsentOneNothing();
  TestAMenuAddedAfterARemovalIsSentAfterIt();
  TestPickingAnItemRunsItsHandler();
  TestTheSettingsFlagIsSentOnceWhenItChangesAndReplayedWhileTrue();
  TestAReplayHoldsEveryMenuAtItsPlaceAndUsesUpWhatWasWaiting();
  return check_status();
}
