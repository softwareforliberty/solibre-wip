#include "area_editor.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <utility>

#include "area_lines.h"
#include "drawing/geometry.h"
#include "field_editor.h"
#include "selection.h"
#include "text_keys.h"
#include "text_rope.h"
#include "undo_history.h"

namespace solibre::display {
namespace {

// R6: held above or below the shown lines, a scroll of a line this often, in
// microseconds.
constexpr std::int64_t kAutoScrollInterval = 50'000;

bool IsDeletion(TextCommand key) {
  return key == TextCommand::kBackspace || key == TextCommand::kDelete ||
         key == TextCommand::kWordBackspace || key == TextCommand::kWordDelete;
}

bool IsVertical(TextCommand key) {
  return key == TextCommand::kUp || key == TextCommand::kDown ||
         key == TextCommand::kPageUp || key == TextCommand::kPageDown;
}

// Which end of a selection a move key collapses it to when Shift isn't held:
// true for its start, false for its end, nothing for a key that isn't a
// sideways move.
std::optional<bool> CollapsesToStart(TextCommand key) {
  switch (key) {
    case TextCommand::kLeft:
    case TextCommand::kWordLeft:
    case TextCommand::kLineStart:
    case TextCommand::kTextStart:
      return true;
    case TextCommand::kRight:
    case TextCommand::kWordRight:
    case TextCommand::kLineEnd:
    case TextCommand::kTextEnd:
      return false;
    default:
      return std::nullopt;
  }
}

// The place a sideways move key goes to from `caret`, or nothing for another
// key.
std::optional<std::size_t> Sideways(TextCommand key, std::size_t caret,
                                    AreaLines &lines) {
  switch (key) {
    case TextCommand::kLeft:
      return lines.Before(caret);
    case TextCommand::kRight:
      return lines.After(caret);
    case TextCommand::kWordLeft:
      return lines.WordBefore(caret);
    case TextCommand::kWordRight:
      return lines.WordAfter(caret);
    case TextCommand::kLineStart:
      return lines.PlaceOf(caret).begin;
    case TextCommand::kLineEnd:
      return lines.PlaceOf(caret).end;
    case TextCommand::kTextStart:
      return 0;
    case TextCommand::kTextEnd:
      return lines.Size();
    default:
      return std::nullopt;
  }
}

}  // namespace

std::optional<std::pair<std::size_t, std::size_t>> AreaEditor::Selection()
    const {
  return SelectionBetween(caret_, anchor_);
}

void AreaEditor::Select(std::size_t anchor, std::size_t caret) {
  anchor_ = anchor;
  caret_ = caret;
  goal_.reset();
  history_.Break();
}

void AreaEditor::TextSet() {
  caret_ = 0;
  anchor_ = 0;
  goal_.reset();
  ClearHistory();
}

void AreaEditor::Clamp(const scene::TextRope &text) {
  caret_ = std::min(caret_, text.Size());
  anchor_ = std::min(anchor_, text.Size());
}

void AreaEditor::PressAt(const PointF &at, bool shift, std::int64_t event_time,
                         double scale, AreaLines &lines) {
  const std::uint8_t count = presses_.Press(at, event_time, scale);
  history_.Break();
  goal_.reset();
  holding_ = true;
  drag_ = at;
  next_scroll_.reset();
  if (shift || count == 1) {
    caret_ = lines.BoundaryAt(at);
    if (!shift) {
      anchor_ = caret_;
    }
    return;
  }
  const std::size_t under = lines.GraphemeAt(at);
  const auto [first, last] =
      count == 2 ? lines.SegmentAt(under) : lines.ParagraphAround(under);
  anchor_ = first;
  caret_ = last;
}

void AreaEditor::Hold(const PointF &at) {
  history_.Break();
  holding_ = true;
  drag_ = at;
  next_scroll_.reset();
}

void AreaEditor::Track(const PointF &at, double view_top, double view_height,
                       std::int64_t now) {
  if (!holding_) {
    return;
  }
  drag_ = at;
  const double view_bottom = view_top + view_height;
  const bool outside = at.y < view_top || at.y >= view_bottom;
  if (!outside) {
    next_scroll_.reset();
  } else if (!next_scroll_) {
    next_scroll_ = now + kAutoScrollInterval;
  }
}

void AreaEditor::DragTo(const PointF &at, double view_top, double view_height,
                        std::int64_t now, AreaLines &lines) {
  if (!holding_) {
    return;
  }
  Track(at, view_top, view_height, now);
  const double view_bottom = view_top + view_height;
  const double y =
      std::clamp(at.y, view_top, std::max(view_top, view_bottom - 1));
  caret_ = lines.BoundaryAt({at.x, y});
  goal_.reset();
}

void AreaEditor::Release() {
  holding_ = false;
  next_scroll_.reset();
}

std::optional<double> AreaEditor::AutoScroll(std::int64_t now, double view_top,
                                             double view_height,
                                             AreaLines &lines) {
  if (!holding_ || !next_scroll_ || now < *next_scroll_) {
    return std::nullopt;
  }
  next_scroll_ = now + kAutoScrollInterval;
  const bool above = drag_.y < view_top;
  const double line = lines.PlaceOf(caret_).height;
  const double delta = above ? -line : line;
  // The line the scroll makes the first or the last shown.
  const double y =
      above ? view_top + delta + 1 : view_top + view_height + delta - 1;
  scrolled_to_ = {drag_.x, std::max(y, 0.0)};
  caret_ = lines.BoundaryAt(scrolled_to_);
  return delta;
}

std::optional<double> AreaEditor::Reveal(double offset, double view_height,
                                         AreaLines &lines) const {
  const LinePlace place = lines.PlaceOf(caret_);
  if (place.top < offset) {
    return place.top;
  }
  if (place.top + place.height > offset + view_height) {
    return place.top + place.height - view_height;
  }
  return std::nullopt;
}

std::optional<AreaChange> AreaEditor::Replace(const scene::TextRope &text,
                                              std::size_t start,
                                              std::size_t end,
                                              scene::TextRope inserted,
                                              std::int64_t now, bool typed) {
  auto removed = text.Slice(start, end, *allocator_);
  if (!removed) {
    return std::nullopt;
  }
  auto after = text.Replace(start, end, inserted, *allocator_);
  if (!after) {
    return std::nullopt;
  }
  const std::size_t caret = start + inserted.Size();
  reports_.Report(history_.Record(
      {start, *removed, inserted, caret_, anchor_, caret, caret}, typed, now));
  caret_ = caret;
  anchor_ = caret;
  goal_.reset();
  return AreaChange{start, end, std::move(inserted), *std::move(after)};
}

std::optional<AreaChange> AreaEditor::Insert(std::string_view typed,
                                             std::int64_t now,
                                             const scene::TextRope &text) {
  Clamp(text);
  if (typed.empty()) {
    return std::nullopt;
  }
  auto inserted = scene::TextRope::FromBytes(typed, *allocator_);
  if (!inserted) {
    return std::nullopt;
  }
  const auto [start, end] = Selection().value_or(std::pair{caret_, caret_});
  return Replace(text, start, end, *std::move(inserted), now,
                 IsPrintable(typed));
}

std::optional<AreaChange> AreaEditor::Delete(TextCommand key, std::int64_t now,
                                             const scene::TextRope &text,
                                             AreaLines &lines) {
  std::pair<std::size_t, std::size_t> range{caret_, caret_};
  if (const auto selection = Selection()) {
    range = *selection;
  } else if (key == TextCommand::kBackspace) {
    range.first = lines.Before(caret_);
  } else if (key == TextCommand::kDelete) {
    range.second = lines.After(caret_);
  } else if (key == TextCommand::kWordBackspace) {
    range.first = lines.WordBefore(caret_);
  } else {
    range.second = lines.WordAfter(caret_);
  }
  if (range.first == range.second) {
    return std::nullopt;
  }
  return Replace(text, range.first, range.second, scene::TextRope(), now,
                 false);
}

std::optional<AreaChange> AreaEditor::Step(bool undo,
                                           const scene::TextRope &text) {
  const auto step = undo ? history_.Undo() : history_.Redo();
  if (!step) {
    return std::nullopt;
  }
  auto change = Apply(*step, undo, text);
  if (!change && !Fits(*step, undo, text)) {
    return std::nullopt;
  }
  if (!change) {
    // The step is left to try again.
    (void)(undo ? history_.Redo() : history_.Undo());
  }
  return change;
}

// R51: the toolkit's undo or redo of the step `serial`, when that is the top
// step; a step it can't hold is stale, which the report tells it.
std::optional<AreaChange> AreaEditor::UndoSerial(std::uint32_t serial,
                                                 bool redo,
                                                 const scene::TextRope &text) {
  Clamp(text);
  const auto step = redo ? history_.RedoIf(serial) : history_.UndoIf(serial);
  if (!step) {
    reports_.Report(TextStepKind::kStale, serial);
    return std::nullopt;
  }
  auto change = Apply(*step, !redo, text);
  if (change) {
    reports_.Report(redo ? TextStepKind::kRedone : TextStepKind::kUndone,
                    serial);
    return change;
  }
  if (Fits(*step, !redo, text)) {
    (void)(redo ? history_.Undo() : history_.Redo());
  }
  reports_.Report(TextStepKind::kStale, serial);
  return std::nullopt;
}

// Whether the step's text is in the area; a step that isn't, which the
// area's own edits never make, empties the history.
bool AreaEditor::Fits(const UndoStep<scene::TextRope> &step, bool undo,
                      const scene::TextRope &text) {
  const scene::TextRope &gone = undo ? step.inserted : step.removed;
  if (step.start + gone.Size() <= text.Size()) {
    return true;
  }
  ClearHistory();
  return false;
}

std::optional<AreaChange> AreaEditor::Apply(
    const UndoStep<scene::TextRope> &step, bool undo,
    const scene::TextRope &text) {
  if (!Fits(step, undo, text)) {
    return std::nullopt;
  }
  const scene::TextRope &gone = undo ? step.inserted : step.removed;
  const scene::TextRope &back = undo ? step.removed : step.inserted;
  const std::size_t end = step.start + gone.Size();
  auto after = text.Replace(step.start, end, back, *allocator_);
  if (!after) {
    return std::nullopt;
  }
  caret_ = undo ? step.caret_before : step.caret_after;
  anchor_ = undo ? step.anchor_before : step.anchor_after;
  goal_.reset();
  return AreaChange{step.start, end, back, *std::move(after)};
}

std::size_t AreaEditor::Target(TextCommand key, bool shift, AreaLines &lines,
                               double page) {
  // With a selection and no Shift a move collapses it, or for the Area keys
  // starts from its start (up) or end (down).
  const auto selection = Selection();
  const auto to_start = CollapsesToStart(key);
  if (selection && !shift && to_start) {
    return *to_start ? selection->first : selection->second;
  }
  if (const auto moved = Sideways(key, caret_, lines)) {
    return *moved;
  }
  return Vertical(key, shift, lines, page);
}

// The Area keys: the place up or down a line or a page from where the caret
// is, or from a selection's start or end when it has one and no Shift.
std::size_t AreaEditor::Vertical(TextCommand key, bool shift, AreaLines &lines,
                                 double page) {
  const auto selection = Selection();
  const bool up = key == TextCommand::kUp || key == TextCommand::kPageUp;
  std::size_t from = caret_;
  if (selection && !shift) {
    from = up ? selection->first : selection->second;
  }
  const LinePlace place = lines.PlaceOf(from);
  const double x = goal_.value_or(place.x);
  goal_ = x;
  if (key == TextCommand::kUp) {
    return lines.Above(from, x).value_or(0);
  }
  if (key == TextCommand::kDown) {
    return lines.Below(from, x).value_or(lines.Size());
  }
  const double middle = place.top + place.height / 2;
  if (up) {
    return middle - page < 0 ? 0 : lines.BoundaryAt({x, middle - page});
  }
  return middle + page >= lines.ContentHeight()
             ? lines.Size()
             : lines.BoundaryAt({x, middle + page});
}

std::optional<AreaChange> AreaEditor::Key(TextCommand key, bool shift,
                                          std::int64_t now,
                                          const scene::TextRope &text,
                                          AreaLines &lines, double page) {
  Clamp(text);
  if (key == TextCommand::kUndo || key == TextCommand::kRedo) {
    return Step(key == TextCommand::kUndo, text);
  }
  if (IsDeletion(key)) {
    return Delete(key, now, text, lines);
  }
  history_.Break();
  if (!IsVertical(key)) {
    goal_.reset();
  }
  if (key == TextCommand::kSelectAll) {
    anchor_ = 0;
    caret_ = text.Size();
    return std::nullopt;
  }
  caret_ = Target(key, shift, lines, page);
  if (!shift) {
    anchor_ = caret_;
  }
  return std::nullopt;
}

}  // namespace solibre::display
