#include <solibre/toolkit/undo_items.h>

#include <expected>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/menu.h>

#include "core/events.h"
#include "core_access.h"
#include "undo_registry.h"

namespace solibre::toolkit {

namespace {

// The active stack's Undo or Redo, which drops an error, the step staying.
void AskActive(Application &application, bool redo) {
  if (detail::StackEvents *active =
          detail::CoreAccess::ActiveStack(application)) {
    active->UndoAsked(redo);
  }
}

}  // namespace

std::expected<void, Error> AddUndoItems(Application &application, Menu &menu) {
  const auto undo = menu.AddItem("Undo", "Super+Z");
  if (!undo) {
    return std::unexpected(undo.error());
  }
  const auto redo = menu.AddItem("Redo", "Super+Shift+Z");
  if (!redo) {
    return std::unexpected(redo.error());
  }
  MenuItem &undo_item = undo->get();
  MenuItem &redo_item = redo->get();
  // Both items start disabled: there is no step yet. The application outlives
  // its menus, which it owns.
  for (MenuItem *item : {&undo_item, &redo_item}) {
    if (const auto disabled = item->SetEnabled(false); !disabled) {
      return disabled;
    }
  }
  undo_item.OnPicked([&application] { AskActive(application, false); });
  redo_item.OnPicked([&application] { AskActive(application, true); });
  detail::CoreAccess::Undo(application)->AddItems(menu, undo_item, redo_item);
  return {};
}

}  // namespace solibre::toolkit
