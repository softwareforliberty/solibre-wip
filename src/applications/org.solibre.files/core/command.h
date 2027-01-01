// What a Files menu item or key asks for (files-app Menus): one command for
// each item of the menus. A view names it; `FilesMain` carries it out.
#ifndef SOLIBRE_FILES_CORE_COMMAND_H_
#define SOLIBRE_FILES_CORE_COMMAND_H_

#include <cstdint>

namespace solibre::files {

enum class Command : std::uint8_t {
  kNewWindow,
  kNewFolder,
  kOpen,
  kCloseWindow,
  kProperties,
  kRename,
  kDuplicate,
  kMoveToTrash,
  kPutBack,
  kEmptyTrash,
  kAddToSidebar,
  kRemoveFromSidebar,
  kUndo,
  kToggleHidden,
  kFilter,
  kBack,
  kForward,
  kEnclosingFolder,
  kGoTo
};

}  // namespace solibre::files

#endif  // SOLIBRE_FILES_CORE_COMMAND_H_
