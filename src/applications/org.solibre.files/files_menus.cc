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
constexpr std::array<Spec, 18> kSpecs{{
    {"File", "New Window", "Super+N", Command::kNewWindow, false, false},
    {"File", "New Folder", "Super+Shift+N", Command::kNewFolder, false, false},
    {"File", "Open", "Super+O", Command::kOpen, false, false},
    {"File", "Close Window", "", Command::kCloseWindow, false, false},
    {"File", "Properties", "Super+I", Command::kProperties, true, false},
    {"File", "Rename", "", Command::kRename, false, false},
    {"File", "Duplicate", "Super+D", Command::kDuplicate, false, false},
    {"File", "Move to Trash", "", Command::kMoveToTrash, true, false},
    {"File", "Put Back", "", Command::kPutBack, false, false},
    {"File", "Empty Trash", "", Command::kEmptyTrash, false, true},
    {"File", "Add to Sidebar", "", Command::kAddToSidebar, true, false},
    {"File", "Remove from Sidebar", "", Command::kRemoveFromSidebar, false,
     false},
    {"Edit", "Undo", "Super+Z", Command::kUndo, false, false},
    {"View", "Show Hidden Files", "", Command::kToggleHidden, false, false},
    {"View", "Filter", "Super+F", Command::kFilter, false, false},
    {"Go", "Back", "", Command::kBack, false, false},
    {"Go", "Forward", "", Command::kForward, false, false},
    {"Go", "Go to Folder", "Super+Shift+G", Command::kGoTo, false, true},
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
