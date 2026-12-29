// A pop-up menu's items as the toolkit holds them (toolkit-parts R24, R26):
// each a title, a shortcut text and whether it is enabled, or a separator,
// checked before anything is sent, and the ids the worker answers with. Pure.
#ifndef SOLIBRE_TOOLKIT_CORE_POP_UP_ITEMS_H_
#define SOLIBRE_TOOLKIT_CORE_POP_UP_ITEMS_H_

#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <string>
#include <vector>

#include <solibre/memory/memory.h>
#include <solibre/toolkit/error.h>

#include "memory_room.h"
#include "protocol/app.h"

namespace solibre::toolkit::detail {

class PopUpItems {
 public:
  /// Items whose entries take their memory from `memory`, which outlives
  /// them: an entry it can't give room for gives `Error::kNoMemory` and
  /// changes nothing (file-tracking R42).
  explicit PopUpItems(memory::MemoryPort &memory = memory::HeapMemory())
      : memory_(&memory) {}

  /// Adds an item at the end: `title` 1 to 64 bytes and `shortcut` at most 16
  /// bytes, each of display text. `Error::kOutOfRange` for either outside
  /// that; nothing is added then. No count of entries bounds the list; the
  /// memory port does.
  [[nodiscard]] std::expected<void, Error> AddItem(std::string title,
                                                   std::string shortcut);
  /// Adds a separator at the end.
  [[nodiscard]] std::expected<void, Error> AddSeparator();
  /// Sets whether the item at `index`, from 0, is enabled. `Error::kOutOfRange`
  /// for an index that is no item: a separator's, or past the last.
  [[nodiscard]] std::expected<void, Error> SetEnabled(std::size_t index,
                                                      bool enabled);

  /// Sets whether the item at `index`, from 0, is checked (toolkit-showcase
  /// R25). `Error::kOutOfRange` for an index that is no item.
  [[nodiscard]] std::expected<void, Error> SetChecked(std::size_t index,
                                                      bool checked);

  /// How many entries, separators included.
  [[nodiscard]] std::size_t Size() const { return entries_.size(); }
  /// The items as the worker takes them: an item's id is its place from 1, a
  /// separator's is 0. `Error::kOutOfRange` while there are none.
  [[nodiscard]] std::expected<std::vector<display::protocol::app::MenuItem>,
                              Error>
  Wire() const;
  /// The place, from 0, of the item the worker's answer `id` names; none for 0,
  /// a separator's place and an id past the last entry.
  [[nodiscard]] std::optional<std::size_t> IndexOf(std::uint32_t id) const;

 private:
  [[nodiscard]] std::expected<void, Error> Add(
      display::protocol::app::MenuItem entry);

  // An entry as the worker takes it, with the room the port gave for it.
  struct Entry {
    display::protocol::app::MenuItem wire;
    MemoryRoom room;
  };

  std::vector<Entry> entries_;
  memory::MemoryPort *memory_;
};

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_CORE_POP_UP_ITEMS_H_
