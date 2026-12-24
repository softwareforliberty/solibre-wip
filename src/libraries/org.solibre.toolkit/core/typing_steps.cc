#include "typing_steps.h"

#include <cstddef>
#include <cstdint>
#include <string_view>

#include <solibre/undo/stand_ins.h>
#include <solibre/undo/undo_stack.h>

#include "protocol/app.h"

namespace solibre::toolkit::detail {

namespace {

using display::protocol::app::UndoChange;

constexpr std::string_view kTyping = "Typing";

}  // namespace

undo::UndoResult TypingSteps::Reverse::operator()() const {
  typing_->worker_->UndoText(field_, serial_, redo_);
  // What it registers while the stack undoes or redoes is the opposite step,
  // in the room the stack held for it (R49), so this can't fail.
  const auto opposite = typing_->stand_ins_->Register(
      kTyping, Reverse{typing_, field_, serial_, !redo_},
      undo::StepKey{Owner(field_), serial_});
  static_cast<void>(opposite);
  return undo::UndoResult::kChanged;
}

TypingSteps::Field *TypingSteps::Find(const FieldKey &field) {
  for (Field &candidate : fields_.items()) {
    if (candidate.key == field) {
      return &candidate;
    }
  }
  return nullptr;
}

void TypingSteps::Add(const FieldKey &field, std::uint32_t serial) {
  Field *known = Find(field);
  // The field's key is held before its step is, so a step on the stack always
  // has a key to break its run by; a key that can't be held is a step that
  // isn't.
  const bool is_new = known == nullptr;
  if (is_new) {
    if (!fields_.PushBack(Field{field, serial})) {
      ++unheld_;
      stand_ins_->LoseClean();
      return;
    }
  } else {
    known->serial = serial;
  }
  // A stand-in's step is its own, never joined to the app's.
  const auto held =
      stand_ins_->Register(kTyping, Reverse{this, field, serial, false},
                           undo::StepKey{Owner(field), serial});
  if (held.has_value()) {
    return;
  }
  ++unheld_;
  stand_ins_->LoseClean();
  if (is_new) {
    fields_.PopBack();
  }
}

void TypingSteps::Drop(const FieldKey &field) {
  const std::uint64_t owner = Owner(field);
  stand_ins_->DropIf(
      [owner](const undo::StepKey &key) { return key.owner == owner; });
  fields_.EraseIf([&field](const Field &known) { return known.key == field; });
}

void TypingSteps::OnReport(const FieldKey &field, UndoChange change,
                           std::uint32_t serial) {
  switch (change) {
    case UndoChange::kAdded:
      Add(field, serial);
      return;
    case UndoChange::kMerged:
      // Text joined a step the stack holds: if the stack was clean there, it
      // no longer is.
      if (Field *known = Find(field); known != nullptr) {
        known->serial = serial;
        stand_ins_->MarkDirty();
      }
      return;
    case UndoChange::kStale: {
      const undo::StepKey stale{Owner(field), serial};
      stand_ins_->DropIf([&stale](const undo::StepKey &key) {
        return key.owner == stale.owner && key.detail == stale.detail;
      });
      return;
    }
    case UndoChange::kCleared:
      Drop(field);
      return;
    case UndoChange::kUndone:
    case UndoChange::kRedone:
      return;
  }
}

void TypingSteps::BreakAll() {
  for (const Field &field : fields_.view()) {
    worker_->TextBreak(field.key, field.serial);
  }
}

void TypingSteps::Forget(const FieldKey &field) { Drop(field); }

void TypingSteps::ForgetWindow(std::uint32_t window) {
  for (const Field &field : fields_.view()) {
    if (field.key.window == window) {
      worker_->TextBreak(field.key, field.serial);
    }
  }
  stand_ins_->DropIf([window](const undo::StepKey &key) {
    return (key.owner >> kWindowShift) == window;
  });
  fields_.EraseIf(
      [window](const Field &known) { return known.key.window == window; });
}

}  // namespace solibre::toolkit::detail
