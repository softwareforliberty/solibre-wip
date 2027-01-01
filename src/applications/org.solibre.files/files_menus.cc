#include "files_menus.h"

#include <array>
#include <cstddef>
#include <string>
#include <string_view>
#include <utility>

#include <solibre/file-operations/entry_texts.h>
#include <solibre/toolkit/application.h>
#include <solibre/toolkit/menu.h>

#include "core/command.h"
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
  // Whether the title ends with the ellipsis.
  bool ellipsis;
};

// The items in the order of Menus: the shortcuts are letters and digits with
// Super, as desktop R29 gives them; the keys that aren't show none (R41).
constexpr std::array<Spec, 19> kSpecs{{
    {.menu = "File",
     .title = "New Window",
     .shortcut = "Super+N",
     .command = Command::kNewWindow,
     .separated = false,
     .ellipsis = false},
    {.menu = "File",
     .title = "New Folder",
     .shortcut = "Super+Shift+N",
     .command = Command::kNewFolder,
     .separated = false,
     .ellipsis = false},
    {.menu = "File",
     .title = "Open",
     .shortcut = "Super+O",
     .command = Command::kOpen,
     .separated = false,
     .ellipsis = false},
    {.menu = "File",
     .title = "Close Window",
     .shortcut = "",
     .command = Command::kCloseWindow,
     .separated = false,
     .ellipsis = false},
    {.menu = "File",
     .title = "Properties",
     .shortcut = "Super+I",
     .command = Command::kProperties,
     .separated = true,
     .ellipsis = false},
    {.menu = "File",
     .title = "Rename",
     .shortcut = "",
     .command = Command::kRename,
     .separated = false,
     .ellipsis = false},
    {.menu = "File",
     .title = "Duplicate",
     .shortcut = "Super+D",
     .command = Command::kDuplicate,
     .separated = false,
     .ellipsis = false},
    {.menu = "File",
     .title = "Move to Trash",
     .shortcut = "",
     .command = Command::kMoveToTrash,
     .separated = true,
     .ellipsis = false},
    {.menu = "File",
     .title = "Put Back",
     .shortcut = "",
     .command = Command::kPutBack,
     .separated = false,
     .ellipsis = false},
    {.menu = "File",
     .title = "Empty Trash",
     .shortcut = "",
     .command = Command::kEmptyTrash,
     .separated = false,
     .ellipsis = true},
    {.menu = "File",
     .title = "Add to Sidebar",
     .shortcut = "",
     .command = Command::kAddToSidebar,
     .separated = true,
     .ellipsis = false},
    {.menu = "File",
     .title = "Remove from Sidebar",
     .shortcut = "",
     .command = Command::kRemoveFromSidebar,
     .separated = false,
     .ellipsis = false},
    {.menu = "Edit",
     .title = "Undo",
     .shortcut = "Super+Z",
     .command = Command::kUndo,
     .separated = false,
     .ellipsis = false},
    {.menu = "View",
     .title = "Show Hidden Files",
     .shortcut = "",
     .command = Command::kToggleHidden,
     .separated = false,
     .ellipsis = false},
    {.menu = "View",
     .title = "Filter",
     .shortcut = "Super+F",
     .command = Command::kFilter,
     .separated = false,
     .ellipsis = false},
    {.menu = "Go",
     .title = "Back",
     .shortcut = "",
     .command = Command::kBack,
     .separated = false,
     .ellipsis = false},
    {.menu = "Go",
     .title = "Forward",
     .shortcut = "",
     .command = Command::kForward,
     .separated = false,
     .ellipsis = false},
    {.menu = "Go",
     .title = "Enclosing Folder",
     .shortcut = "",
     .command = Command::kEnclosingFolder,
     .separated = false,
     .ellipsis = false},
    {.menu = "Go",
     .title = "Go to Folder",
     .shortcut = "Super+Shift+G",
     .command = Command::kGoTo,
     .separated = false,
     .ellipsis = true},
}};

}  // namespace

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
    const std::string title =
        spec.ellipsis
            ? std::string(spec.title).append(fileoperations::kEllipsis)
            : std::string(spec.title);
    const auto item = menu->AddItem(title, spec.shortcut);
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
    const auto enabled = item->SetEnabled(state.Enabled(spec.command));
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
