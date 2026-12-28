#include "text_input.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "area_copy.h"
#include "area_pending.h"
#include "drawing/geometry.h"
#include "field_model.h"
#include "scene/area_editor.h"
#include "scene/area_lines.h"
#include "scene/field_editor.h"
#include "scene/text_keys.h"
#include "scene/text_rope.h"
#include "typing_record.h"
#include "typing_steps.h"

namespace solibre::toolkit::detail {

namespace {

namespace scene = display::scene;

std::string BytesOf(const scene::TextRope &rope, std::size_t start,
                    std::size_t end) {
  std::string bytes;
  rope.ForEachChunk(start, end,
                    [&bytes](std::string_view piece) { bytes.append(piece); });
  return bytes;
}

constexpr std::int64_t kMicros = 1000;

/// R46: how many inputs wait for the layout.
constexpr std::size_t kMaxWaiting = 1024;

/// The bytes `[start, old_end)` of the old text that became
/// `[start, new_end)` of the new.
struct Diff {
  std::size_t start = 0;
  std::size_t old_end = 0;
  std::size_t new_end = 0;
};

bool IsContinuation(char byte) {
  constexpr unsigned kMask = 0xC0;
  constexpr unsigned kMarker = 0x80;
  return (static_cast<unsigned char>(byte) & kMask) == kMarker;
}

/// Whether `text` has a code point's first byte, or its end, at `at`.
bool OnBoundary(std::string_view text, std::size_t at) {
  return at >= text.size() || !IsContinuation(text[at]);
}

/// How many bytes, at most `room`, both texts end with, on code points.
std::size_t SharedTail(std::string_view before, std::string_view after,
                       std::size_t room) {
  std::size_t tail = 0;
  while (tail < room &&
         before[before.size() - 1 - tail] == after[after.size() - 1 - tail]) {
    tail += 1;
  }
  while (tail > 0 && !(OnBoundary(before, before.size() - tail) &&
                       OnBoundary(after, after.size() - tail))) {
    tail -= 1;
  }
  return tail;
}

/// What differs between `before` and `after`, found from both ends, the start
/// no later than `limit` (the selection's start, so that typing a letter
/// after the same letter is an insertion at the caret) and on code points.
Diff DiffOf(std::string_view before, std::string_view after,
            std::size_t limit) {
  const std::size_t most = std::min({before.size(), after.size(), limit});
  std::size_t start = 0;
  while (start < most && before[start] == after[start]) {
    start += 1;
  }
  while (start > 0 &&
         !(OnBoundary(before, start) && OnBoundary(after, start))) {
    start -= 1;
  }
  const std::size_t tail =
      SharedTail(before, after, std::min(before.size(), after.size()) - start);
  return Diff{.start = start,
              .old_end = before.size() - tail,
              .new_end = after.size() - tail};
}

}  // namespace

void TextInput::AddArea(const FieldKey &area, AreaCopy &copy,
                        AreaPending &pending, AreaGeometry &geometry) {
  RemoveArea(area);
  areas_.push_back(Area{.key = area,
                        .copy = &copy,
                        .pending = &pending,
                        .geometry = &geometry,
                        .editor = std::make_unique<display::AreaEditor>()});
}

bool TextInput::Submit(Work work) {
  if (waiting_.empty()) {
    if (const std::optional<bool> done = work()) {
      return *done;
    }
  }
  if (waiting_.size() < kMaxWaiting) {
    waiting_.push_back(std::move(work));
  }
  return false;
}

void TextInput::Resume() {
  while (!waiting_.empty() && waiting_.front()().has_value()) {
    waiting_.pop_front();
  }
}

void TextInput::RemoveArea(const FieldKey &area) {
  std::erase_if(areas_, [&area](const Area &one) { return one.key == area; });
}

TextInput::Area *TextInput::Find(const FieldKey &area) {
  const auto found = std::ranges::find_if(
      areas_, [&area](const Area &one) { return one.key == area; });
  return found == areas_.end() ? nullptr : &*found;
}

void TextInput::Sync(Area &held) {
  if (held.editor->Caret() != held.copy->Caret() ||
      held.editor->Anchor() != held.copy->Anchor()) {
    held.editor->Select(held.copy->Anchor(), held.copy->Caret());
  }
}

bool TextInput::Type(const FieldKey &area, std::string_view typed,
                     std::int64_t time) {
  return Submit([this, area, text = std::string(typed), time] {
    return InArea(
        area,
        [&text, time](Area &held, const scene::TextRope &rope,
                      display::AreaLines & /*lines*/) {
          return held.editor->Insert(text, time * kMicros, rope);
        },
        time);
  });
}

std::optional<bool> TextInput::InArea(const FieldKey &area,
                                      const AreaAction &act,
                                      std::int64_t time) {
  Area *held = Find(area);
  if (held == nullptr) {
    return false;
  }
  const scene::TextRope before = held->copy->Body()->Rope();
  const auto lines = held->geometry->Lines(before);
  if (!lines) {
    return std::nullopt;
  }
  const std::size_t caret_before = held->copy->Caret();
  const std::size_t anchor_before = held->copy->Anchor();
  Sync(*held);
  const auto made = act(*held, before, *lines);
  return AreaEdited(*held, made, before, caret_before, anchor_before, time);
}

display::PointF TextInput::PointOf(const Area &held, display::AreaLines &lines,
                                   const AreaPoint &at) {
  const std::size_t paragraph =
      std::min(held.pending->MapForward(at.serial, at.paragraph), lines.Size());
  return {at.x, lines.PlaceOf(paragraph).top + at.y};
}

bool TextInput::KeyInArea(const FieldKey &area, display::TextCommand command,
                          bool shift, std::int64_t time) {
  // The undo stack undoes and redoes, not the area's own history.
  if (command == display::TextCommand::kUndo ||
      command == display::TextCommand::kRedo) {
    return false;
  }
  return Submit([this, area, command, shift, time] {
    return InArea(
        area,
        [command, shift, time](Area &held, const scene::TextRope &rope,
                               display::AreaLines &lines) {
          return held.editor->Key(command, shift, time * kMicros, rope, lines,
                                  held.geometry->ViewHeight());
        },
        time);
  });
}

bool TextInput::PressInArea(const FieldKey &area, const AreaPoint &at,
                            bool shift, std::int64_t time) {
  return Submit([this, area, at, shift, time] {
    return InArea(
        area,
        [at, shift, time](Area &held, const scene::TextRope & /*rope*/,
                          display::AreaLines &lines) {
          held.editor->PressAt(PointOf(held, lines, at), shift, time * kMicros,
                               held.geometry->Scale(), lines);
          return std::optional<display::AreaChange>();
        },
        time);
  });
}

bool TextInput::DragInArea(const FieldKey &area, const AreaPoint &at,
                           std::int64_t time) {
  return Submit([this, area, at, time] {
    return InArea(
        area,
        [at](Area &held, const scene::TextRope &rope,
             display::AreaLines &lines) {
          held.editor->DragTo(PointOf(held, lines, at),
                              held.geometry->ViewTop(rope),
                              held.geometry->ViewHeight(), lines);
          return std::optional<display::AreaChange>();
        },
        time);
  });
}

bool TextInput::ReleaseInArea(const FieldKey &area) {
  return Submit([this, area]() -> std::optional<bool> {
    Area *held = Find(area);
    if (held == nullptr) {
      return false;
    }
    held->editor->Release();
    return true;
  });
}

bool TextInput::AreaEdited(Area &held,
                           const std::optional<display::AreaChange> &made,
                           const scene::TextRope &before,
                           std::size_t caret_before, std::size_t anchor_before,
                           std::int64_t time) {
  const FieldKey area = held.key;
  if (!made) {
    const std::size_t caret = held.editor->Caret();
    const std::size_t anchor = held.editor->Anchor();
    if (caret == caret_before && anchor == anchor_before) {
      return false;
    }
    held.copy->SetSelection(caret, anchor);
    out_->SetCaret(area, caret, anchor);
    return true;
  }
  const std::string removed = BytesOf(before, made->start, made->end);
  const std::string inserted =
      BytesOf(made->inserted, 0, made->inserted.Size());
  const TextChange change{.start = made->start,
                          .removed = removed,
                          .inserted = inserted,
                          .caret_before = caret_before,
                          .anchor_before = anchor_before,
                          .caret_after = held.editor->Caret(),
                          .anchor_after = held.editor->Anchor()};
  if (!held.copy->ApplyChange(change, false)) {
    return false;
  }
  // The copy counts the serials: a set of the app's took one too.
  const std::uint32_t after = held.copy->Serial();
  const std::uint32_t serial = held.copy->NextSerial();
  held.pending->Changed(serial, after, before, made->start, made->end,
                        inserted.size());
  // A step the stack cannot hold is lost; the text stays as typed.
  [[maybe_unused]] const bool kept = steps_->OnEdit(area, change, serial, time);
  out_->ChangeArea(area, AreaChangeOut{.serial = serial,
                                       .after = after,
                                       .start = made->start,
                                       .end = made->end,
                                       .text = inserted,
                                       .caret = change.caret_after,
                                       .anchor = change.anchor_after});
  return true;
}

void TextInput::AddField(const FieldKey &field, FieldModel &model,
                         FieldLayouts &layouts, std::uint16_t max_length) {
  RemoveField(field);
  fields_.push_back(
      Field{.key = field,
            .model = &model,
            .layouts = &layouts,
            .max_length = max_length,
            .editor = std::make_unique<display::FieldEditor>(model.text.size()),
            .serial = 0});
}

void TextInput::RemoveField(const FieldKey &field) {
  const auto gone = std::erase_if(
      fields_, [&field](const Field &one) { return one.key == field; });
  if (gone > 0) {
    steps_->Forget(field);
  }
}

void TextInput::LimitField(const FieldKey &field, std::uint16_t max_length) {
  if (Field *held = FindField(field)) {
    held->max_length = max_length;
  }
}

TextInput::Field *TextInput::FindField(const FieldKey &field) {
  const auto found = std::ranges::find_if(
      fields_, [&field](const Field &one) { return one.key == field; });
  return found == fields_.end() ? nullptr : &*found;
}

bool TextInput::Edited(Field &held, const std::optional<std::string> &next,
                       std::size_t caret_before, std::size_t anchor_before,
                       std::int64_t time) {
  FieldModel &model = *held.model;
  const std::size_t caret = held.editor->Caret();
  const std::size_t anchor = held.editor->Anchor();
  if (!next || *next == model.text) {
    if (caret == caret_before && anchor == anchor_before) {
      return false;
    }
    model.caret = caret;
    model.anchor = anchor;
    out_->SetField(held.key, model.text, caret, anchor);
    return true;
  }
  const Diff diff =
      DiffOf(model.text, *next, std::min(caret_before, anchor_before));
  const std::string removed =
      model.text.substr(diff.start, diff.old_end - diff.start);
  const std::string inserted =
      next->substr(diff.start, diff.new_end - diff.start);
  const TextChange change{.start = diff.start,
                          .removed = removed,
                          .inserted = inserted,
                          .caret_before = caret_before,
                          .anchor_before = anchor_before,
                          .caret_after = caret,
                          .anchor_after = anchor};
  model.text = *next;
  model.caret = caret;
  model.anchor = anchor;
  held.serial += 1;
  // A step the stack cannot hold is lost; the text stays as typed.
  [[maybe_unused]] const bool kept =
      steps_->OnEdit(held.key, change, held.serial, time);
  out_->SetField(held.key, model.text, caret, anchor);
  return true;
}

std::optional<bool> TextInput::InField(const FieldKey &field,
                                       const FieldAction &act,
                                       std::int64_t time) {
  Field *held = FindField(field);
  if (held == nullptr) {
    return false;
  }
  const auto layout = held->layouts->Lay(field, held->model->text);
  if (!layout) {
    return std::nullopt;
  }
  const display::FieldView view{held->model->text, layout.get(),
                                held->layouts->Scale()};
  // The model moved under the editor when the app set the text or undid a
  // step: the edit starts from the model's caret.
  if (held->editor->Caret() != held->model->caret ||
      held->editor->Anchor() != held->model->anchor) {
    held->editor->Select(held->model->caret, held->model->anchor, view);
  }
  const std::size_t caret = held->editor->Caret();
  const std::size_t anchor = held->editor->Anchor();
  return Edited(*held, act(*held, view), caret, anchor, time);
}

bool TextInput::PressInField(const FieldKey &field, double x, bool shift,
                             std::int64_t time) {
  return Submit([this, field, x, shift, time] {
    return InField(
        field,
        [x, shift, time](Field &held, const display::FieldView &view) {
          held.editor->PressAt(x, shift, time * kMicros, view);
          return std::optional<std::string>();
        },
        time);
  });
}

bool TextInput::DragInField(const FieldKey &field, double x,
                            std::int64_t time) {
  return Submit([this, field, x, time] {
    return InField(
        field,
        [x](Field &held, const display::FieldView &view) {
          held.editor->DragTo(x, view);
          return std::optional<std::string>();
        },
        time);
  });
}

bool TextInput::TypeInField(const FieldKey &field, std::string_view typed,
                            std::int64_t time) {
  return Submit([this, field, text = std::string(typed), time] {
    return InField(
        field,
        [&text, time](Field &held, const display::FieldView &view) {
          return held.editor->Insert(text, held.max_length, view,
                                     time * kMicros);
        },
        time);
  });
}

bool TextInput::KeyInField(const FieldKey &field, display::TextCommand command,
                           bool shift, std::int64_t time) {
  // The undo stack undoes and redoes, not the field's own history.
  if (command == display::TextCommand::kUndo ||
      command == display::TextCommand::kRedo) {
    return false;
  }
  return Submit([this, field, command, shift, time] {
    return InField(
        field,
        [command, shift, time](Field &held, const display::FieldView &view) {
          return held.editor->Key(command, shift, view, time * kMicros);
        },
        time);
  });
}

bool TextInput::Enter(const FieldKey &field) {
  if (FindField(field) == nullptr) {
    return false;
  }
  out_->Submitted(field);
  return true;
}

void TextInput::FieldFocusLost(const FieldKey &field) { steps_->Forget(field); }

}  // namespace solibre::toolkit::detail
