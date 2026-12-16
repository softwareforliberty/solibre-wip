#include "undo_registry.h"

#include <algorithm>
#include <string>
#include <string_view>
#include <vector>

#include <solibre/toolkit/menu.h>
#include <solibre/toolkit/undo_stack.h>

#include "core/events.h"
#include "core_access.h"

namespace solibre::toolkit::detail {

namespace {

// `Undo <name>`, or `Undo` for a step with no name.
std::string TitleOf(std::string_view verb, std::string_view name) {
  return name.empty() ? std::string(verb)
                      : std::string(verb) + " " + std::string(name);
}

// Sets an item to what it should show, when that is not what it shows.
void Update(MenuItem &item, const std::string &title, bool enabled,
            std::string &shown_title, bool &shown_enabled) {
  if (title != shown_title && item.SetTitle(title).has_value()) {
    shown_title = title;
  }
  if (enabled != shown_enabled && item.SetEnabled(enabled).has_value()) {
    shown_enabled = enabled;
  }
}

}  // namespace

void UndoRegistry::Add(UndoStack &stack) { stacks_.push_back(&stack); }

void UndoRegistry::Remove(UndoStack &stack) { std::erase(stacks_, &stack); }

StackEvents *UndoRegistry::AppStackEvents() const {
  return app_stack_ ? &CoreAccess::EventsOf(*app_stack_) : nullptr;
}

void UndoRegistry::AddItems(Menu &menu, MenuItem &undo, MenuItem &redo) {
  items_.push_back(Items{.menu = &menu, .undo = &undo, .redo = &redo});
}

void UndoRegistry::RemoveMenu(const Menu &menu) {
  std::erase_if(items_,
                [&menu](const Items &each) { return each.menu == &menu; });
}

void UndoRegistry::EndTurn(StackEvents *active) {
  // A copy, as an `OnChanged` handler may make or destroy a stack.
  const std::vector<UndoStack *> turning = stacks_;
  for (UndoStack *stack : turning) {
    if (std::ranges::find(stacks_, stack) != stacks_.end()) {
      CoreAccess::EndTurn(*stack);
    }
  }
  Show(active != nullptr ? CoreAccess::ViewOf(*active) : UndoView{});
}

void UndoRegistry::Show(const UndoView &view) {
  for (Items &each : items_) {
    Update(*each.undo, TitleOf("Undo", view.undo_name), view.can_undo,
           each.undo_title, each.undo_enabled);
    Update(*each.redo, TitleOf("Redo", view.redo_name), view.can_redo,
           each.redo_title, each.redo_enabled);
  }
}

}  // namespace solibre::toolkit::detail
