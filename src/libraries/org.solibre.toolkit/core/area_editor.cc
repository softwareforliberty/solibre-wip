#include "area_editor.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <utility>

#include "drawing/geometry.h"
#include "scene/area_lines.h"
#include "scene/selection.h"
#include "scene/text_rope.h"
#include "text_keys.h"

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

void AreaEditor::Select(std::size_t caret, std::size_t anchor) {
  anchor_ = anchor;
  caret_ = caret;
  goal_.reset();
}

void AreaEditor::Clamp(const scene::TextRope &text) {
  caret_ = std::min(caret_, text.Size());
  anchor_ = std::min(anchor_, text.Size());
}

void AreaEditor::PressAt(const PointF &at, bool shift, std::int64_t event_time,
                         double scale, AreaLines &lines) {
  const std::uint8_t count = presses_.Press(at, event_time, scale);
  goal_.reset();
  holding_ = true;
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

void AreaEditor::DragTo(const PointF &at, double view_top, double view_height,
                        AreaLines &lines) {
  if (!holding_) {
    return;
  }
  const double view_bottom = view_top + view_height;
  const double y =
      std::clamp(at.y, view_top, std::max(view_top, view_bottom - 1));
  caret_ = lines.BoundaryAt({.x = at.x, .y = y});
  goal_.reset();
}

void AreaEditor::Release() { holding_ = false; }

std::optional<AreaChange> AreaEditor::Replace(const scene::TextRope &text,
                                              std::size_t start,
                                              std::size_t end,
                                              scene::TextRope inserted) {
  auto after = text.Replace(start, end, inserted, *allocator_);
  if (!after) {
    return std::nullopt;
  }
  const std::size_t caret = start + inserted.Size();
  caret_ = caret;
  anchor_ = caret;
  goal_.reset();
  return AreaChange{.start = start,
                    .end = end,
                    .inserted = std::move(inserted),
                    .text = *std::move(after)};
}

std::optional<AreaChange> AreaEditor::Insert(std::string_view typed,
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
  return Replace(text, start, end, *std::move(inserted));
}

std::optional<AreaChange> AreaEditor::Delete(TextCommand key,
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
  return Replace(text, range.first, range.second, scene::TextRope());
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
    return middle - page < 0 ? 0
                             : lines.BoundaryAt({.x = x, .y = middle - page});
  }
  return middle + page >= lines.ContentHeight()
             ? lines.Size()
             : lines.BoundaryAt({.x = x, .y = middle + page});
}

std::optional<AreaChange> AreaEditor::Key(TextCommand key, bool shift,
                                          const scene::TextRope &text,
                                          AreaLines &lines, double page) {
  Clamp(text);
  if (key == TextCommand::kUndo || key == TextCommand::kRedo) {
    return std::nullopt;
  }
  if (IsDeletion(key)) {
    return Delete(key, text, lines);
  }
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
