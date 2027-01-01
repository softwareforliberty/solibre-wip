// Files' menus (files-app R12, R24, R32, Menus; files-whole-filesystem R7): the
// `File`, `Edit`, `View` and `Go` menus, each item a `Command` when it is
// picked, and each item's state as `MenuState` gives it.
#ifndef SOLIBRE_FILES_FILES_MENUS_H_
#define SOLIBRE_FILES_FILES_MENUS_H_

#include <array>
#include <functional>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/menu.h>

#include "core/command.h"
#include "core/menu_state.h"

namespace solibre::files {

class FilesMenus {
 public:
  /// What runs when an item is picked.
  using Picked = std::function<void(Command)>;

  /// Menus of `application`, which is connected, telling `picked`. The
  /// application outlives them.
  FilesMenus(toolkit::Application &application, Picked picked);
  FilesMenus(const FilesMenus &) = delete;
  FilesMenus &operator=(const FilesMenus &) = delete;
  FilesMenus(FilesMenus &&) = delete;
  FilesMenus &operator=(FilesMenus &&) = delete;
  ~FilesMenus() = default;

  /// Makes the four menus, with a separator between the `File` groups;
  /// whether the toolkit let it.
  [[nodiscard]] bool Build();
  /// Gives each item its enabled state, Undo its title and Show Hidden Files
  /// its check mark.
  void Apply(const MenuState &state);

 private:
  static constexpr std::size_t kCommands = 19;

  toolkit::Application *application_;
  Picked picked_;
  std::array<toolkit::MenuItem *, kCommands> items_{};
};

}  // namespace solibre::files

#endif  // SOLIBRE_FILES_FILES_MENUS_H_
