// Covers: file-tracking R42
//
// A menu's list as its batches gather: whole when they add up to the begin's
// count, refused when they don't.
#include "scene/item_list.h"

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "scene/menus.h"

namespace {

namespace scene = solibre::display::scene;
using scene::ItemCount;
using scene::ItemList;
using scene::ListFault;
using scene::MenuItemSpec;
using solibre::testing::Expect;

// `count` enabled items, ids from `first`.
std::vector<MenuItemSpec> Items(std::uint32_t first, std::uint32_t count) {
  std::vector<MenuItemSpec> items;
  for (std::uint32_t id = first; id < first + count; ++id) {
    items.push_back({id, "Item", true, ""});
  }
  return items;
}

void TestBatchesGatherIntoTheWholeListInOrder() {
  ItemList list(5);
  const auto first = Items(1, 3);
  const auto second = Items(4, 2);
  Expect(list.Add(first).has_value());
  Expect(list.Add(second).has_value());
  const auto whole = list.Finish();
  Expect(whole.has_value() && *whole == Items(1, 5));
}

void TestABatchPastTheCountIsRefusedAndTheListIsAsItWas() {
  ItemList list(3);
  const auto first = Items(1, 2);
  const auto second = Items(3, 2);
  Expect(list.Add(first).has_value());
  const auto refused = list.Add(second);
  Expect(!refused.has_value() && refused.error() == ListFault::kCount);
  const auto last = Items(3, 1);
  Expect(list.Add(last).has_value());
  const auto whole = list.Finish();
  Expect(whole.has_value() && *whole == Items(1, 3));
}

void TestAnEndBeforeTheCountIsRefused() {
  ItemList list(4);
  const auto first = Items(1, 3);
  Expect(list.Add(first).has_value());
  const auto whole = list.Finish();
  Expect(!whole.has_value() && whole.error() == ListFault::kCount);
}

bool HoldsNothing(std::size_t /*bytes*/) { return false; }

void TestABatchTheMemoryCantHoldIsRefusedAndTheListIsAsItWas() {
  ItemList list(4, &HoldsNothing);
  const auto batch = Items(1, 2);
  const auto refused = list.Add(batch);
  Expect(!refused.has_value() && refused.error() == ListFault::kMemory);
  const auto whole = list.Finish();
  Expect(!whole.has_value() && whole.error() == ListFault::kCount);
}

void TestACountCompletesOnlyWhenItsBatchesAddUp() {
  ItemCount count(10'000);
  Expect(!count.Complete());
  for (int batch = 0; batch < 312; ++batch) {
    Expect(count.Add(32));
  }
  Expect(!count.Complete());
  Expect(count.Add(16));
  Expect(count.Complete());
}

void TestABatchPastTheCountIsNotCounted() {
  ItemCount count(5);
  Expect(count.Add(3));
  Expect(!count.Add(3));
  Expect(count.Add(2));
  Expect(count.Complete());
}

}  // namespace

int main() {
  TestACountCompletesOnlyWhenItsBatchesAddUp();
  TestABatchPastTheCountIsNotCounted();
  TestABatchTheMemoryCantHoldIsRefusedAndTheListIsAsItWas();
  TestAnEndBeforeTheCountIsRefused();
  TestBatchesGatherIntoTheWholeListInOrder();
  TestABatchPastTheCountIsRefusedAndTheListIsAsItWas();
  return check_status();
}
