#include "item_list.h"

#include <algorithm>
#include <cstddef>
#include <expected>
#include <new>
#include <span>
#include <utility>
#include <vector>

#include "menus.h"

namespace solibre::display::scene {

namespace {

// The bytes the strings of the batch take, a submenu's items included.
// NOLINTNEXTLINE(misc-no-recursion): items hold submenu items, one level deep
std::size_t TextBytes(std::span<const MenuItemSpec> batch) {
  std::size_t bytes = 0;
  for (const MenuItemSpec &item : batch) {
    bytes += item.title.size() + item.shortcut.size() +
             item.submenu.size() * sizeof(MenuItemSpec) +
             TextBytes(item.submenu);
  }
  return bytes;
}

}  // namespace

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
  // Growth is held first, so a refusal leaves the list as it was. The vector
  // grows to twice its capacity, and every item holds strings of its own, so
  // the probe asks for the room the growth takes, reserved before the items
  // go in, and the bytes of the batch's text.
  const std::size_t wanted = items_.size() + batch.size();
  const std::size_t room =
      std::min<std::size_t>(std::max(wanted, 2 * items_.capacity()), count_);
  if (!can_hold_(room * sizeof(MenuItemSpec) + TextBytes(batch))) {
    return std::unexpected(ListFault::kMemory);
  }
  items_.reserve(room);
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
