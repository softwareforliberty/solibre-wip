#include "undo_registry.h"

// jscpd:ignore-start (a source names what its header names)
#include <algorithm>
#include <cstddef>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/menu.h>
#include <solibre/undo/undo_stack.h>

#include "core/events.h"
#include "core/typing_steps.h"
#include "stack_link.h"
// jscpd:ignore-end

namespace solibre::toolkit::detail {

namespace {

// How many steps the stack of a field kept out of every stack holds (R40).
constexpr std::size_t kOwnStackSteps = 100;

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

// What the items show of the stack the events tell: only a link is ever given
// as a stack's events.
UndoView ViewOf(const StackEvents &events) {
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-static-cast-downcast)
  const undo::UndoStack &stack = static_cast<const StackLink &>(events).Stack();
  return {.can_undo = stack.CanUndo(),
          .can_redo = stack.CanRedo(),
          .undo_name = stack.UndoName(),
          .redo_name = stack.RedoName()};
}

}  // namespace

StackLink *UndoRegistry::Find(const undo::UndoStack &stack) const {
  const auto found = std::ranges::find_if(
      links_, [&stack](const auto &link) { return &link->Stack() == &stack; });
  return found == links_.end() ? nullptr : found->get();
}

StackLink &UndoRegistry::Acquire(Application &application,
                                 undo::UndoStack &stack) {
  StackLink *link = Find(stack);
  if (link == nullptr) {
    link = links_.emplace_back(std::make_unique<StackLink>(application, stack))
               .get();
  }
  link->Use();
  return *link;
}

void UndoRegistry::Release(const undo::UndoStack &stack) {
  StackLink *link = Find(stack);
  if (link == nullptr || !link->Release()) {
    return;
  }
  std::erase_if(links_,
                [link](const auto &each) { return each.get() == link; });
}

StackEvents *UndoRegistry::EventsOf(const undo::UndoStack &stack) const {
  return Find(stack);
}

undo::UndoStack &UndoRegistry::AppStack(Application &application) {
  if (!app_stack_) {
    app_stack_ = std::make_unique<undo::UndoStack>();
    // The application uses its own stack for as long as it lives.
    static_cast<void>(Acquire(application, *app_stack_));
  }
  return *app_stack_;
}

StackEvents *UndoRegistry::AppStackEvents() const {
  return app_stack_ ? EventsOf(*app_stack_) : nullptr;
}

StackLink &UndoRegistry::OwnStackOf(Application &application,
                                    const FieldKey &field) {
  const auto found = std::ranges::find_if(
      own_stacks_, [&field](const Own &own) { return own.field == field; });
  if (found != own_stacks_.end()) {
    return *Find(*found->stack);
  }
  Own &own = own_stacks_.emplace_back(
      Own{.field = field, .stack = std::make_unique<undo::UndoStack>()});
  // Within the stack's range, so it holds.
  std::ignore = own.stack->SetLimit(kOwnStackSteps);
  return Acquire(application, *own.stack);
}

void UndoRegistry::OwnStackGone(const FieldKey &field) {
  const auto found = std::ranges::find_if(
      own_stacks_, [&field](const Own &own) { return own.field == field; });
  if (found == own_stacks_.end()) {
    return;
  }
  // The link lets go before the stack it names goes.
  Release(*found->stack);
  own_stacks_.erase(found);
}

void UndoRegistry::AddItems(Menu &menu, MenuItem &undo, MenuItem &redo) {
  items_.push_back(Items{.menu = &menu, .undo = &undo, .redo = &redo});
}

void UndoRegistry::RemoveMenu(const Menu &menu) {
  std::erase_if(items_,
                [&menu](const Items &each) { return each.menu == &menu; });
}

void UndoRegistry::EndTurn(const std::function<StackEvents *()> &active) {
  // A copy, as an `OnChanged` handler may make or destroy a stack.
  std::vector<const StackLink *> turning;
  turning.reserve(links_.size());
  for (const auto &link : links_) {
    turning.push_back(link.get());
  }
  for (const StackLink *link : turning) {
    const auto present = std::ranges::find_if(
        links_, [link](const auto &each) { return each.get() == link; });
    if (present != links_.end()) {
      (*present)->Stack().EndTurn();
    }
  }
  // After the loop: a handler may have closed the focused window and with it
  // the last user of its stack's link.
  const StackEvents *now = active();
  Show(now != nullptr ? ViewOf(*now) : UndoView{});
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
