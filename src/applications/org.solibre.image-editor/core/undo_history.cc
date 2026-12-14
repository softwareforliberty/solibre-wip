#include "core/undo_history.h"

#include <utility>

namespace solibre::imageeditor {

namespace {

std::size_t BytesOf(const UndoStep &step) {
  return (step.before.Count() + step.after.Count()) * sizeof(Rgba);
}

}  // namespace

void UndoHistory::Push(UndoStep step) {
  // A new step drops every redo.
  while (steps_.size() > applied_) {
    bytes_ -= BytesOf(steps_.back());
    steps_.pop_back();
  }
  if (BytesOf(step) > kMaxUndoBytes) {
    Lose();
    return;
  }
  bytes_ += BytesOf(step);
  steps_.push_back(std::move(step));
  ++applied_;
  while (steps_.size() > kMaxUndoSteps || bytes_ > kMaxUndoBytes) {
    DropOldest();
  }
}

void UndoHistory::DropOldest() {
  // The saved position is the state after the step of its serial.
  if (saved_ == first_serial_) {
    saved_dropped_ = true;
  }
  bytes_ -= BytesOf(steps_.front());
  steps_.pop_front();
  ++first_serial_;
  if (applied_ > 0) {
    --applied_;
  }
}

const UndoStep *UndoHistory::Undo() {
  if (applied_ == 0) {
    return nullptr;
  }
  --applied_;
  return &steps_[applied_];
}

const UndoStep *UndoHistory::Redo() {
  if (applied_ >= steps_.size()) {
    return nullptr;
  }
  return &steps_[applied_++];
}

void UndoHistory::Lose() {
  // The change made is one more state than the applied steps reach.
  first_serial_ += applied_ + 1;
  steps_.clear();
  bytes_ = 0;
  applied_ = 0;
  lost_ = true;
}

void UndoHistory::MarkSaved() {
  saved_ = first_serial_ + applied_ - 1;
  saved_dropped_ = false;
  lost_ = false;
}

bool UndoHistory::Edited() const {
  return lost_ || saved_dropped_ || Position() != saved_;
}

}  // namespace solibre::imageeditor
