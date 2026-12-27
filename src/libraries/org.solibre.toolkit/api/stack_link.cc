#include "stack_link.h"

#include <cstdint>

#include <solibre/toolkit/application.h>
#include <solibre/undo/stand_ins.h>
#include <solibre/undo/undo_stack.h>

#include "core/desktop_port.h"
#include "core/events.h"
#include "core/typing_record.h"
#include "core/typing_steps.h"
#include "core_access.h"

namespace solibre::toolkit::detail {

StackLink::StackLink(Application &application, undo::UndoStack &stack)
    : application_(&application),
      stack_(&stack),
      typing_(stack, *this, *this) {}

StackLink::~StackLink() {
  // The Typing steps' reversals name `typing_`, which goes with this link.
  stack_->StandIns().Reset();
  // Whatever of the loop still holds this link as a window's stack lets go.
  CoreAccess::StackGone(*application_, *this);
}

void StackLink::TextStep(const FieldKey &field, Change change,
                         std::uint32_t serial) {
  typing_.OnReport(field, change, serial);
}

void StackLink::Forget(const FieldKey &field) { typing_.Forget(field); }

void StackLink::ForgetWindow(std::uint32_t window) {
  typing_.ForgetWindow(window);
}

void StackLink::Apply(const FieldKey &field, const TextChange &change,
                      bool reverse) {
  // A plain field's step changes its node, which follows (file-tracking R39).
  if (const auto texts = CoreAccess::Texts(*application_)) {
    texts->get().Apply(field, change, reverse);
  }
  models_.Apply(field, change, reverse);
}

void StackLink::BreakAll() { typing_.BreakAll(); }

void StackLink::UndoAsked(bool redo) {
  if (redo) {
    stack_->AskRedo();
  } else {
    stack_->AskUndo();
  }
}

void StackLink::UndoText(const FieldKey &field, std::uint32_t serial,
                         bool redo) {
  if (DesktopPort *port = CoreAccess::Requests(*application_)) {
    [[maybe_unused]] const auto sent =
        port->UndoText(field.window, field.node, serial, redo);
  }
}

void StackLink::TextBreak(const FieldKey &field, std::uint32_t serial) {
  if (DesktopPort *port = CoreAccess::Requests(*application_)) {
    [[maybe_unused]] const auto sent =
        port->TextBreak(field.window, field.node, serial);
  }
}

}  // namespace solibre::toolkit::detail
