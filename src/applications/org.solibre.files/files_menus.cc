#include "files_menus.h"

#include <array>
#include <cstddef>
#include <string_view>
#include <utility>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/menu.h>

#include "command.h"
#include "core/menu_state.h"

namespace solibre::files {

namespace {

// One item of the Menus table: the menu it is in, its title and shortcut, the
// command it picks, and whether a separator stands before it.
struct Spec {
  const char *menu;
  const char *title;
  const char *shortcut;
  Command command;
  bool separated;
};

// The items in the order of Menus: the shortcuts are letters and digits with
// Super, as desktop R29 gives them; the keys that aren't show none (R41).
constexpr std::array<Spec, 18> kSpecs{{
    {"File", "New Window", "Super+N", Command::kNewWindow, false},
    {"File", "New Folder", "Super+Shift+N", Command::kNewFolder, false},
    {"File", "Open", "Super+O", Command::kOpen, false},
    {"File", "Close Window", "", Command::kCloseWindow, false},
    {"File", "Properties", "Super+I", Command::kProperties, true},
    {"File", "Rename", "", Command::kRename, false},
    {"File", "Duplicate", "Super+D", Command::kDuplicate, false},
    {"File", "Move to Trash", "", Command::kMoveToTrash, true},
    {"File", "Put Back", "", Command::kPutBack, false},
    {"File", "Empty Trash\xE2\x80\xA6", "", Command::kEmptyTrash, false},
    {"File", "Add to Sidebar", "", Command::kAddToSidebar, true},
    {"File", "Remove from Sidebar", "", Command::kRemoveFromSidebar, false},
    {"Edit", "Undo", "Super+Z", Command::kUndo, false},
    {"View", "Show Hidden Files", "", Command::kToggleHidden, false},
    {"View", "Filter", "Super+F", Command::kFilter, false},
    {"Go", "Back", "", Command::kBack, false},
    {"Go", "Forward", "", Command::kForward, false},
    {"Go", "Go to Folder\xE2\x80\xA6", "Super+Shift+G", Command::kGoTo, false},
}};

}  // namespace

bool Enabled(const MenuState &state, Command command) {
  // The flags in the order of `Command`.
  static constexpr std::array<bool MenuState::*, kSpecs.size()> kFlags{
      &MenuState::new_window,     &MenuState::new_folder,
      &MenuState::open,           &MenuState::close_window,
      &MenuState::properties,     &MenuState::rename,
      &MenuState::duplicate,      &MenuState::move_to_trash,
      &MenuState::put_back,       &MenuState::empty_trash,
      &MenuState::add_to_sidebar, &MenuState::remove_from_sidebar,
      &MenuState::undo,           &MenuState::toggle_hidden,
      &MenuState::filter,         &MenuState::back,
      &MenuState::forward,        &MenuState::go_to};
  return state.*kFlags.at(static_cast<std::size_t>(command));
}

FilesMenus::FilesMenus(toolkit::Application &application, Picked picked)
    : application_(&application), picked_(std::move(picked)) {}

bool FilesMenus::Build() {
  toolkit::Menu *menu = nullptr;
  const char *menu_title = nullptr;
  for (const Spec &spec : kSpecs) {
    if (menu_title == nullptr || std::string_view(spec.menu) != menu_title) {
      const auto added = application_->AddMenu(spec.menu);
      if (!added) {
        return false;
      }
      menu = &added->get();
      menu_title = spec.menu;
    }
    if (spec.separated && !menu->AddSeparator()) {
      return false;
    }
    const auto item = menu->AddItem(spec.title, spec.shortcut);
    if (!item) {
      return false;
    }
    item->get().OnPicked([this, command = spec.command] { picked_(command); });
    items_.at(static_cast<std::size_t>(spec.command)) = &item->get();
  }
  return true;
}

void FilesMenus::Apply(const MenuState &state) {
  for (const Spec &spec : kSpecs) {
    toolkit::MenuItem *const item =
        items_.at(static_cast<std::size_t>(spec.command));
    if (item == nullptr) {
      continue;
    }
    const auto enabled = item->SetEnabled(Enabled(state, spec.command));
    static_cast<void>(enabled);
    if (spec.command == Command::kUndo) {
      const auto titled = item->SetTitle(state.undo_title);
      static_cast<void>(titled);
    } else if (spec.command == Command::kToggleHidden) {
      const auto titled = item->SetTitle(state.hidden_title);
      static_cast<void>(titled);
    }
  }
}

}  // namespace solibre::files
