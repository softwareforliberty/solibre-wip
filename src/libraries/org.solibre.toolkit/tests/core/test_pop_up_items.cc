// Covers: toolkit-parts R24, R26
//
// What a pop-up menu holds: items each with a title, a shortcut text and
// whether it is enabled, or a separator, any number of them; the ids the worker
// answers with, and the item each answer names.
// jscpd:ignore-start (each file names the headers it uses, as the include check
// asks)
#include "core/pop_up_items.h"

#include <cstddef>
#include <optional>
#include <string>

#include <solibre/toolkit/error.h>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../support.h"
// jscpd:ignore-end

// The numbers are the ranges of R26 and item ids.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

// jscpd:ignore-start (each test file names the names it uses)
using solibre::testing::Expect;
using solibre::toolkit::Error;
using solibre::toolkit::detail::PopUpItems;
// jscpd:ignore-end

void TestItemsGetIdsFromOneAndSeparatorsGetNone() {
  PopUpItems items;
  Expect(items.AddItem("First", "Super+F").has_value());
  Expect(items.AddSeparator().has_value());
  Expect(items.AddItem("Third", "").has_value());
  Expect(items.SetEnabled(2, false).has_value());

  const auto wire = items.Wire();

  Expect(wire.has_value() && wire->size() == 3);
  Expect(wire->at(0).item == 1 && wire->at(0).title == "First");
  Expect(wire->at(0).shortcut == "Super+F" && wire->at(0).enabled);
  Expect(wire->at(1).item == 0 && wire->at(1).title.empty());
  Expect(wire->at(2).item == 3 && !wire->at(2).enabled);
}

void TestAnAnswerNamesTheItemItIsTheIdOf() {
  PopUpItems items;
  Expect(items.AddItem("First", "").has_value());
  Expect(items.AddSeparator().has_value());
  Expect(items.AddItem("Third", "").has_value());

  Expect(items.IndexOf(1) == std::optional<std::size_t>(0));
  Expect(items.IndexOf(3) == std::optional<std::size_t>(2));
  // None, a separator's place and an id past the items name nothing.
  Expect(!items.IndexOf(0).has_value());
  Expect(!items.IndexOf(2).has_value());
  Expect(!items.IndexOf(4).has_value());
}

void TestNoItemsAreRefusedWhenSent() {
  const PopUpItems items;
  Expect(items.Wire().error() == Error::kOutOfRange);
  Expect(items.Size() == 0);
}

void TestTheTitleAndShortcutRangesGiveOutOfRange() {
  PopUpItems items;
  Expect(items.AddItem("", "").error() == Error::kOutOfRange);
  Expect(items.AddItem(std::string(65, 'a'), "").error() == Error::kOutOfRange);
  Expect(items.AddItem("Title", std::string(17, 'a')).error() ==
         Error::kOutOfRange);
  Expect(items.AddItem("\xff", "").error() == Error::kOutOfRange);
  Expect(items.AddItem(std::string(64, 'a'), std::string(16, 'b')).has_value());
  Expect(items.Size() == 1);
}

void TestNoCountOfItemsBoundsTheList() {
  PopUpItems items;
  for (int count = 0; count < 100; ++count) {
    Expect(items.AddItem("Item", "").has_value());
  }
  Expect(items.AddSeparator().has_value());
  Expect(items.Size() == 101);
  Expect(items.Wire().has_value() && items.Wire()->size() == 101);
}

void TestEnablingAnItemThatIsNotThereOrIsASeparatorIsRefused() {
  PopUpItems items;
  Expect(items.AddSeparator().has_value());
  Expect(items.SetEnabled(0, false).error() == Error::kOutOfRange);
  Expect(items.SetEnabled(1, false).error() == Error::kOutOfRange);
}

// Covers: toolkit-polish R47: the first SetChecked, true or false, makes the
// item checkable; an item never set is not.
void TestSettingTheMarkMakesTheItemCheckable() {
  PopUpItems items;
  Expect(items.AddItem("First", "").has_value());
  Expect(items.AddItem("Second", "").has_value());
  Expect(items.SetChecked(0, false).has_value());
  Expect(items.SetChecked(1, true).has_value());

  const auto wire = items.Wire();

  Expect(wire.has_value() && wire->size() == 2);
  Expect(wire->at(0).checkable && !wire->at(0).checked);
  Expect(wire->at(1).checkable && wire->at(1).checked);
}

// Covers: toolkit-polish R47
void TestAnItemNeverSetIsNotCheckable() {
  PopUpItems items;
  Expect(items.AddItem("First", "").has_value());

  const auto wire = items.Wire();

  Expect(wire.has_value() && !wire->at(0).checkable);
}

// Covers: file-tracking R42: an entry the port has no room for gives
// kNoMemory and changes nothing.
void TestAnEntryWithoutMemoryGivesNoMemoryAndChangesNothing() {
  solibre::toolkit::testing::SwitchedMemory memory;
  PopUpItems items(memory);
  Expect(items.AddItem("First", "").has_value());
  memory.Fail(true);
  Expect(items.AddItem("Second", "").error() == Error::kNoMemory);
  Expect(items.AddSeparator().error() == Error::kNoMemory);
  Expect(items.Size() == 1);
  memory.Fail(false);
  Expect(items.AddItem("Second", "").has_value());
  Expect(items.Size() == 2);
}

// Covers: file-tracking R42: each entry holds room from the port until the
// items go.
void TestEachEntryHoldsRoomFromThePortUntilTheItemsGo() {
  solibre::toolkit::testing::SwitchedMemory memory;
  {
    PopUpItems items(memory);
    Expect(memory.Held() == 0);
    Expect(items.AddItem("First", "").has_value());
    const std::size_t one = memory.Held();
    Expect(one > 0);
    Expect(items.AddSeparator().has_value());
    Expect(memory.Held() > one);
  }
  Expect(memory.Held() == 0);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestAnEntryWithoutMemoryGivesNoMemoryAndChangesNothing();
  TestEachEntryHoldsRoomFromThePortUntilTheItemsGo();
  TestSettingTheMarkMakesTheItemCheckable();
  TestAnItemNeverSetIsNotCheckable();
  TestItemsGetIdsFromOneAndSeparatorsGetNone();
  TestAnAnswerNamesTheItemItIsTheIdOf();
  TestNoItemsAreRefusedWhenSent();
  TestTheTitleAndShortcutRangesGiveOutOfRange();
  TestNoCountOfItemsBoundsTheList();
  TestEnablingAnItemThatIsNotThereOrIsASeparatorIsRefused();
  return check_status();
}
