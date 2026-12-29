// The undo stacks an application uses and the ready-made Undo and Redo items
// that act on its active one (toolkit-parts R44, R47, R50, app-framework R6).
// Private to `api/`.
#ifndef SOLIBRE_TOOLKIT_API_UNDO_REGISTRY_H_
#define SOLIBRE_TOOLKIT_API_UNDO_REGISTRY_H_

#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/menu.h>
#include <solibre/undo/undo_stack.h>

#include "core/events.h"
#include "core/typing_steps.h"
#include "stack_link.h"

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

  /// One more use of `stack` by a window or the application: its link, made
  /// at the first use. The stack outlives its last use.
  [[nodiscard]] StackLink &Acquire(Application &application,
                                   undo::UndoStack &stack);
  /// One use of `stack` less; its link goes with the last.
  void Release(const undo::UndoStack &stack);
  /// What tells `stack`, or none while nothing uses it.
  [[nodiscard]] StackEvents *EventsOf(const undo::UndoStack &stack) const;

  /// The application's own stack, made on first use, which the application
  /// uses until it goes.
  [[nodiscard]] undo::UndoStack &AppStack(Application &application);
  /// The events of the application's own stack, or null before it is made.
  [[nodiscard]] StackEvents *AppStackEvents() const;

  /// The stack of `field`, a field or text area kept out of every stack,
  /// made on first use with a limit of 100 steps.
  [[nodiscard]] StackLink &OwnStackOf(Application &application,
                                      const FieldKey &field);
  /// `field` is gone: so is its stack.
  void OwnStackGone(const FieldKey &field);

  /// Remembers that `menu` has the ready-made items `undo` and `redo`.
  void AddItems(Menu &menu, MenuItem &undo, MenuItem &redo);
  /// `menu` is going: its items are no more.
  void RemoveMenu(const Menu &menu);

  /// Ends each linked stack's turn, which tells its `OnChanged`, then shows
  /// the state of the stack `active` gives, or none, in the items. `active` is
  /// asked after the turns end, as a handler may close the window whose stack
  /// was the active one.
  void EndTurn(const std::function<StackEvents *()> &active);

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

  [[nodiscard]] StackLink *Find(const undo::UndoStack &stack) const;
  void Show(const UndoView &view);

  // The stack of a field or text area kept out of every stack.
  struct Own {
    FieldKey field;
    std::unique_ptr<undo::UndoStack> stack;
  };

  // First, so that they go last, after the links that name them.
  std::unique_ptr<undo::UndoStack> app_stack_;
  std::vector<Own> own_stacks_;
  std::vector<Items> items_;
  std::vector<std::unique_ptr<StackLink>> links_;
};

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_API_UNDO_REGISTRY_H_
