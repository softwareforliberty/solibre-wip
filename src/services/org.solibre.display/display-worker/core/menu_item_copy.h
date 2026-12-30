// A menu item copied from one layer's type to another's with the same
// fields: the scene's item as the worker protocol's, and the worker
// protocol's as the app protocol's. Pure.
#ifndef SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_MENU_ITEM_COPY_H_
#define SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_MENU_ITEM_COPY_H_

namespace solibre::display {

/// `item` as a `To`: its id, title, enabled state, shortcut and check mark,
/// and `opens_submenu`, whether it opens a submenu, which the scene's item
/// and the protocols' name apart.
template <typename To, typename From>
[[nodiscard]] To MenuItemAs(const From &item, bool opens_submenu) {
  return {.item = item.item,
          .title = item.title,
          .enabled = item.enabled,
          .shortcut = item.shortcut,
          .checkable = item.checkable,
          .checked = item.checked,
          .submenu = opens_submenu};
}

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_MENU_ITEM_COPY_H_
