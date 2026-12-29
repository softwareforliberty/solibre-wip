// A menu's list of entries as it crosses the protocol in batches (file-tracking
// R42): a begin names the count, batches follow, an end closes the list. Pure.
#ifndef SOLIBRE_DISPLAY_SCENE_ITEM_LIST_H_
#define SOLIBRE_DISPLAY_SCENE_ITEM_LIST_H_

#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>
#include <vector>

#include "menus.h"

namespace solibre::display::scene {

/// Why a list isn't whole.
enum class ListFault : std::uint8_t {
  kCount,   ///< The batches don't add up to the count.
  kMemory,  ///< The list can't be held for want of memory.
};

/// Gathers one list: its begin's count, then its batches, then its end. Any
/// count bound by memory alone is taken, since the list only grows as
/// batches arrive.
class ItemList {
 public:
  /// Whether `bytes` more can be held; the heap's by default, a test's own
  /// to run out of memory with.
  using CanHold = bool (*)(std::size_t bytes);

  explicit ItemList(std::uint64_t count, CanHold can_hold = &HeapCanHold)
      : count_(count), can_hold_(can_hold) {}

  /// The heap's answer: a block of `bytes` made without throwing is freed
  /// again at once.
  [[nodiscard]] static bool HeapCanHold(std::size_t bytes);

  /// Adds a batch. `kCount` when the list would pass its count, `kMemory`
  /// when it can't be held; either way the list is as it was.
  [[nodiscard]] std::expected<void, ListFault> Add(
      std::span<const MenuItemSpec> batch);

  /// The end: the whole list, when its batches added up to the count.
  [[nodiscard]] std::expected<std::vector<MenuItemSpec>, ListFault> Finish();

 private:
  std::uint64_t count_;
  CanHold can_hold_;
  std::vector<MenuItemSpec> items_;
};

/// Counts a list's entries against its begin without holding them, as the
/// display core passes batches on.
class ItemCount {
 public:
  explicit ItemCount(std::uint64_t count) : count_(count) {}

  /// Counts a batch of `size`; false, counting nothing, when it passes the
  /// count.
  [[nodiscard]] bool Add(std::size_t size);

  /// Whether the batches counted so far make the whole count.
  [[nodiscard]] bool Complete() const { return seen_ == count_; }

 private:
  std::uint64_t count_;
  std::uint64_t seen_ = 0;
};

}  // namespace solibre::display::scene

#endif  // SOLIBRE_DISPLAY_SCENE_ITEM_LIST_H_
