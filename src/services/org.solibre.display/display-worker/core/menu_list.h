// One list of menu entries as an app sends it in batches (file-tracking R42):
// the begin's count, `menu-items` batches, then `menu-items-end`. The worker
// holds the whole list only once its end has come, and drops a list it has no
// memory for, so the last list it showed stays. Pure.
#ifndef SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_MENU_LIST_H_
#define SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_MENU_LIST_H_

#include <cstdint>
#include <expected>
#include <optional>
#include <string>
#include <vector>

#include "protocol/app.h"
#include "scene/item_list.h"
#include "scene/menus.h"

namespace solibre::display {

/// The `kind` of a list in `menu-items` and `menu-items-end` (R42): a menu of
/// the menu bar, a menu window's, or a pop-up's.
inline constexpr std::uint8_t kMenuBarList = 0;
inline constexpr std::uint8_t kMenuWindowList = 1;
inline constexpr std::uint8_t kPopUpList = 2;

class MenuList {
 public:
  /// A gatherer whose lists are held when `can_hold` says the memory is
  /// there: the heap's by default, a test's own to run out of memory with.
  explicit MenuList(
      scene::ItemList::CanHold can_hold = &scene::ItemList::HeapCanHold)
      : can_hold_(can_hold) {}

  /// Begins the list of `kind` and `target` that comes to `count` entries:
  /// its own list when `list` is 0, else the submenu of the item `list`.
  /// A problem when another list is still gathering, since an app sends one
  /// list at a time.
  [[nodiscard]] std::expected<void, std::string> Begin(std::uint8_t kind,
                                                       std::uint32_t target,
                                                       std::uint32_t count,
                                                       std::uint32_t list = 0);

  /// Whether a list has begun and not ended.
  [[nodiscard]] bool Gathering() const { return gathering_.has_value(); }

  /// Takes a batch of the list gathering. A problem for a batch of another
  /// list or another count, and for one that passes the count. An entry that
  /// opens a submenu is held with no items: its list comes apart. A list the
  /// memory can't hold is dropped, and its later batches are taken without
  /// being kept.
  [[nodiscard]] std::expected<void, std::string> Add(
      const protocol::app::MenuItems &batch);

  /// Ends the list gathering: its entries, or none when it was dropped for
  /// want of memory. A problem when it isn't the list gathering, or its
  /// batches don't make its count.
  [[nodiscard]] std::expected<std::optional<std::vector<scene::MenuItemSpec>>,
                              std::string>
  End(const protocol::app::MenuItemsEnd &end);

  /// Drops the list gathering, if any.
  void Drop() { gathering_.reset(); }

 private:
  struct Open {
    std::uint8_t kind;
    std::uint32_t target;
    std::uint32_t list;
    std::uint32_t count;
    scene::ItemList items;
    bool dropped = false;
  };

  scene::ItemList::CanHold can_hold_;
  std::optional<Open> gathering_;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_MENU_LIST_H_
