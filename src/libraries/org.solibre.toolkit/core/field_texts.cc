#include "field_texts.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include <solibre/toolkit/types.h>

#include "area_copy.h"
#include "area_out.h"
#include "area_pending.h"
#include "area_text_body.h"
#include "area_view.h"
#include "events.h"
#include "field_model.h"
#include "node_state.h"
#include "protocol/app.h"
#include "scene/keysyms.h"
#include "scene/printable.h"
#include "scene/rules.h"
#include "scene/text_layout.h"
#include "scene/text_rope.h"
#include "scene/theme_fonts.h"
#include "text_input.h"
#include "text_keys.h"
#include "typing_record.h"
#include "typing_steps.h"

namespace solibre::toolkit::detail {

namespace {

// The bits of an `app` event's modifiers: 1 Super, 2 Shift, 4 Alt, 8 Ctrl.
constexpr std::uint8_t kSuperBit = 1;
constexpr std::uint8_t kShiftBit = 2;
constexpr std::uint8_t kAltBit = 4;
constexpr std::uint8_t kControlBit = 8;

display::Modifiers ModifiersOf(std::uint8_t modifiers) {
  return {.shift = (modifiers & kShiftBit) != 0,
          .control = (modifiers & kControlBit) != 0,
          .super = (modifiers & kSuperBit) != 0,
          .alt = (modifiers & kAltBit) != 0};
}

bool IsEnter(std::uint32_t keysym) {
  return keysym == display::keysym::kReturn ||
         keysym == display::keysym::kKeypadEnter;
}

// Puts `change` on a field's model, or takes it off when `reverse`: false
// when the change does not fit the text.
bool ApplyToField(FieldModel &model, const TextChange &change, bool reverse) {
  // Applied, the change turns `removed` into `inserted`; reversed, back.
  const std::string_view taken = reverse ? change.inserted : change.removed;
  const std::string_view given = reverse ? change.removed : change.inserted;
  if (change.start > model.text.size() ||
      taken.size() > model.text.size() - change.start) {
    return false;
  }
  model.text.replace(change.start, taken.size(), given);
  model.caret = reverse ? change.caret_before : change.caret_after;
  model.anchor = reverse ? change.anchor_before : change.anchor_after;
  return true;
}

}  // namespace

NodeState *FieldTexts::FieldNode(const FieldKey &field) const {
  const auto window = windows_->find(field.window);
  if (window == windows_->end()) {
    return nullptr;
  }
  NodeState *node = window->second->Find(field.node);
  return node != nullptr && node->NodeKind() == display::scene::Kind::kField
             ? node
             : nullptr;
}

NodeState *FieldTexts::AreaNode(const FieldKey &area) const {
  const auto window = windows_->find(area.window);
  if (window == windows_->end()) {
    return nullptr;
  }
  NodeState *node = window->second->Find(area.node);
  return node != nullptr && node->NodeKind() == display::scene::Kind::kTextArea
             ? node
             : nullptr;
}

NodeState *FieldTexts::TextNode(const FieldKey &field) const {
  NodeState *node = FieldNode(field);
  return node != nullptr ? node : AreaNode(field);
}

NodeState *FieldTexts::ReadyArea(const FieldKey &area) {
  NodeState *node = AreaNode(area);
  const auto held = std::ranges::find_if(
      areas_, [&area](const HeldArea &one) { return one.area == area; });
  if (node == nullptr) {
    if (held != areas_.end()) {
      input_.RemoveArea(area);
      areas_.erase(held);
    }
    return nullptr;
  }
  AreaCopy &copy = *node->Area();
  HeldArea *now = held == areas_.end() ? nullptr : &*held;
  // A text the editor and the kept texts knew nothing of (a set the worker
  // took, a new session) starts them again.
  if (now == nullptr || now->copy != &copy || now->epoch != copy.Epoch()) {
    if (now == nullptr) {
      now = &areas_.emplace_back();
      now->area = area;
      now->view = std::make_unique<AreaView>(*layouts_, 0);
    }
    now->copy = &copy;
    now->epoch = copy.Epoch();
    now->pending = std::make_unique<AreaPending>();
    input_.AddArea(area, copy, *now->pending, *now->view);
  }
  if (layouts_->Ready()) {
    now->view->SetFont(
        display::ResolveFont(layouts_->Theme(), node->Props().font));
  }
  return node;
}

std::size_t FieldTexts::KeptChanges(const FieldKey &area) const {
  const auto held = std::ranges::find_if(
      areas_, [&area](const HeldArea &one) { return one.area == area; });
  return held == areas_.end() ? 0 : held->pending->Count();
}

std::size_t FieldTexts::TopParagraph(const FieldKey &area) const {
  const auto held = std::ranges::find_if(
      areas_, [&area](const HeldArea &one) { return one.area == area; });
  return held == areas_.end() ? 0 : held->view->TopParagraph();
}

NodeState *FieldTexts::Ready(const FieldKey &field) {
  NodeState *node = FieldNode(field);
  const auto held = std::ranges::find_if(
      registered_,
      [&field](const Registered &one) { return one.field == field; });
  if (node == nullptr) {
    if (held != registered_.end()) {
      input_.RemoveField(field);
      registered_.erase(held);
    }
    return nullptr;
  }
  FieldModel &model = *node->Model();
  const std::uint16_t max_length = node->Props().max_length;
  if (held == registered_.end() || held->model != &model) {
    input_.AddField(field, model, *this, max_length);
    if (held == registered_.end()) {
      registered_.push_back(
          {.field = field, .model = &model, .max_length = max_length});
    } else {
      *held = {.field = field, .model = &model, .max_length = max_length};
    }
  } else if (held->max_length != max_length) {
    input_.LimitField(field, max_length);
    held->max_length = max_length;
  }
  return node;
}

void FieldTexts::Left(const FieldKey &field) {
  const auto held = std::ranges::find_if(
      registered_,
      [&field](const Registered &one) { return one.field == field; });
  if (held != registered_.end()) {
    input_.RemoveField(field);
    registered_.erase(held);
  }
  const auto area = std::ranges::find_if(
      areas_, [&field](const HeldArea &one) { return one.area == field; });
  if (area != areas_.end()) {
    input_.RemoveArea(field);
    areas_.erase(area);
    // Whatever stack of its own the area had goes with it.
    own_->OwnStackGone(field);
  }
}

void FieldTexts::WindowGone(std::uint32_t window) {
  std::vector<FieldKey> gone;
  for (const Registered &one : registered_) {
    if (one.field.window == window) {
      gone.push_back(one.field);
    }
  }
  for (const HeldArea &one : areas_) {
    if (one.area.window == window) {
      gone.push_back(one.area);
    }
  }
  for (const FieldKey &field : gone) {
    Left(field);
  }
}

void FieldTexts::CommandKey(const FieldKey &field, const NodeState &node,
                            display::TextCommand command, bool shift,
                            std::int64_t time) {
  if (command == display::TextCommand::kUndo ||
      command == display::TextCommand::kRedo) {
    // The stack undoes: the window's for a field that joins it, else the
    // field's own.
    StackOf(field).UndoAsked(command == display::TextCommand::kRedo);
    return;
  }
  [[maybe_unused]] const bool changed =
      node.NodeKind() == display::scene::Kind::kTextArea
          ? input_.KeyInArea(field, command, shift, time)
          : input_.KeyInField(field, command, shift, time);
}

bool FieldTexts::AreaKey(const FieldKey &area, const NodeState &node,
                         const display::protocol::app::Key &key) {
  const display::Modifiers held = ModifiersOf(key.modifiers);
  const auto time = static_cast<std::int64_t>(key.time);
  if (const auto command = display::TextCommandOf(key.keysym, held,
                                                  display::TextTarget::kArea)) {
    CommandKey(area, node, *command, held.shift, time);
    return true;
  }
  if (held.control || held.super || held.alt) {
    return false;
  }
  std::string_view typed = key.text;
  if (IsEnter(key.keysym)) {
    typed = "\n";
  } else if (key.keysym == display::keysym::kTab) {
    typed = "\t";
  } else if (!display::IsPrintable(key.text)) {
    return false;
  }
  [[maybe_unused]] const bool changed = input_.Type(area, typed, time);
  return true;
}

bool FieldTexts::Key(const FieldKey &field,
                     const display::protocol::app::Key &key) {
  if (const NodeState *area = ReadyArea(field)) {
    return AreaKey(field, *area, key);
  }
  const NodeState *node = Ready(field);
  if (node == nullptr) {
    return false;
  }
  if (IsEnter(key.keysym)) {
    return input_.Enter(field);
  }
  const display::Modifiers held = ModifiersOf(key.modifiers);
  const auto time = static_cast<std::int64_t>(key.time);
  if (const auto command = display::TextCommandOf(
          key.keysym, held, display::TextTarget::kField)) {
    CommandKey(field, *node, *command, held.shift, time);
    return true;
  }
  if (!held.control && !held.super && !held.alt &&
      display::IsPrintable(key.text)) {
    [[maybe_unused]] const bool changed =
        input_.TypeInField(field, key.text, time);
    return true;
  }
  return false;
}

void FieldTexts::Pointer(const FieldKey &field,
                         const display::protocol::app::TextPointer &pointer) {
  if (ReadyArea(field) != nullptr) {
    AreaPointer(field, pointer);
    return;
  }
  if (Ready(field) == nullptr) {
    return;
  }
  const double x = pointer.x;
  const auto time = static_cast<std::int64_t>(pointer.time);
  switch (pointer.kind) {
    case display::protocol::app::TextPointerKind::kPress: {
      [[maybe_unused]] const bool pressed = input_.PressInField(
          field, x, (pointer.modifiers & kShiftBit) != 0, time);
      break;
    }
    case display::protocol::app::TextPointerKind::kDrag: {
      [[maybe_unused]] const bool dragged = input_.DragInField(field, x, time);
      break;
    }
    case display::protocol::app::TextPointerKind::kRelease:
      break;
  }
}

void FieldTexts::AreaPointer(
    const FieldKey &area, const display::protocol::app::TextPointer &pointer) {
  const AreaPoint at{.serial = pointer.serial,
                     .paragraph = pointer.paragraph,
                     .x = static_cast<double>(pointer.x),
                     .y = static_cast<double>(pointer.y)};
  const auto time = static_cast<std::int64_t>(pointer.time);
  switch (pointer.kind) {
    case display::protocol::app::TextPointerKind::kPress: {
      [[maybe_unused]] const bool pressed = input_.PressInArea(
          area, at, (pointer.modifiers & kShiftBit) != 0, time);
      break;
    }
    case display::protocol::app::TextPointerKind::kDrag: {
      [[maybe_unused]] const bool dragged = input_.DragInArea(area, at, time);
      break;
    }
    case display::protocol::app::TextPointerKind::kRelease: {
      [[maybe_unused]] const bool released = input_.ReleaseInArea(area);
      break;
    }
  }
}

void FieldTexts::Focus(const FieldKey &field, bool focused) {
  if (focused) {
    return;
  }
  if (FieldNode(field) != nullptr) {
    input_.FieldFocusLost(field);
  } else if (AreaNode(field) != nullptr) {
    // The typing run of the area ends with its focus (R40).
    Forget(field);
  }
}

void FieldTexts::Viewport(
    const FieldKey &field,
    const display::protocol::app::TextViewport &viewport) {
  // A field's text is one line: its view needs no size from the worker.
  if (ReadyArea(field) == nullptr) {
    return;
  }
  const auto held = std::ranges::find_if(
      areas_, [&field](const HeldArea &one) { return one.area == field; });
  // The top paragraph is a byte of the text of `serial`: it moves with the
  // changes made after it that the worker has not answered yet (R40).
  const std::size_t top = held->pending->MapForward(
      viewport.serial, static_cast<std::size_t>(viewport.top_paragraph));
  held->view->SetViewport(viewport.width, viewport.height, top, viewport.top_y);
}

void FieldTexts::AreaSet(const FieldKey &area, std::uint32_t serial) {
  const auto held = std::ranges::find_if(
      areas_, [&area](const HeldArea &one) { return one.area == area; });
  if (held != areas_.end()) {
    held->pending->Set(serial);
  }
}

void FieldTexts::AreaRefused(const FieldKey &area, std::uint32_t serial) {
  const auto held = std::ranges::find_if(
      areas_, [&area](const HeldArea &one) { return one.area == area; });
  const NodeState *node = AreaNode(area);
  if (held == areas_.end() || node == nullptr) {
    return;
  }
  const auto refusal = held->pending->Refused(serial);
  if (!refusal) {
    return;
  }
  node->Area()->PutBack(refusal->text, refusal->serial);
  Dropped(area, refusal->serial);
  node->Events()->AreaRefused(AreaRefusal::kNoMemory);
}

void FieldTexts::Apply(const FieldKey &field, const TextChange &change,
                       bool reverse) {
  NodeState *node = FieldNode(field);
  if (node != nullptr) {
    if (ApplyToField(*node->Model(), change, reverse)) {
      Follow(field);
    }
    return;
  }
  if (ReadyArea(field) != nullptr) {
    ApplyToArea(field, change, reverse);
  }
}

void FieldTexts::ApplyToArea(const FieldKey &area, const TextChange &change,
                             bool reverse) {
  const auto held = std::ranges::find_if(
      areas_, [&area](const HeldArea &one) { return one.area == area; });
  AreaCopy &copy = *AreaNode(area)->Area();
  const std::string_view taken = reverse ? change.inserted : change.removed;
  const std::string_view put = reverse ? change.removed : change.inserted;
  const display::scene::TextRope before = copy.Body()->Rope();
  const std::size_t start = std::min(change.start, before.Size());
  const std::size_t end = std::min(start + taken.size(), before.Size());
  if (!copy.ApplyChange(change, reverse)) {
    return;
  }
  // A reversal is a new change of the text, made on the one before it.
  const std::uint32_t after = copy.Serial();
  const std::uint32_t serial = copy.NextSerial();
  held->pending->Changed(serial, after, before, start, end, put.size());
  ChangeArea(area, AreaChangeOut{.serial = serial,
                                 .after = after,
                                 .start = start,
                                 .end = end,
                                 .text = put,
                                 .caret = copy.Caret(),
                                 .anchor = copy.Anchor()});
}

void FieldTexts::ChangeArea(const FieldKey &area, const AreaChangeOut &change) {
  NodeState *node = AreaNode(area);
  if (node == nullptr) {
    return;
  }
  node->QueueAreaOut(AreaOut{.change = true,
                             .serial = change.serial,
                             .after = change.after,
                             .start = change.start,
                             .end = change.end,
                             .text = std::string(change.text),
                             .caret = change.caret,
                             .anchor = change.anchor});
  if (node->Events() == nullptr) {
    return;
  }
  // The copy has the change; the app hears what it put in the text.
  const auto inserted = display::scene::TextRope::FromBytes(
      change.text, node->Area()->Allocator());
  if (inserted) {
    node->Events()->AreaEdited(AppliedEdit{
        .start = change.start,
        .end = change.end,
        .inserted = std::make_shared<const AreaTextBody>(*inserted)});
  }
  ReportCaret(area);
}

void FieldTexts::ReportCaret(const FieldKey &area) {
  // A handler may have removed its area: the node is found again.
  if (const NodeState *node = AreaNode(area);
      node != nullptr && node->Events() != nullptr) {
    node->Events()->AreaCaret(node->Area()->Report());
  }
}

void FieldTexts::SetCaret(const FieldKey &area, std::size_t caret,
                          std::size_t anchor) {
  if (NodeState *node = AreaNode(area)) {
    node->QueueAreaOut(AreaOut{.change = false,
                               .serial = 0,
                               .after = 0,
                               .start = 0,
                               .end = 0,
                               .text = {},
                               .caret = caret,
                               .anchor = anchor});
    ReportCaret(area);
  }
}

void FieldTexts::SetField(const FieldKey &field, std::string_view /*text*/,
                          std::size_t /*caret*/, std::size_t /*anchor*/) {
  Follow(field);
}

void FieldTexts::Submitted(const FieldKey &field) {
  if (const NodeState *node = FieldNode(field);
      node != nullptr && node->Events() != nullptr) {
    node->Events()->Submitted();
  }
}

void FieldTexts::Follow(const FieldKey &field) {
  NodeState *node = FieldNode(field);
  // A move of the caret alone is only sent.
  if (node == nullptr || !node->FollowModel() || node->Events() == nullptr) {
    return;
  }
  const std::string text = node->Props().text;
  const auto amended = node->Events()->Edited(text);
  if (!amended) {
    return;
  }
  // The handler may have removed its field or its window: the node is found
  // again, never kept across the call. An amendment that breaks a rule is
  // dropped: the edit stands.
  if (NodeState *still = FieldNode(field)) {
    [[maybe_unused]] const bool applied = still->Amend(*amended);
  }
}

std::shared_ptr<const display::TextLayout> FieldTexts::Lay(
    const FieldKey &field, std::string_view text) {
  const NodeState *node = FieldNode(field);
  if (node == nullptr || !layouts_->Ready()) {
    return nullptr;
  }
  display::TextSpec spec;
  spec.text = std::string(text);
  spec.font = display::ResolveFont(layouts_->Theme(), node->Props().font);
  return layouts_->Layouter().Lay(spec,
                                  std::numeric_limits<double>::infinity());
}

StackEvents *FieldTexts::JoinedStack(const FieldKey &field) const {
  const NodeState *node = TextNode(field);
  if (node == nullptr || !node->Props().joins_undo) {
    return nullptr;
  }
  return stacks_->StackAs<StackEvents>(field.window);
}

StackEvents &FieldTexts::StackOf(const FieldKey &field) {
  StackEvents *joined = JoinedStack(field);
  return joined != nullptr ? *joined : own_->OwnStackOf(field);
}

EditSteps &FieldTexts::StepsOf(const FieldKey &field) {
  return StackOf(field).Steps();
}

bool FieldTexts::OnEdit(const FieldKey &field, const TextChange &change,
                        std::uint32_t serial, std::int64_t time) {
  return StepsOf(field).OnEdit(field, change, serial, time);
}

void FieldTexts::Dropped(const FieldKey &field, std::uint32_t after) {
  StepsOf(field).Dropped(field, after);
}

void FieldTexts::Forget(const FieldKey &field) {
  if (StackEvents *joined = JoinedStack(field); joined != nullptr) {
    joined->Steps().Forget(field);
  } else {
    // A field's own stack goes with its steps.
    own_->OwnStackGone(field);
  }
}

}  // namespace solibre::toolkit::detail
