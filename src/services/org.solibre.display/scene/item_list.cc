#include "item_list.h"

#include <cstddef>
#include <expected>
#include <new>
#include <span>
#include <utility>
#include <vector>

#include "menus.h"

namespace solibre::display::scene {

bool ItemList::HeapCanHold(std::size_t bytes) {
  void *block = ::operator new(bytes, std::nothrow);
  if (block == nullptr) {
    return false;
  }
  ::operator delete(block, bytes);
  return true;
}

std::expected<void, ListFault> ItemList::Add(
    std::span<const MenuItemSpec> batch) {
  if (batch.size() > count_ - items_.size()) {
    return std::unexpected(ListFault::kCount);
  }
  // Growth is held first, so a refusal leaves the list as it was.
  if (!can_hold_((items_.size() + batch.size()) * sizeof(MenuItemSpec))) {
    return std::unexpected(ListFault::kMemory);
  }
  items_.insert(items_.end(), batch.begin(), batch.end());
  return {};
}

std::expected<std::vector<MenuItemSpec>, ListFault> ItemList::Finish() {
  if (items_.size() != count_) {
    return std::unexpected(ListFault::kCount);
  }
  return std::move(items_);
}

bool ItemCount::Add(std::size_t size) {
  if (size > count_ - seen_) {
    return false;
  }
  seen_ += size;
  return true;
}

}  // namespace solibre::display::scene
