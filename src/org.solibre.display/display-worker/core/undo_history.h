// The undo steps of a field or a text area (text-editor R8, R44): each step
// is one edit with the caret and selection before and after, at most 100 are
// kept, and printable insertions typed one after another make one step. A
// template over the step's text type, so a field keeps strings and an area
// rope slices. Pure.
#ifndef SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_UNDO_HISTORY_H_
#define SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_UNDO_HISTORY_H_

#include <cstddef>
#include <cstdint>
#include <deque>
#include <optional>
#include <string>
#include <utility>

namespace solibre::display {

/// What the history needs of a step's text type: `Size` in bytes and `Join`,
/// which gives the two texts one after another, or nothing when it can't
/// (the steps are then not merged). Specialised for each text type.
template <typename Text>
struct UndoText;

template <>
struct UndoText<std::string> {
  static std::size_t Size(const std::string &text) { return text.size(); }
  static std::optional<std::string> Join(const std::string &first,
                                         const std::string &second) {
    return first + second;
  }
};

/// An edit: `removed` was at `start` and `inserted` took its place. The caret
/// and anchor are as they were before the edit and after it.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain value that the owner reads.
template <typename Text>
struct UndoStep {
  std::size_t start = 0;
  Text removed;
  Text inserted;
  std::size_t caret_before = 0;
  std::size_t anchor_before = 0;
  std::size_t caret_after = 0;
  std::size_t anchor_after = 0;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

template <typename Text>
class UndoHistory {
 public:
  /// R8: an area or field keeps this many steps, dropping the oldest.
  static constexpr std::size_t kMaxSteps = 100;
  /// R8: typing that pauses this long, in microseconds, starts a new step.
  static constexpr std::int64_t kTypingPause = 1'000'000;

  /// Records an edit made at `now` (microseconds), dropping every redo. A
  /// `typed` insertion (no text removed) that comes right after the last
  /// typed one, at its caret, within a second and with no `Break` between,
  /// joins its step.
  void Record(UndoStep<Text> step, bool typed, std::int64_t now) {
    redo_.clear();
    if (typed && Merge(step, now)) {
      last_time_ = now;
      return;
    }
    undo_.push_back(std::move(step));
    while (undo_.size() > kMaxSteps) {
      undo_.pop_front();
    }
    mergeable_ = typed;
    last_time_ = now;
  }

  /// Another key, a press or a caret move comes between: the next typing
  /// starts a new step.
  void Break() { mergeable_ = false; }

  /// The step to undo, which the caller reverses; it becomes the one to
  /// redo. Nothing when there is none.
  [[nodiscard]] std::optional<UndoStep<Text>> Undo() {
    mergeable_ = false;
    if (undo_.empty()) {
      return std::nullopt;
    }
    redo_.push_back(std::move(undo_.back()));
    undo_.pop_back();
    return redo_.back();
  }

  /// The step to redo, which the caller applies again.
  [[nodiscard]] std::optional<UndoStep<Text>> Redo() {
    mergeable_ = false;
    if (redo_.empty()) {
      return std::nullopt;
    }
    undo_.push_back(std::move(redo_.back()));
    redo_.pop_back();
    return undo_.back();
  }

  /// Forgets every step, as a text set by the app does.
  void Clear() {
    undo_.clear();
    redo_.clear();
    mergeable_ = false;
  }

  [[nodiscard]] std::size_t UndoCount() const { return undo_.size(); }
  [[nodiscard]] std::size_t RedoCount() const { return redo_.size(); }

 private:
  bool Merge(const UndoStep<Text> &step, std::int64_t now) {
    if (!mergeable_ || undo_.empty() || now - last_time_ >= kTypingPause ||
        UndoText<Text>::Size(step.removed) != 0) {
      return false;
    }
    UndoStep<Text> &last = undo_.back();
    if (step.start != last.start + UndoText<Text>::Size(last.inserted) ||
        step.caret_before != last.caret_after) {
      return false;
    }
    std::optional<Text> joined =
        UndoText<Text>::Join(last.inserted, step.inserted);
    if (!joined) {
      return false;
    }
    last.inserted = std::move(*joined);
    last.caret_after = step.caret_after;
    last.anchor_after = step.anchor_after;
    return true;
  }

  std::deque<UndoStep<Text>> undo_;
  std::deque<UndoStep<Text>> redo_;
  bool mergeable_ = false;
  std::int64_t last_time_ = 0;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_UNDO_HISTORY_H_
