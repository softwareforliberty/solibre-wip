#include "field_texts.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "events.h"
#include "field_model.h"
#include "node_state.h"
#include "protocol/app.h"
#include "scene/field_editor.h"
#include "scene/keysyms.h"
#include "scene/rules.h"
#include "scene/text_keys.h"
#include "scene/text_layout.h"
#include "scene/theme_fonts.h"
#include "text_input.h"
#include "text_models.h"
#include "typing_record.h"
#include "typing_steps.h"

namespace solibre::toolkit::detail {

namespace {

// The bits of an `app` event's modifiers: 1 Super, 2 Shift, 4 Alt, 8 Ctrl.
constexpr std::uint8_t kSuperBit = 1;
constexpr std::uint8_t kShiftBit = 2;
constexpr std::uint8_t kAltBit = 4;
constexpr std::uint8_t kControlBit = 8;

bool IsEnter(std::uint32_t keysym) {
  return keysym == display::keysym::kReturn ||
         keysym == display::keysym::kKeypadEnter;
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
      registered_.push_back({field, &model, max_length});
    } else {
      *held = {field, &model, max_length};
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
}

void FieldTexts::WindowGone(std::uint32_t window) {
  std::vector<FieldKey> gone;
  for (const Registered &one : registered_) {
    if (one.field.window == window) {
      gone.push_back(one.field);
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
    // The stack undoes: a field that joins none changes nothing.
    if (auto *stack = stacks_->StackAs<StackEvents>(field.window);
        stack != nullptr && node.Props().joins_undo) {
      stack->UndoAsked(command == display::TextCommand::kRedo);
    }
    return;
  }
  [[maybe_unused]] const bool changed =
      input_.KeyInField(field, command, shift, time);
}

bool FieldTexts::Key(const FieldKey &field,
                     const display::protocol::app::Key &key) {
  const NodeState *node = Ready(field);
  if (node == nullptr) {
    return false;
  }
  if (IsEnter(key.keysym)) {
    return input_.Enter(field);
  }
  const display::Modifiers held{.shift = (key.modifiers & kShiftBit) != 0,
                                .control = (key.modifiers & kControlBit) != 0,
                                .super = (key.modifiers & kSuperBit) != 0,
                                .alt = (key.modifiers & kAltBit) != 0};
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

void FieldTexts::Focus(const FieldKey &field, bool focused) {
  if (!focused && FieldNode(field) != nullptr) {
    input_.FieldFocusLost(field);
  }
}

void FieldTexts::Viewport(
    const FieldKey & /*field*/,
    const display::protocol::app::TextViewport & /*viewport*/) {
  // A field's text is one line: its view needs no size from the worker.
}

void FieldTexts::AreaSet(const FieldKey & /*area*/, std::uint32_t /*serial*/) {
  // Text areas are not edited here yet.
}

void FieldTexts::AreaRefused(const FieldKey & /*area*/,
                             std::uint32_t /*serial*/) {
  // Text areas are not edited here yet.
}

void FieldTexts::Apply(const FieldKey &field, const TextChange &change,
                       bool reverse) {
  NodeState *node = FieldNode(field);
  if (node != nullptr && ApplyToField(*node->Model(), change, reverse)) {
    Follow(field);
  }
}

void FieldTexts::ChangeArea(const FieldKey & /*area*/,
                            const AreaChangeOut & /*change*/) {}

void FieldTexts::SetCaret(const FieldKey & /*area*/, std::size_t /*caret*/,
                          std::size_t /*anchor*/) {}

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

EditSteps &FieldTexts::StepsOf(const FieldKey &field) {
  const NodeState *node = FieldNode(field);
  if (node != nullptr && node->Props().joins_undo) {
    if (auto *stack = stacks_->StackAs<StackEvents>(field.window)) {
      return stack->Steps();
    }
  }
  return none_;
}

bool FieldTexts::OnEdit(const FieldKey &field, const TextChange &change,
                        std::uint32_t serial, std::int64_t time) {
  return StepsOf(field).OnEdit(field, change, serial, time);
}

void FieldTexts::Forget(const FieldKey &field) { StepsOf(field).Forget(field); }

}  // namespace solibre::toolkit::detail
