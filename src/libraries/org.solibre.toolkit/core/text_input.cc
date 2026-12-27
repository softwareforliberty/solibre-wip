#include "text_input.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "area_copy.h"
#include "area_pending.h"
#include "field_model.h"
#include "scene/area_editor.h"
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
                        AreaPending &pending) {
  RemoveArea(area);
  areas_.push_back(Area{.key = area,
                        .copy = &copy,
                        .pending = &pending,
                        .editor = std::make_unique<display::AreaEditor>(),
                        .serial = 0});
}

void TextInput::RemoveArea(const FieldKey &area) {
  std::erase_if(areas_, [&area](const Area &one) { return one.key == area; });
}

TextInput::Area *TextInput::Find(const FieldKey &area) {
  const auto found = std::ranges::find_if(
      areas_, [&area](const Area &one) { return one.key == area; });
  return found == areas_.end() ? nullptr : &*found;
}

bool TextInput::Type(const FieldKey &area, std::string_view typed,
                     std::int64_t time) {
  Area *held = Find(area);
  if (held == nullptr) {
    return false;
  }
  const scene::TextRope before = held->copy->Body()->Rope();
  const std::size_t caret_before = held->copy->Caret();
  const std::size_t anchor_before = held->copy->Anchor();
  held->editor->Select(anchor_before, caret_before);
  const auto made = held->editor->Insert(typed, time, before);
  if (!made) {
    return false;
  }
  const std::string removed = BytesOf(before, made->start, made->end);
  const std::string inserted =
      BytesOf(made->inserted, 0, made->inserted.Size());
  const TextChange change{.start = made->start,
                          .removed = removed,
                          .inserted = inserted,
                          .caret_before = caret_before,
                          .anchor_before = anchor_before,
                          .caret_after = held->editor->Caret(),
                          .anchor_after = held->editor->Anchor()};
  if (!held->copy->ApplyChange(change, false)) {
    return false;
  }
  const std::uint32_t after = held->serial;
  held->serial += 1;
  held->pending->Changed(held->serial, after, before, made->start, made->end,
                         inserted.size());
  // A step the stack cannot hold is lost; the text stays as typed.
  [[maybe_unused]] const bool kept =
      steps_->OnEdit(area, change, held->serial, time);
  out_->ChangeArea(area, AreaChangeOut{.serial = held->serial,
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

bool TextInput::Drive(const FieldKey &field,
                      std::optional<display::TextCommand> command, bool shift,
                      std::string_view typed, std::int64_t time) {
  Field *held = FindField(field);
  if (held == nullptr) {
    return false;
  }
  const auto layout = held->layouts->Lay(field, held->model->text);
  if (!layout) {
    return false;
  }
  const display::FieldView view{held->model->text, layout.get(),
                                held->layouts->Scale()};
  const std::size_t caret = held->editor->Caret();
  const std::size_t anchor = held->editor->Anchor();
  const auto next =
      command
          ? held->editor->Key(*command, shift, view, time * kMicros)
          : held->editor->Insert(typed, held->max_length, view, time * kMicros);
  return Edited(*held, next, caret, anchor, time);
}

bool TextInput::TypeInField(const FieldKey &field, std::string_view typed,
                            std::int64_t time) {
  return Drive(field, std::nullopt, false, typed, time);
}

bool TextInput::KeyInField(const FieldKey &field, display::TextCommand command,
                           bool shift, std::int64_t time) {
  // The undo stack undoes and redoes, not the field's own history.
  if (command == display::TextCommand::kUndo ||
      command == display::TextCommand::kRedo) {
    return false;
  }
  return Drive(field, command, shift, {}, time);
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
