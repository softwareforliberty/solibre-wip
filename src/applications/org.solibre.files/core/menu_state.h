// The state of each of Files' menu items (files-app R3, R4, R7, R9 to R12, R19,
// R24, R28, R32, R45, Menus; files-whole-filesystem R7, R11, R13): which are
// enabled, and the titles of the two that change. Pure; the view applies it to
// the menu.
#ifndef SOLIBRE_FILES_CORE_MENU_STATE_H_
#define SOLIBRE_FILES_CORE_MENU_STATE_H_

#include <cstdint>
#include <string>

#include "command.h"

namespace solibre::files {

/// What the target window's selected entry is, if it has one.
enum class Selection : std::uint8_t { kNone, kFolder, kDocument, kOther };

/// What the menus' rules depend on.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// Plain values that the owner sets and `MenuStateOf` reads.
struct MenuFacts {
  /// Whether there is a target window, which every item but New Window, Close
  /// Window, Empty Trash… and Undo acts on.
  bool target = false;
  /// Whether Files has a window (desktop R53).
  bool can_close = false;
  Selection selection = Selection::kNone;
  /// Whether the selected entry is a protected entry.
  bool selection_protected = false;
  /// Whether the target window shows the Trash.
  bool in_trash = false;
  /// Whether the shown folder can be read.
  bool readable = true;
  /// Whether the shown folder can be changed by the user
  /// (files-whole-filesystem R11): New Folder, Rename, Duplicate and Move to
  /// Trash need it.
  bool writable = true;
  /// Whether the selected Trash entry has a record to put it back by.
  bool can_put_back = false;
  /// Whether the Trash holds an entry.
  bool trash_holds = false;
  /// Whether the folder Add to Sidebar would pin may be, and whether the one
  /// Remove from Sidebar would unpin is.
  bool can_add_pin = false;
  bool can_remove_pin = false;
  bool can_undo = false;
  /// The undo item's title: `Undo`, or with the operation's name.
  std::string undo_title = "Undo";
  /// Whether the target window shows hidden entries.
  bool hidden_shown = false;
  bool can_back = false;
  bool can_forward = false;
  /// Whether the shown folder has an enclosing folder to go to (R7).
  bool can_enclose = false;
};

/// Each item's enabled state, the undo item's title and the hidden item's
/// check mark.
struct MenuState {
  bool new_window = false;
  bool new_folder = false;
  bool open = false;
  bool close_window = false;
  bool properties = false;
  bool rename = false;
  bool duplicate = false;
  bool move_to_trash = false;
  bool put_back = false;
  bool empty_trash = false;
  bool add_to_sidebar = false;
  bool remove_from_sidebar = false;
  bool undo = false;
  bool toggle_hidden = false;
  bool filter = false;
  bool back = false;
  bool forward = false;
  bool enclosing_folder = false;
  bool go_to = false;
  std::string undo_title;
  /// Whether `Show Hidden Files` shows its check mark.
  bool hidden_checked = false;

  /// Whether the item of `command` is enabled.
  [[nodiscard]] bool Enabled(Command command) const;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

/// The state of every item for `facts`.
[[nodiscard]] MenuState MenuStateOf(const MenuFacts &facts);

}  // namespace solibre::files

#endif  // SOLIBRE_FILES_CORE_MENU_STATE_H_
