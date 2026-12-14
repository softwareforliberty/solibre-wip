// The undo steps of a document (image-editor R33): the pixels of the smallest
// rectangle a change touched, before and after, at most 100 steps and 256 MiB
// of pixels, the oldest dropped first. Pure.
#ifndef SOLIBRE_IMAGE_EDITOR_CORE_UNDO_HISTORY_H_
#define SOLIBRE_IMAGE_EDITOR_CORE_UNDO_HISTORY_H_

#include <cstddef>
#include <cstdint>
#include <deque>

#include "core/pixels.h"

namespace solibre::imageeditor {

/// The most steps a document keeps.
inline constexpr std::size_t kMaxUndoSteps = 100;

/// The most bytes of pixels, before and after, a document's steps hold.
inline constexpr std::size_t kMaxUndoBytes = std::size_t{256} * 1024 * 1024;

/// One change: the rectangle and its pixels before and after.
struct UndoStep {
  PixelRect rect;
  Block<Rgba> before;
  Block<Rgba> after;
};

class UndoHistory {
 public:
  /// Adds a step after the position, dropping every redo and then the oldest
  /// steps to stay within both limits. A step alone over the byte limit is
  /// dropped with every other, and the history is then `Lost`.
  void Push(UndoStep step);

  /// The step to undo, whose `before` goes back, or none.
  [[nodiscard]] const UndoStep *Undo();
  /// The step to redo, whose `after` goes back, or none.
  [[nodiscard]] const UndoStep *Redo();
  [[nodiscard]] bool CanUndo() const { return applied_ > 0; }
  [[nodiscard]] bool CanRedo() const { return applied_ < steps_.size(); }

  /// Drops every step, for a change just made that no step can hold: the
  /// change stays, and the document stays edited until it is saved.
  void Lose();

  /// Records the position as the saved one.
  void MarkSaved();
  /// Whether the position differs from the saved one, or the saved step was
  /// dropped, or a step was lost.
  [[nodiscard]] bool Edited() const;

 private:
  void DropOldest();
  [[nodiscard]] std::uint64_t Position() const {
    return first_serial_ + applied_ - 1;
  }

  std::deque<UndoStep> steps_;
  // How many of the steps, from the oldest, are applied.
  std::size_t applied_ = 0;
  // The serial of steps_.front(), from 1: a step's serial is how many steps
  // the document made up to and including it.
  std::uint64_t first_serial_ = 1;
  std::uint64_t saved_ = 0;
  bool saved_dropped_ = false;
  bool lost_ = false;
  std::size_t bytes_ = 0;
};

}  // namespace solibre::imageeditor

#endif  // SOLIBRE_IMAGE_EDITOR_CORE_UNDO_HISTORY_H_
