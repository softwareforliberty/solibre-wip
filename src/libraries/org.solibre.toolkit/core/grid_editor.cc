#include "grid_editor.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "scene/grid_geometry.h"
#include "scene/grid_keys.h"
#include "scene/limits.h"

namespace solibre::display {
namespace {

using scene::CellPos;

constexpr std::size_t kMaxPendingBytes = scene::kMaxGridEditBytes;

/// A UTF-8 continuation byte is 10xxxxxx.
constexpr unsigned kContinuationMask = 0xC0U;
constexpr unsigned kContinuationBits = 0x80U;

bool IsContinuation(char byte) {
  return (static_cast<unsigned char>(byte) & kContinuationMask) ==
         kContinuationBits;
}

// The longest prefix of `text` of at most `limit` bytes that ends on a
// character boundary: all of it when it is no longer than `limit`.
std::string_view Cut(std::string_view text, std::size_t limit) {
  if (text.size() <= limit) {
    return text;
  }
  std::size_t end = limit;
  while (end > 0 && IsContinuation(text[end])) {
    --end;
  }
  return text.substr(0, end);
}

void PopCharacter(std::string &text) {
  while (!text.empty() && IsContinuation(text.back())) {
    text.pop_back();
  }
  if (!text.empty()) {
    text.pop_back();
  }
}

bool IsMove(GridKey key) {
  switch (key) {
    case GridKey::kLeft:
    case GridKey::kRight:
    case GridKey::kUp:
    case GridKey::kDown:
    case GridKey::kTab:
    case GridKey::kShiftTab:
    case GridKey::kEnter:
    case GridKey::kShiftEnter:
      return true;
    default:
      return false;
  }
}

// How many events a move that ends something adds: the commit, and the
// selection when the cell changes.
std::size_t EventsOfEnding(const std::optional<CellPos> &target) {
  return target.has_value() ? 2 : 1;
}

}  // namespace

std::optional<PendingView> GridEditor::Pending() const {
  if (!pending_.has_value()) {
    return std::nullopt;
  }
  return PendingView{.text = pending_->text,
                     .by_typing = pending_->by_typing,
                     .in_linked_field = pending_->in_linked_field};
}

std::optional<CommitView> GridEditor::CommitText(CellPos cell) const {
  const auto found = std::ranges::find_if(
      commits_, [&](const Commit &commit) { return commit.cell == cell; });
  if (found == commits_.end()) {
    return std::nullopt;
  }
  return CommitView{.text = found->text, .after_input = found->after_input};
}

GridEvent &GridEditor::Emit(GridEffects &out, GridEventKind kind,
                            std::string text) {
  GridEvent &event = out.events.emplace_back();
  event.serial = ++serial_;
  event.kind = kind;
  event.cell = selected_;
  event.text = std::move(text);
  out.redraw = true;
  return event;
}

namespace {

// How a key of the editor moves the selection, down and across, if it does.
std::optional<std::pair<int, int>> StepOf(GridKey key) {
  switch (key) {
    case GridKey::kLeft:
    case GridKey::kShiftTab:
      return std::pair{0, -1};
    case GridKey::kRight:
    case GridKey::kTab:
      return std::pair{0, 1};
    case GridKey::kUp:
    case GridKey::kShiftEnter:
      return std::pair{-1, 0};
    case GridKey::kDown:
    case GridKey::kEnter:
      return std::pair{1, 0};
    default:
      return std::nullopt;
  }
}

}  // namespace

std::optional<CellPos> GridEditor::Target(GridKey key) const {
  const auto step = StepOf(key);
  if (!step) {
    return std::nullopt;
  }
  const std::int64_t row =
      static_cast<std::int64_t>(selected_.row) + step->first;
  const std::int64_t column =
      static_cast<std::int64_t>(selected_.column) + step->second;
  if (row < 0 || column < 0 || std::cmp_greater_equal(row, rows_) ||
      std::cmp_greater_equal(column, columns_)) {
    return std::nullopt;
  }
  return CellPos{.row = static_cast<std::uint32_t>(row),
                 .column = static_cast<std::uint32_t>(column)};
}

void GridEditor::Draw(CellPos cell, std::string text, bool after_input) {
  std::erase_if(commits_,
                [&](const Commit &commit) { return commit.cell == cell; });
  commits_.push_back(
      {.cell = cell, .text = std::move(text), .after_input = after_input});
}

void GridEditor::MoveTo(GridEffects &out, CellPos cell) {
  selected_ = cell;
  static_cast<void>(Emit(out, GridEventKind::kSelected));
  move_serial_ = serial_;
  out.reveal = true;
}

void GridEditor::CommitPending(GridEffects &out) {
  if (!pending_.has_value()) {
    return;
  }
  PendingEdit edit = std::move(*pending_);
  pending_.reset();
  GridEvent &event = Emit(out, GridEventKind::kCommitted, edit.text);
  event.after_input = !edit.by_typing;
  Draw(selected_, std::move(edit.text), !edit.by_typing);
}

void GridEditor::CommitOpen(GridEffects &out, std::string_view field_text) {
  open_.reset();
  out.focus = GridFocus::kGrid;
  static_cast<void>(
      Emit(out, GridEventKind::kCommitted, std::string(field_text)));
  Draw(selected_, std::string(field_text), false);
}

void GridEditor::EndAndMove(GridEffects &out, std::string_view field_text,
                            std::optional<CellPos> target) {
  if (open_.has_value()) {
    CommitOpen(out, field_text);
  } else {
    CommitPending(out);
  }
  if (target.has_value()) {
    MoveTo(out, *target);
  }
}

void GridEditor::ChangePending(GridEffects &out, const PendingEdit &pending) {
  static_cast<void>(Emit(out, GridEventKind::kPending, pending.text));
  pending_serial_ = serial_;
}

void GridEditor::KeyWhileIdle(GridEffects &out, GridKey key,
                              std::string_view text, std::size_t room) {
  if (room < 1) {
    return;
  }
  switch (key) {
    case GridKey::kText:
      if (!text.empty()) {
        const PendingEdit &started = pending_.emplace(
            PendingEdit{.text = std::string(Cut(text, kMaxPendingBytes)),
                        .by_typing = true,
                        .in_linked_field = false});
        ChangePending(out, started);
        start_serial_ = serial_;
      }
      break;
    case GridKey::kF2:
      pending_ = PendingEdit{};
      static_cast<void>(Emit(out, GridEventKind::kStartEdit));
      start_serial_ = serial_;
      break;
    case GridKey::kBackSpace:
    case GridKey::kDelete:
      static_cast<void>(Emit(out, GridEventKind::kCleared));
      break;
    default:
      if (const auto target = Target(key)) {
        MoveTo(out, *target);
      }
      break;
  }
}

void GridEditor::TypeWhilePending(GridEffects &out, PendingEdit &pending,
                                  std::string_view text, std::size_t room) {
  const std::string_view taken =
      Cut(text, kMaxPendingBytes - pending.text.size());
  if (!taken.empty() && room >= 1) {
    pending.text += taken;
    ChangePending(out, pending);
  }
}

void GridEditor::KeyWhilePending(GridEffects &out, PendingEdit &pending,
                                 GridKey key, std::string_view text,
                                 std::size_t room) {
  switch (key) {
    case GridKey::kText:
      TypeWhilePending(out, pending, text, room);
      break;
    case GridKey::kBackSpace:
      if (!pending.text.empty() && room >= 1) {
        PopCharacter(pending.text);
        ChangePending(out, pending);
      }
      break;
    case GridKey::kEscape:
      if (room >= 1) {
        pending_.reset();
        static_cast<void>(Emit(out, GridEventKind::kDropped));
        drop_serial_ = serial_;
      }
      break;
    default:
      if (IsMove(key)) {
        const auto target = Target(key);
        if (room >= EventsOfEnding(target)) {
          EndAndMove(out, {}, target);
        }
      }
      break;
  }
}

GridEffects GridEditor::Key(GridKey key, std::string_view text,
                            std::size_t room) {
  GridEffects out;
  if (open_.has_value()) {
    return out;
  }
  if (pending_.has_value()) {
    KeyWhilePending(out, *pending_, key, text, room);
  } else {
    KeyWhileIdle(out, key, text, room);
  }
  return out;
}

GridEffects GridEditor::Press(const scene::GridHit &hit, int count,
                              std::string_view field_text, std::size_t room) {
  GridEffects out;
  if (hit.kind != scene::GridHit::Kind::kCell) {
    // The press changes nothing, but a grid takes the focus on a press, and
    // an open edit keeps it.
    out.focus = open_.has_value() ? GridFocus::kNone : GridFocus::kGrid;
    return out;
  }
  if (hit.cell != selected_) {
    PressOther(out, hit.cell, field_text, room);
    return out;
  }
  if (open_.has_value()) {
    return out;
  }
  out.focus = GridFocus::kGrid;
  if (!pending_.has_value() && count == 2 && room >= 1) {
    pending_ = PendingEdit{};
    static_cast<void>(Emit(out, GridEventKind::kStartEdit));
    start_serial_ = serial_;
  }
  return out;
}

void GridEditor::PressOther(GridEffects &out, CellPos cell,
                            std::string_view field_text, std::size_t room) {
  const bool ends = open_.has_value() || pending_.has_value();
  if (room < (ends ? 2U : 1U)) {
    return;
  }
  if (ends) {
    EndAndMove(out, field_text, std::nullopt);
  }
  MoveTo(out, cell);
  out.focus = GridFocus::kGrid;
}

GridEffects GridEditor::LinkedFieldPressed(std::size_t room) {
  GridEffects out;
  if (open_.has_value() || room < 1) {
    return out;
  }
  if (!pending_.has_value()) {
    pending_ = PendingEdit{};
  }
  pending_->in_linked_field = true;
  GridEvent &event = Emit(out, GridEventKind::kStartEdit);
  event.in_linked_field = true;
  start_serial_ = serial_;
  out.focus = GridFocus::kGrid;
  return out;
}

GridEffects GridEditor::EditKey(GridKey key, std::string_view field_text,
                                std::size_t room) {
  GridEffects out;
  if (!open_.has_value()) {
    return out;
  }
  if (key == GridKey::kEscape) {
    if (room >= 1) {
      open_.reset();
      out.focus = GridFocus::kGrid;
      static_cast<void>(Emit(out, GridEventKind::kCancelled));
    }
    return out;
  }
  // Left and Right move the field's caret.
  if (!IsMove(key) || key == GridKey::kLeft || key == GridKey::kRight) {
    return out;
  }
  const auto target = Target(key);
  if (room >= EventsOfEnding(target)) {
    EndAndMove(out, field_text, target);
  }
  return out;
}

GridEffects GridEditor::FieldPressed(GridField field) {
  GridEffects out;
  if (open_.has_value()) {
    out.focus = field == GridField::kLinkedField ? GridFocus::kLinkedField
                                                 : GridFocus::kCellEditor;
  }
  return out;
}

GridEffects GridEditor::Select(CellPos cell, std::uint32_t seen) {
  GridEffects out;
  const std::uint32_t latest =
      std::max({move_serial_, start_serial_, pending_serial_});
  if (open_.has_value() || latest > seen || cell.row >= rows_ ||
      cell.column >= columns_) {
    return out;
  }
  if (pending_.has_value()) {
    pending_.reset();
    static_cast<void>(Emit(out, GridEventKind::kDropped));
    drop_serial_ = serial_;
  }
  selected_ = cell;
  out.reveal = true;
  out.redraw = true;
  return out;
}

std::optional<OpenedEdit> GridEditor::OpenEdit(CellPos cell, GridField field,
                                               std::string_view text,
                                               std::uint32_t seen,
                                               bool linked_usable) {
  if (open_.has_value() || cell != selected_ || move_serial_ > seen ||
      drop_serial_ > seen) {
    return std::nullopt;
  }
  OpenedEdit opened;
  opened.text = std::string(Cut(text, kMaxPendingBytes));
  if (pending_.has_value()) {
    opened.text += Cut(pending_->text, kMaxPendingBytes - opened.text.size());
    // A press on the linked field during the pending edit, which the app
    // hadn't seen when it asked for the cell editor, opens it in the linked
    // field.
    if (pending_->in_linked_field && linked_usable) {
      field = GridField::kLinkedField;
    }
    pending_.reset();
  }
  opened.field = field;
  open_ = field;
  opened.effects.focus = field == GridField::kLinkedField
                             ? GridFocus::kLinkedField
                             : GridFocus::kCellEditor;
  Emit(opened.effects, GridEventKind::kOpened).in_linked_field =
      field == GridField::kLinkedField;
  return opened;
}

GridEffects GridEditor::EndEdit(std::string_view field_text) {
  GridEffects out;
  if (open_.has_value()) {
    CommitOpen(out, field_text);
  }
  return out;
}

void GridEditor::CellsSet(std::span<const CellPos> cells) {
  std::erase_if(commits_, [&](const Commit &commit) {
    return std::ranges::find(cells, commit.cell) != cells.end();
  });
}

void GridEditor::Resize(std::uint32_t rows, std::uint32_t columns) {
  rows_ = rows;
  columns_ = columns;
  selected_.row = std::min(selected_.row, rows - 1);
  selected_.column = std::min(selected_.column, columns - 1);
  std::erase_if(commits_, [&](const Commit &commit) {
    return commit.cell.row >= rows || commit.cell.column >= columns;
  });
}

}  // namespace solibre::display
