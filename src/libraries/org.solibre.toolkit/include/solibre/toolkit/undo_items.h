// The ready-made Undo and Redo items of a menu (toolkit-parts R50,
// app-framework R6): they act on the application's active undo stack, the one
// of the window that last had keyboard focus, else the application's own.
#ifndef SOLIBRE_TOOLKIT_UNDO_ITEMS_H_
#define SOLIBRE_TOOLKIT_UNDO_ITEMS_H_

#include <expected>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/error.h>
#include <solibre/toolkit/export.h>
#include <solibre/toolkit/menu.h>

namespace solibre::toolkit {

/// Adds the Undo and Redo items to `menu`, with the shortcuts Super+Z and
/// Super+Shift+Z. They show `Undo <name>` and `Redo <name>` for the step they
/// would run, or `Undo` and `Redo` alone, and are disabled while the active
/// stack has none; picking one asks the stack (`AskUndo`, `AskRedo`). Each
/// event-loop turn ends the turn of every stack the toolkit uses, so the items
/// follow the stacks without the app's help. `application` outlives the menu,
/// which it owns. The toolkit's `Error`: the display refused an item, or
/// `kNoMemory`.
[[nodiscard]] SOLIBRE_TOOLKIT_EXPORT std::expected<void, Error> AddUndoItems(
    Application &application, Menu &menu);

}  // namespace solibre::toolkit

#endif  // SOLIBRE_TOOLKIT_UNDO_ITEMS_H_
