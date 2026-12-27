#include "typing_steps.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string_view>
#include <utility>

#include <solibre/undo/stand_ins.h>
#include <solibre/undo/undo_stack.h>

#include "protocol/app.h"
#include "typing_record.h"

namespace solibre::toolkit::detail {

namespace {

using display::protocol::app::UndoChange;

constexpr std::string_view kTyping = "Typing";

}  // namespace

undo::UndoResult TypingSteps::Reverse::operator()() const {
  if (record_ != nullptr) {
    typing_->model_->Apply(field_, record_->Change(), !redo_);
    // The run it was part of ends: typing after a reversal starts a step.
    if (Field *known = typing_->Find(field_); known != nullptr) {
      known->open = false;
    }
  } else {
    typing_->worker_->UndoText(field_, serial_, redo_);
  }
  // What it registers while the stack undoes or redoes is the opposite step,
  // in the room the stack held for it (R49), so this can't fail.
  const auto opposite = typing_->stand_ins_->Register(
      kTyping, Reverse{typing_, field_, serial_, !redo_, record_},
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
    if (!fields_.PushBack(
            Field{.key = field, .serial = serial, .record = nullptr})) {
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

bool TypingSteps::OnEdit(const FieldKey &field, const TextChange &change,
                         std::uint32_t serial, std::int64_t time) {
  Field *known = Find(field);
  if (known != nullptr && known->open) {
    switch (known->record->Merge(change, time)) {
      case MergeResult::kMerged:
        known->serial = serial;
        stand_ins_->MarkDirty();
        return true;
      case MergeResult::kNoMemory:
        Lose(field);
        return false;
      case MergeResult::kSeparate:
        break;
    }
  }
  auto record = TypingRecord::Make(stand_ins_->Memory(), change, time);
  if (record == nullptr) {
    Lose(field);
    return false;
  }
  // The field's key is held before its step is, as `Add` does.
  const bool is_new = known == nullptr;
  if (is_new) {
    if (!fields_.PushBack(
            Field{.key = field, .serial = serial, .record = nullptr})) {
      Lose(field);
      return false;
    }
    known = Find(field);
  }
  const auto held =
      stand_ins_->Register(kTyping, Reverse{this, field, serial, false, record},
                           undo::StepKey{Owner(field), serial});
  if (!held.has_value()) {
    Lose(field);
    return false;
  }
  known->record = std::move(record);
  known->first = serial;
  known->serial = serial;
  known->open = true;
  return true;
}

void TypingSteps::Lose(const FieldKey &field) {
  Drop(field);
  ++unheld_;
  stand_ins_->LoseClean();
}

void TypingSteps::Dropped(const FieldKey &field, std::uint32_t after) {
  const std::uint64_t owner = Owner(field);
  Field *known = Find(field);
  // A step joined by a refused change is refused whole: it can't be undone
  // by its first part alone.
  const bool open_refused = known != nullptr && known->open &&
                            known->first <= after && known->serial > after;
  const std::uint32_t open_first = open_refused ? known->first : 0;
  stand_ins_->DropIf([owner, after, open_refused,
                      open_first](const undo::StepKey &key) {
    return key.owner == owner &&
           (key.detail > after || (open_refused && key.detail == open_first));
  });
  if (known != nullptr) {
    known->open = false;
    known->record = nullptr;
  }
}

void TypingSteps::BreakAll() {
  for (Field &field : fields_.items()) {
    field.open = false;
    if (worker_ != nullptr && field.record == nullptr) {
      worker_->TextBreak(field.key, field.serial);
    }
  }
}

void TypingSteps::Forget(const FieldKey &field) { Drop(field); }

void TypingSteps::ForgetWindow(std::uint32_t window) {
  for (const Field &field : fields_.view()) {
    if (field.key.window == window && worker_ != nullptr &&
        field.record == nullptr) {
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
