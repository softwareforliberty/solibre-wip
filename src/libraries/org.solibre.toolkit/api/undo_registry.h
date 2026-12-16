// The undo stacks of an application and the ready-made Undo and Redo items
// that act on its active one (toolkit-parts R44, R47, R50). Private to `api/`.
#ifndef SOLIBRE_TOOLKIT_API_UNDO_REGISTRY_H_
#define SOLIBRE_TOOLKIT_API_UNDO_REGISTRY_H_

#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include <solibre/toolkit/menu.h>
#include <solibre/toolkit/undo_stack.h>

#include "core/events.h"

namespace solibre::toolkit::detail {

/// What a stack shows of itself to the items: whether it can undo and redo,
/// and the names of the steps.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
struct UndoView {
  bool can_undo = false;
  bool can_redo = false;
  std::string undo_name;
  std::string redo_name;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

class UndoRegistry {
 public:
  UndoRegistry() = default;
  UndoRegistry(const UndoRegistry &) = delete;
  UndoRegistry &operator=(const UndoRegistry &) = delete;
  UndoRegistry(UndoRegistry &&) = delete;
  UndoRegistry &operator=(UndoRegistry &&) = delete;
  ~UndoRegistry() = default;

  /// A stack of the application came into being or went.
  void Add(UndoStack &stack);
  void Remove(UndoStack &stack);

  /// The application's own stack, which `make` makes on first use.
  template <typename Make>
  [[nodiscard]] UndoStack &AppStack(const Make &make) {
    if (!app_stack_) {
      app_stack_ = make();
    }
    return *app_stack_;
  }
  /// The events of the application's own stack, or null before it is made.
  [[nodiscard]] StackEvents *AppStackEvents() const;

  /// Remembers that `menu` has the ready-made items `undo` and `redo`.
  void AddItems(Menu &menu, MenuItem &undo, MenuItem &redo);
  /// `menu` is going: its items are no more.
  void RemoveMenu(const Menu &menu);

  /// Ends each stack's turn, which tells its `OnChanged`, then shows the
  /// state of `active`, or none, in the items.
  void EndTurn(StackEvents *active);

 private:
  struct Items {
    Menu *menu = nullptr;
    MenuItem *undo = nullptr;
    MenuItem *redo = nullptr;
    // What each item shows now, so a turn that changes nothing sends nothing.
    std::string undo_title = "Undo";
    std::string redo_title = "Redo";
    bool undo_enabled = false;
    bool redo_enabled = false;
  };

  void Show(const UndoView &view);

  std::vector<UndoStack *> stacks_;
  std::vector<Items> items_;
  // Last, so that it goes first, while the list of stacks is there to be told.
  std::unique_ptr<UndoStack> app_stack_;
};

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_API_UNDO_REGISTRY_H_
