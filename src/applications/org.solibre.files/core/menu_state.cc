#include "menu_state.h"

namespace solibre::files {

MenuState MenuStateOf(const MenuFacts &facts) {
  const bool target = facts.target;
  const bool selected = target && facts.selection != Selection::kNone;
  // Rename and Move to Trash leave protected entries and the Trash alone.
  const bool changeable =
      selected && !facts.selection_protected && !facts.in_trash;
  return {
      .new_window = true,
      .new_folder = target && !facts.in_trash && facts.readable,
      .open = target && (facts.selection == Selection::kFolder ||
                         facts.selection == Selection::kDocument),
      .close_window = facts.can_close,
      .properties = target,
      .rename = changeable,
      .duplicate = selected && !facts.in_trash,
      .move_to_trash = changeable,
      .put_back = selected && facts.in_trash && facts.can_put_back,
      .empty_trash = target && facts.trash_holds,
      .add_to_sidebar = target && facts.can_add_pin,
      .remove_from_sidebar = target && facts.can_remove_pin,
      .undo = target && facts.can_undo,
      .toggle_hidden = target,
      .filter = target,
      .back = target && facts.can_back,
      .forward = target && facts.can_forward,
      .go_to = target,
      .undo_title = facts.undo_title,
      .hidden_title =
          facts.hidden_shown ? "Hide Hidden Files" : "Show Hidden Files",
  };
}

}  // namespace solibre::files
