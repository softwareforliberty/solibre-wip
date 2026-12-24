#include "app_undo.h"
#include <solibre/file-operations/operations.h>

#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include <solibre/toolkit/application.h>
#include <solibre/toolkit/error.h>
#include <solibre/undo/undo_stack.h>

namespace solibre::files {

AppUndo::AppUndo(toolkit::Application &application)
    : stack_(application.UndoStack()) {
  // One step, for all of Files' windows.
  toolkit::Ignore(stack_.SetLimit(1));
}

void AppUndo::Keep(std::string_view name,
                   std::function<fileoperations::Outcome()> reverse) {
  toolkit::Ignore(stack_.Register(name, [this, reverse = std::move(reverse)] {
    outcome_ = reverse();
    return undo::UndoResult::kChanged;
  }));
}

void AppUndo::Drop() { toolkit::Ignore(stack_.RemoveAll()); }

void AppUndo::OnChanged(std::function<void()> handler) {
  stack_.OnChanged(std::move(handler));
}

bool AppUndo::CanUndo() const { return stack_.CanUndo(); }

std::string AppUndo::Title() const {
  const std::string name = stack_.UndoName();
  return name.empty() ? "Undo" : "Undo " + name;
}

std::optional<fileoperations::Outcome> AppUndo::Undo() {
  outcome_.reset();
  toolkit::Ignore(stack_.Undo());
  return std::exchange(outcome_, std::nullopt);
}

}  // namespace solibre::files
