#include "menu_shortcuts.h"

#include <algorithm>
#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

#include "scene/menus.h"

namespace solibre::display {
namespace {

// The id of the entry with the shortcut, if there is one.
template <typename Entries>
std::optional<std::uint32_t> IdOf(const Entries &entries,
                                  const scene::Shortcut &shortcut) {
  const auto found = std::ranges::find_if(
      entries,
      [&shortcut](const auto &entry) { return entry.first == shortcut; });
  if (found == entries.end()) {
    return std::nullopt;
  }
  return found->second;
}

}  // namespace

void MenuShortcuts::Begin() {
  building_.clear();
  building_.reserve(kMaxMenuShortcuts);
}

void MenuShortcuts::Add(const std::vector<scene::MenuItemSpec> &items) {
  for (const scene::MenuItemSpec &item : items) {
    AddItem(item);
    if (!item.enabled) {
      continue;
    }
    // A submenu's items are not themselves submenus.
    for (const scene::MenuItemSpec &sub : item.submenu) {
      AddItem(sub);
    }
  }
}

void MenuShortcuts::AddItem(const scene::MenuItemSpec &item) {
  if (!item.enabled) {
    return;
  }
  // The first item with a shortcut keeps it, so there are at most as many
  // entries as there are keys.
  const auto parsed = scene::ParseShortcut(item.shortcut);
  if (parsed && !IdOf(building_, *parsed)) {
    building_.emplace_back(*parsed, item.item);
  }
}

void MenuShortcuts::End() { in_use_ = std::move(building_); }

std::optional<std::uint32_t> MenuShortcuts::Match(
    const scene::Shortcut &shortcut) const {
  return IdOf(in_use_, shortcut);
}

}  // namespace solibre::display
