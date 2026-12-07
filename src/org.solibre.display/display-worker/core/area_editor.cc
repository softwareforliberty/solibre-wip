#include "area_editor.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <utility>

#include "area_lines.h"
#include "field_editor.h"
#include "scene/text_rope.h"
#include "text_keys.h"
#include "undo_history.h"

namespace solibre::display {
namespace {

bool IsDeletion(TextCommand key) {
  return key == TextCommand::kBackspace || key == TextCommand::kDelete ||
         key == TextCommand::kWordBackspace || key == TextCommand::kWordDelete;
}

bool IsVertical(TextCommand key) {
  return key == TextCommand::kUp || key == TextCommand::kDown ||
         key == TextCommand::kPageUp || key == TextCommand::kPageDown;
}

}  // namespace

std::optional<std::pair<std::size_t, std::size_t>> AreaEditor::Selection()
    const {
  if (caret_ == anchor_) {
    return std::nullopt;
  }
  return std::pair{std::min(caret_, anchor_), std::max(caret_, anchor_)};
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
  history_.Clear();
}

void AreaEditor::Clamp(const scene::TextRope &text) {
  caret_ = std::min(caret_, text.Size());
  anchor_ = std::min(anchor_, text.Size());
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
  history_.Record({start, *removed, inserted, caret_, anchor_, caret, caret},
                  typed, now);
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
  const scene::TextRope &gone = undo ? step->inserted : step->removed;
  const scene::TextRope &back = undo ? step->removed : step->inserted;
  const std::size_t end = step->start + gone.Size();
  if (end > text.Size()) {
    // A step that doesn't fit the text, which the area's own edits never
    // make, empties the history.
    history_.Clear();
    return std::nullopt;
  }
  auto after = text.Replace(step->start, end, back, *allocator_);
  if (!after) {
    // The step is left to try again.
    (void)(undo ? history_.Redo() : history_.Undo());
    return std::nullopt;
  }
  caret_ = undo ? step->caret_before : step->caret_after;
  anchor_ = undo ? step->anchor_before : step->anchor_after;
  goal_.reset();
  return AreaChange{step->start, end, back, *std::move(after)};
}

std::size_t AreaEditor::Target(TextCommand key, bool shift, AreaLines &lines,
                               double page) {
  // With a selection and no Shift a move collapses it, or for the Area keys
  // starts from its start (up) or end (down).
  const auto selection = Selection();
  const bool collapse = selection && !shift;
  switch (key) {
    case TextCommand::kLeft:
      return collapse ? selection->first : lines.Before(caret_);
    case TextCommand::kRight:
      return collapse ? selection->second : lines.After(caret_);
    case TextCommand::kWordLeft:
      return collapse ? selection->first : lines.WordBefore(caret_);
    case TextCommand::kWordRight:
      return collapse ? selection->second : lines.WordAfter(caret_);
    case TextCommand::kLineStart:
      return collapse ? selection->first : lines.PlaceOf(caret_).begin;
    case TextCommand::kLineEnd:
      return collapse ? selection->second : lines.PlaceOf(caret_).end;
    case TextCommand::kTextStart:
      return collapse ? selection->first : 0;
    case TextCommand::kTextEnd:
      return collapse ? selection->second : lines.Size();
    default:
      break;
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
