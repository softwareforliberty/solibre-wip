// Covers: file-tracking R42
//
// One list of menu entries as the worker gathers it from an app's batches:
// whole at its end, a problem when the batches or the end are not of the list,
// and dropped, keeping nothing, when the memory is short.
#include "core/menu_list.h"

#include <cstddef>
#include <cstdint>

#include "../../../../../../tests/support/check.h"
#include "../../../../../../tests/support/cxx/expect.h"
#include "protocol/app.h"

// The numbers are a menu's target and ids, and a count of a few entries.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace app = solibre::display::protocol::app;
using solibre::display::MenuList;
using solibre::testing::Expect;

// A batch of `count` items from the id `first`, of the menu 2's list.
app::MenuItems Batch(std::uint32_t first, std::uint32_t size,
                     std::uint32_t whole) {
  app::MenuItems batch;
  batch.kind = 0;
  batch.target = 2;
  batch.list = 0;
  batch.count = whole;
  for (std::uint32_t id = first; id < first + size; ++id) {
    batch.items.push_back({id, "Item", true, "", false, false, false});
  }
  return batch;
}

const app::MenuItemsEnd kEnd{0, 2, 0};

void TestBatchesGatherIntoTheWholeListAtItsEnd() {
  MenuList list;
  Expect(list.Begin(0, 2, 5).has_value());
  Expect(list.Gathering());
  Expect(list.Add(Batch(1, 3, 5)).has_value());
  Expect(list.Add(Batch(4, 2, 5)).has_value());

  const auto whole = list.End(kEnd);

  Expect(whole.has_value() && whole->has_value());
  Expect(whole->value().size() == 5);
  Expect(whole->value().at(4).item == 5);
  Expect(!list.Gathering());
}

void TestAnEmptyListEndsWithNoBatch() {
  MenuList list;
  Expect(list.Begin(0, 2, 0).has_value());
  const auto whole = list.End(kEnd);
  Expect(whole.has_value() && whole->has_value() && whole->value().empty());
}

void TestABeginWhileAnotherListIsOpenIsAProblem() {
  MenuList list;
  Expect(list.Begin(0, 2, 1).has_value());
  Expect(!list.Begin(0, 3, 1).has_value());
}

void TestABatchOfAnotherListOrCountIsAProblem() {
  MenuList list;
  Expect(!list.Add(Batch(1, 1, 1)).has_value());
  Expect(list.Begin(0, 2, 3).has_value());
  auto other = Batch(1, 1, 3);
  other.target = 3;
  Expect(!list.Add(other).has_value());
  Expect(!list.Add(Batch(1, 1, 4)).has_value());
  other = Batch(1, 1, 3);
  other.list = 9;
  Expect(!list.Add(other).has_value());
}

void TestABatchPastTheCountIsAProblem() {
  MenuList list;
  Expect(list.Begin(0, 2, 2).has_value());
  Expect(!list.Add(Batch(1, 3, 2)).has_value());
}

void TestAnEndBeforeTheListIsWholeOrOfAnotherListIsAProblem() {
  MenuList list;
  Expect(!list.End(kEnd).has_value());
  Expect(list.Begin(0, 2, 3).has_value());
  Expect(list.Add(Batch(1, 2, 3)).has_value());
  Expect(!list.End(app::MenuItemsEnd{0, 3, 0}).has_value());
  Expect(!list.End(kEnd).has_value());
  Expect(!list.Gathering());
  // A whole list is not ended by the end of another's.
  Expect(list.Begin(0, 2, 1).has_value());
  Expect(list.Add(Batch(1, 1, 1)).has_value());
  Expect(!list.End(app::MenuItemsEnd{0, 3, 0}).has_value());
}

// Covers: file-tracking R29, R42: an entry that opens a submenu is held as
// one, its own items not yet known.
void TestAnEntryThatOpensASubmenuIsHeldAsOne() {
  MenuList list;
  Expect(list.Begin(0, 2, 1).has_value());
  auto batch = Batch(1, 1, 1);
  batch.items.at(0).submenu = true;
  Expect(list.Add(batch).has_value());
  const auto whole = list.End(kEnd);
  Expect(whole.has_value() && whole->has_value());
  Expect(whole->value().at(0).is_submenu &&
         whole->value().at(0).submenu.empty());
}

// Covers: file-tracking R29, R42: a submenu's list is gathered as a menu's,
// named by its item's id.
void TestASubmenuListGathersByTheIdOfItsItem() {
  MenuList list;
  Expect(list.Begin(0, 2, 2, 7).has_value());
  auto batch = Batch(8, 2, 2);
  batch.list = 7;
  Expect(list.Add(batch).has_value());
  const auto whole = list.End(app::MenuItemsEnd{0, 2, 7});
  Expect(whole.has_value() && whole->has_value());
  Expect(whole->value().size() == 2 && whole->value().at(1).item == 9);
  Expect(list.Begin(0, 2, 0, 7).has_value());
  Expect(!list.End(kEnd).has_value());
}

void TestDroppingTheListGivesNothingAtItsEnd() {
  MenuList list;
  Expect(list.Begin(0, 2, 2).has_value());
  Expect(list.Add(Batch(1, 1, 2)).has_value());
  list.Drop();
  Expect(!list.Gathering());
  Expect(list.Begin(0, 2, 0).has_value());
}

bool NoRoom(std::size_t /*bytes*/) { return false; }

void TestAListTheMemoryCantHoldIsDroppedAndItsEndGivesNothing() {
  MenuList list(&NoRoom);
  Expect(list.Begin(0, 2, 3).has_value());
  Expect(list.Add(Batch(1, 2, 3)).has_value());
  Expect(list.Add(Batch(3, 1, 3)).has_value());

  const auto ended = list.End(kEnd);

  Expect(ended.has_value() && !ended->has_value());
  Expect(!list.Gathering());
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestBatchesGatherIntoTheWholeListAtItsEnd();
  TestAnEmptyListEndsWithNoBatch();
  TestABeginWhileAnotherListIsOpenIsAProblem();
  TestABatchOfAnotherListOrCountIsAProblem();
  TestABatchPastTheCountIsAProblem();
  TestAnEndBeforeTheListIsWholeOrOfAnotherListIsAProblem();
  TestAnEntryThatOpensASubmenuIsHeldAsOne();
  TestASubmenuListGathersByTheIdOfItsItem();
  TestDroppingTheListGivesNothingAtItsEnd();
  TestAListTheMemoryCantHoldIsDroppedAndItsEndGivesNothing();
  return check_status();
}
