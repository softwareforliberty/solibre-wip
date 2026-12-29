// The focused app's menu shortcuts (file-tracking R42): the core holds no
// menu, only the key of each enabled item, at most 70 of them, built from the
// batches of a set as they pass and swapped in at the set's end. Pure.
#ifndef SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_MENU_SHORTCUTS_H_
#define SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_MENU_SHORTCUTS_H_

#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

#include "scene/menus.h"

namespace solibre::display {

/// How many shortcuts there are: `scene::ParseShortcut`'s 36 keys, with and
/// without Shift (72), less Super+Q and Super+W.
inline constexpr std::size_t kMaxMenuShortcuts = 70;

class MenuShortcuts {
 public:
  /// Starts a new table, dropping one that was begun and not ended: a set cut
  /// short leaves the table in use as it was.
  void Begin();
  /// Adds the shortcut of each enabled item (a submenu's items too) with a
  /// valid one, to the table being built, up to `kMaxMenuShortcuts` in all.
  void Add(const std::vector<scene::MenuItemSpec> &items);
  /// Puts the table built in use.
  void End();

  /// The id of the item whose shortcut is `shortcut`, in the table in use.
  [[nodiscard]] std::optional<std::uint32_t> Match(
      const scene::Shortcut &shortcut) const;

 private:
  void AddItem(const scene::MenuItemSpec &item);

  using Entry = std::pair<scene::Shortcut, std::uint32_t>;
  std::vector<Entry> in_use_;
  std::vector<Entry> building_;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_MENU_SHORTCUTS_H_
