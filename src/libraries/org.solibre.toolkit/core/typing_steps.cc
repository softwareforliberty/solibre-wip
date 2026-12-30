#include "typing_steps.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string_view>
#include <utility>

#include <solibre/undo/stand_ins.h>
#include <solibre/undo/undo_stack.h>

#include "typing_record.h"

namespace solibre::toolkit::detail {

namespace {

constexpr std::string_view kTyping = "Typing";

}  // namespace

undo::UndoResult TypingSteps::Reverse::operator()() const {
  typing_->model_->Apply(field_, record_->Change(), !redo_);
  // The run it was part of ends: typing after a reversal starts a step.
  if (Field *known = typing_->Find(field_); known != nullptr) {
    known->open = false;
  }
  // What it registers while the stack undoes or redoes is the opposite step,
  // in the room the stack held for it (R49), so this can't fail.
  const auto opposite = typing_->stand_ins_->Register(
      kTyping, Reverse{typing_, field_, serial_, !redo_, record_},
      undo::StepKey{.owner = Owner(field_), .detail = serial_});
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

void TypingSteps::Drop(const FieldKey &field) {
  const std::uint64_t owner = Owner(field);
  stand_ins_->DropIf(
      [owner](const undo::StepKey &key) { return key.owner == owner; });
  fields_.EraseIf([&field](const Field &known) { return known.key == field; });
}

bool TypingSteps::OnEdit(const FieldKey &field, const TextChange &change,
                         std::uint32_t serial, std::int64_t time) {
  Field *known = Find(field);
  if (known != nullptr && known->open) {
    // A run grows only while the stack can hold what the text then takes,
    // its doubled room included, within its byte limit; the stack drops only
    // older steps (R40).
    const bool fits =
        stand_ins_->Fits(known->record->GrowthBytes(change.inserted.size()));
    switch (known->record->Merge(change, time, fits)) {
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
  // The field's key is held before its step is, so a step on the stack always
  // has a key to break its run by; a key that can't be held is a step that
  // isn't.
  const bool is_new = known == nullptr;
  if (is_new) {
    if (!fields_.PushBack(
            Field{.key = field, .serial = serial, .record = nullptr})) {
      Lose(field);
      return false;
    }
    known = Find(field);
  }
  const auto held = stand_ins_->Register(
      kTyping, Reverse{this, field, serial, false, record},
      undo::StepKey{.owner = Owner(field), .detail = serial});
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
  }
}

void TypingSteps::Forget(const FieldKey &field) { Drop(field); }

void TypingSteps::ForgetWindow(std::uint32_t window) {
  stand_ins_->DropIf([window](const undo::StepKey &key) {
    return (key.owner >> kWindowShift) == window;
  });
  fields_.EraseIf(
      [window](const Field &known) { return known.key.window == window; });
}

}  // namespace solibre::toolkit::detail
