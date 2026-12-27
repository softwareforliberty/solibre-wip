#include "text_input.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "area_copy.h"
#include "area_pending.h"
#include "scene/area_editor.h"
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

}  // namespace solibre::toolkit::detail
