#include "menu_state.h"

#include <array>
#include <cstddef>

#include "command.h"

namespace solibre::files {

bool MenuState::Enabled(Command command) const {
  // The flags in the order of `Command`.
  static constexpr std::array<bool MenuState::*, 19> kFlags{
      &MenuState::new_window,     &MenuState::new_folder,
      &MenuState::open,           &MenuState::close_window,
      &MenuState::properties,     &MenuState::rename,
      &MenuState::duplicate,      &MenuState::move_to_trash,
      &MenuState::put_back,       &MenuState::empty_trash,
      &MenuState::add_to_sidebar, &MenuState::remove_from_sidebar,
      &MenuState::undo,           &MenuState::toggle_hidden,
      &MenuState::filter,         &MenuState::back,
      &MenuState::forward,        &MenuState::enclosing_folder,
      &MenuState::go_to};
  return this->*kFlags.at(static_cast<std::size_t>(command));
}

MenuState MenuStateOf(const MenuFacts &facts) {
  const bool target = facts.target;
  const bool selected = target && facts.selection != Selection::kNone;
  // The items that change the folder need it writable, and not the Trash
  // (R11); Rename and Move to Trash also leave protected entries alone.
  const bool editable = !facts.in_trash && facts.writable;
  const bool changeable = selected && !facts.selection_protected && editable;
  return {
      .new_window = true,
      .new_folder = target && editable && facts.readable,
      .open = target && (facts.selection == Selection::kFolder ||
                         facts.selection == Selection::kDocument),
      .close_window = facts.can_close,
      .properties = target,
      .rename = changeable,
      .duplicate = selected && editable,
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
      .enclosing_folder = target && facts.can_enclose,
      .go_to = target,
      .undo_title = facts.undo_title,
      .hidden_title =
          facts.hidden_shown ? "Hide Hidden Files" : "Show Hidden Files",
  };
}

}  // namespace solibre::files
