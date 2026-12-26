#include "dispatch.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <set>
#include <variant>
#include <vector>

#include <solibre/toolkit/modifiers.h>
#include <solibre/toolkit/types.h>

#include "events.h"
#include "node_state.h"
#include "protocol/app.h"
#include "rows.h"
#include "scene/rules.h"
#include "typing_steps.h"
#include "window_model.h"

namespace solibre::toolkit::detail {

bool Dispatch::Handle(const display::protocol::app::FromWorker &message) {
  held_ = true;
  std::visit([this](const auto &one) { On(one); }, message);
  return held_;
}

WindowModel *Dispatch::FindWindow(std::uint32_t window) const {
  const auto found = windows_->find(window);
  return found == windows_->end() ? nullptr : found->second;
}

NodeState *Dispatch::FindNode(std::uint32_t window, std::uint32_t node) const {
  const WindowModel *model = FindWindow(window);
  NodeState *state = model == nullptr ? nullptr : model->Find(node);
  return state != nullptr && state->Events() != nullptr ? state : nullptr;
}

void Dispatch::On(const display::protocol::app::Region &region) {
  if (const NodeState *node = FindNode(region.window, region.region)) {
    node->Events()->Region(
        region.kind,
        Click{region.count, Modifiers::FromBits(region.modifiers)});
  }
}

void Dispatch::On(const display::protocol::app::Edited &edited) {
  NodeState *node = FindNode(edited.window, edited.node);
  if (node == nullptr) {
    return;
  }
  // The record follows the edit first, so the app's callback reads it.
  node->Accept(edited.text, edited.serial);
  const auto amended = node->Events()->Edited(edited.text);
  if (!amended) {
    return;
  }
  // The handler may have removed its field or its window: the node is found
  // again, never kept across the call.
  if (NodeState *still = FindNode(edited.window, edited.node)) {
    // An amendment that breaks a rule is dropped: the edit stands.
    [[maybe_unused]] const bool applied = still->Amend(*amended);
  }
}

void Dispatch::On(const display::protocol::app::Submitted &submitted) {
  if (const NodeState *node = FindNode(submitted.window, submitted.node)) {
    node->Events()->Submitted();
  }
}

void Dispatch::On(const display::protocol::app::RowsWanted &wanted) {
  const NodeState *node = FindNode(wanted.window, wanted.node);
  if (node == nullptr || node->Props().rows == 0) {
    return;
  }
  std::set<std::uint32_t> held;
  for (const NodeState *child : node->Children()) {
    held.insert(child->Row());
  }
  const std::uint32_t last = std::min(wanted.last, node->Props().rows - 1);
  const RowsChange change = RowsToChange(held, wanted.first, last);
  if (!change.build.empty() || !change.drop.empty()) {
    node->Events()->RowsWanted(change);
  }
}

void Dispatch::On(const display::protocol::app::Resized &resized) {
  WindowModel *window = FindWindow(resized.window);
  if (window == nullptr) {
    return;
  }
  const Size size{resized.width, resized.height};
  window->SetSize(size);
  if (window->Events() != nullptr) {
    window->Events()->Resized(size);
  }
}

void Dispatch::On(const display::protocol::app::Close &close) {
  const WindowModel *window = FindWindow(close.window);
  if (window != nullptr &&
      (window->Events() == nullptr || window->Events()->Close())) {
    closing_->insert(close.window);
  }
}

void Dispatch::On(const display::protocol::app::Hovered &hovered) {
  if (const NodeState *node = FindNode(hovered.window, hovered.node)) {
    node->Events()->Hovered(hovered.inside);
  }
}

void Dispatch::On(const display::protocol::app::Flipped &flipped) {
  NodeState *node = FindNode(flipped.window, flipped.node);
  if (node == nullptr || node->NodeKind() != display::scene::Kind::kSwitch) {
    return;
  }
  const bool changed = node->Props().on != flipped.on;
  // The record follows the flip first, so the app's callback reads it.
  node->Flip(flipped.on, flipped.serial);
  if (changed) {
    node->Events()->Flipped(flipped.on);
  }
}

namespace {

// The radio options of `option`'s group other than it, by the one rule the
// worker holds to (toolkit-showcase R23); none for a checkbox.
std::vector<NodeState *> OthersInGroup(const NodeState &option) {
  namespace scene = display::scene;
  NodeState *parent = option.Parent();
  std::vector<NodeState *> others;
  if (parent == nullptr || option.Props().choice_shape !=
                               display::protocol::app::ChoiceShape::kRadio) {
    return others;
  }
  const std::vector<NodeState *> &children = parent->Children();
  std::vector<scene::Sibling> siblings;
  siblings.reserve(children.size());
  for (const NodeState *child : children) {
    siblings.push_back({child->NodeKind(), static_cast<scene::ChoiceShape>(
                                               child->Props().choice_shape)});
  }
  const auto at = std::ranges::find(children, &option);
  for (const std::size_t position : scene::RadioGroup(
           siblings, static_cast<std::size_t>(at - children.begin()))) {
    if (children.at(position) != &option) {
      others.push_back(children.at(position));
    }
  }
  return others;
}

}  // namespace

void Dispatch::On(const display::protocol::app::Divided &divided) {
  NodeState *node = FindNode(divided.window, divided.node);
  if (node == nullptr || node->NodeKind() != display::scene::Kind::kDivider) {
    return;
  }
  // The record follows the drag first, so the app's callback reads it.
  node->Divide(divided.width, divided.serial);
  node->Events()->Divided(divided.width);
}

void Dispatch::On(const display::protocol::app::BoxSized &sized) {
  if (const NodeState *node = FindNode(sized.window, sized.node)) {
    node->Events()->BoxSized(sized.width, sized.height);
  }
}

void Dispatch::On(const display::protocol::app::Chosen &chosen) {
  NodeState *node = FindNode(chosen.window, chosen.node);
  if (node == nullptr || node->NodeKind() != display::scene::Kind::kChoice) {
    return;
  }
  const bool changed = node->Props().choice_state != chosen.state;
  // The record follows the choice first, so the app's callback reads it. A
  // radio option's serial is its group's: each other option is off now, and
  // has heard of the choice (R23).
  node->Choose(chosen.state, chosen.serial);
  for (NodeState *other : OthersInGroup(*node)) {
    other->Choose(display::protocol::app::ChoiceState::kOff, chosen.serial);
  }
  if (changed) {
    node->Events()->Flipped(chosen.state ==
                            display::protocol::app::ChoiceState::kOn);
  }
}

void Dispatch::On(const display::protocol::app::FieldFocus &focus) {
  NodeState *node = FindNode(focus.window, focus.node);
  if (node == nullptr || node->NodeKind() != display::scene::Kind::kField) {
    return;
  }
  // The record follows the focus first, so the app's callback reads it.
  if (node->SetFocused(focus.focused)) {
    node->Events()->FocusChanged(focus.focused);
  }
  // A text field's Typing steps go with its focus (R51).
  if (!focus.focused) {
    if (auto *stack = stacks_->StackAs<StackEvents>(focus.window)) {
      stack->Forget(FieldKey{focus.window, focus.node});
    }
  }
}

void Dispatch::On(const display::protocol::app::Key &key) {
  const WindowModel *window = FindWindow(key.window);
  if (window != nullptr && window->Events() != nullptr) {
    window->Events()->Key(
        toolkit::Key{key.keysym, key.text, key.pressed, key.repeat,
                     Modifiers::FromBits(key.modifiers)},
        key.focus);
  }
}

void Dispatch::On(const display::protocol::app::Focus &focus) {
  const WindowModel *window = FindWindow(focus.window);
  if (window != nullptr && focus.focused) {
    // The window's stack is the active one before the app hears of it (R50).
    stacks_->Focus(focus.window);
  }
  if (window != nullptr && window->Events() != nullptr) {
    window->Events()->Focused(focus.focused);
  }
}

void Dispatch::On(const display::protocol::app::TextStep &step) {
  if (auto *stack = stacks_->StackAs<StackEvents>(step.window)) {
    stack->TextStep(FieldKey{step.window, step.node}, step.change, step.serial);
  }
}

void Dispatch::On(const display::protocol::app::AreaEdited &edited) {
  NodeState *node = FindNode(edited.window, edited.node);
  if (node == nullptr || node->Area() == nullptr) {
    return;
  }
  // The copy follows the edit first, so the app's callback reads it.
  const auto applied = node->Area()->Apply(edited, *memory_);
  if (!applied) {
    held_ = false;
    return;
  }
  node->Events()->AreaEdited(*applied);
}

void Dispatch::On(const display::protocol::app::AreaCaret &caret) {
  NodeState *node = FindNode(caret.window, caret.node);
  if (node == nullptr || node->Area() == nullptr) {
    return;
  }
  node->Events()->AreaCaret(
      TextAreaCaret{caret.line, caret.column, caret.selected, caret.lines});
}

void Dispatch::On(const display::protocol::app::AreaSet &set) {
  if (NodeState *node = FindNode(set.window, set.node)) {
    // The copy has the text before the app hears it holds it; and a set that
    // waits behind this one is the text last given, which is not yet held.
    if (node->AnswerArea(std::nullopt) && !node->Area()->HasUnsent()) {
      node->Events()->AreaHeld();
    }
  }
}

void Dispatch::On(const display::protocol::app::AreaRefused &refused) {
  NodeState *node = FindNode(refused.window, refused.node);
  if (node == nullptr) {
    return;
  }
  const AreaRefusal reason =
      refused.reason == display::protocol::app::AreaRefusal::kStale
          ? AreaRefusal::kStale
          : AreaRefusal::kNoMemory;
  // A refusal of a set that a newer one waits behind is not heard: the newer
  // set's answer is.
  if (node->AnswerArea(reason) && !node->Area()->HasUnsent()) {
    node->Events()->AreaRefused(reason);
  }
}

void Dispatch::On(const display::protocol::app::GridEvent &event) {
  NodeState *node = FindNode(event.window, event.node);
  if (node == nullptr || node->Grid() == nullptr) {
    return;
  }
  // The serial is had even by an event dropped below: the app's `Select` and
  // `OpenEdit` then carry it as seen.
  node->Heard().serial = event.serial;
  if (event.row >= node->Props().rows ||
      event.column >= node->Props().columns) {
    return;
  }
  // Each event is on the selected cell, so the app has now heard it.
  node->Heard().selected = Cell{event.row, event.column};
  node->Events()->GridEvent(event);
}

void Dispatch::On(const display::protocol::app::CellsSet &set) {
  NodeState *node = FindNode(set.window, set.node);
  if (node != nullptr && node->Grid() != nullptr &&
      node->Grid()->Answered(false)) {
    // Cells the app set while the group waited go now.
    if (node->Grid()->HasUnsent()) {
      node->GridQueued();
    }
    node->Events()->GridAnswer(false);
  }
}

void Dispatch::On(const display::protocol::app::CellsRefused &refused) {
  NodeState *node = FindNode(refused.window, refused.node);
  if (node == nullptr || node->Grid() == nullptr) {
    return;
  }
  // Cells the app set while the group waited go now; the refused ones go with
  // the app's next cell set, not at once: a worker short of memory would
  // refuse them again, without end (R33, R49).
  const bool meanwhile = node->Grid()->HasChanges();
  if (node->Grid()->Answered(true)) {
    if (meanwhile) {
      node->GridQueued();
    }
    node->Events()->GridAnswer(true);
  }
}

}  // namespace solibre::toolkit::detail
