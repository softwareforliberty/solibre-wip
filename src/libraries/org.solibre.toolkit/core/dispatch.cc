#include "dispatch.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <set>
#include <type_traits>
#include <variant>
#include <vector>

#include <solibre/toolkit/modifiers.h>
#include <solibre/toolkit/types.h>

#include "events.h"
#include "grid_input.h"
#include "node_state.h"
#include "protocol/app.h"
#include "rows.h"
#include "scene/grid_editor.h"
#include "scene/grid_geometry.h"
#include "scene/rules.h"
#include "typing_steps.h"
#include "window_model.h"

namespace solibre::toolkit::detail {

namespace {

namespace app = display::protocol::app;

// The messages that leave a typing run alone (toolkit-parts R51): a field's or
// area's own edits, step reports and caret, field and window focus, hover,
// resize, rows wanted, the answers to the app's own text, and the Text
// protocol's focus and shown size. A key is judged by what took it.
template <typename Message>
constexpr bool kLeavesRun = std::is_same_v<Message, app::Edited> ||
                            std::is_same_v<Message, app::AreaEdited> ||
                            std::is_same_v<Message, app::AreaCaret> ||
                            std::is_same_v<Message, app::AreaSet> ||
                            std::is_same_v<Message, app::AreaRefused> ||
                            std::is_same_v<Message, app::CellsSet> ||
                            std::is_same_v<Message, app::CellsRefused> ||
                            std::is_same_v<Message, app::TextStep> ||
                            std::is_same_v<Message, app::FieldFocus> ||
                            std::is_same_v<Message, app::TextFocus> ||
                            std::is_same_v<Message, app::TextViewport> ||
                            std::is_same_v<Message, app::Hovered> ||
                            std::is_same_v<Message, app::Resized> ||
                            std::is_same_v<Message, app::Focus> ||
                            std::is_same_v<Message, app::RowsWanted> ||
                            std::is_same_v<Message, app::Key>;

// X11 keysyms Shift_L to Hyper_R: a modifier key alone.
constexpr std::uint32_t kFirstModifierKeysym = 0xffe1;
constexpr std::uint32_t kLastModifierKeysym = 0xffee;

}  // namespace

void Dispatch::BreakRuns(std::uint32_t window) const {
  if (auto *stack = stacks_->StackAs<StackEvents>(window)) {
    stack->BreakAll();
  }
}

void Dispatch::BreakRuns(const display::protocol::app::FromWorker &message) {
  std::visit(
      [this]<typename Message>(const Message &one) {
        if constexpr (!kLeavesRun<Message> && requires { one.window; }) {
          BreakRuns(one.window);
        }
      },
      message);
}

bool Dispatch::Handle(const display::protocol::app::FromWorker &message) {
  held_ = true;
  if (text_ != nullptr) {
    BreakRuns(message);
  }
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

bool Dispatch::TextTakes(const display::protocol::app::Key &key) {
  const bool modifier =
      key.keysym >= kFirstModifierKeysym && key.keysym <= kLastModifierKeysym;
  // A field or area takes a press or repeat, and so the release of it.
  if (!key.pressed) {
    if (taken_.erase(key.keysym) != 0) {
      return true;
    }
  } else if (key.focus >= 0 && !modifier &&
             text_->Key(
                 FieldKey{key.window, static_cast<std::uint32_t>(key.focus)},
                 key)) {
    taken_.insert(key.keysym);
    return true;
  }
  // Any other key but a modifier alone ends the typing runs (R51).
  if (!modifier) {
    BreakRuns(key.window);
  }
  return false;
}

namespace {

// What the grid's input makes of `key`, which came with the focus on
// `focused`, the grid itself or its open field: nothing when it takes none.
std::optional<display::GridEffects> GridKeyEffects(
    NodeState &grid, const NodeState &focused,
    const display::protocol::app::Key &key) {
  if (&grid != &focused) {
    return grid.OpenField() == &focused
               ? std::optional(grid.Input()->EditKey(key, grid.OpenFieldText()))
               : std::nullopt;
  }
  if (grid.Input()->Editor().OpenField().has_value()) {
    return grid.Input()->EditKey(key, grid.OpenFieldText());
  }
  return grid.Input()->Key(key);
}

// The grid the focused node of `key` is, or is the bar or open field of.
NodeState *GridOfKey(const WindowModel *window,
                     const display::protocol::app::Key &key) {
  if (window == nullptr || key.focus < 0) {
    return nullptr;
  }
  NodeState *focused = window->Find(static_cast<std::uint32_t>(key.focus));
  if (focused == nullptr) {
    return nullptr;
  }
  return focused->Input() != nullptr ? focused : window->GridOwning(*focused);
}

}  // namespace

bool Dispatch::GridTakes(const display::protocol::app::Key &key) {
  if (!key.pressed) {
    return grid_taken_.erase(key.keysym) != 0;
  }
  const WindowModel *window = FindWindow(key.window);
  NodeState *grid = GridOfKey(window, key);
  if (grid == nullptr) {
    return false;
  }
  NodeState &focused = *window->Find(static_cast<std::uint32_t>(key.focus));
  // An edit opened before the worker moved the focus to its field: the text
  // typed meanwhile is the field's.
  if (grid == &focused && grid->Input()->Editor().OpenField().has_value() &&
      GridKeyOf(key) == display::GridKey::kText) {
    grid_taken_.insert(key.keysym);
    return grid->TypeIntoOpenField(key.text);
  }
  const std::optional<display::GridEffects> effects =
      GridKeyEffects(*grid, focused, key);
  if (!effects) {
    return false;
  }
  grid_taken_.insert(key.keysym);
  // A key that is no modifier's alone ends the typing runs (R51).
  BreakRuns(key.window);
  grid->TakeGridEffects(*effects);
  return true;
}

void Dispatch::On(const display::protocol::app::Key &key) {
  const WindowModel *window = FindWindow(key.window);
  if (window != nullptr && GridTakes(key)) {
    return;
  }
  if (text_ != nullptr && window != nullptr && TextTakes(key)) {
    return;
  }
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

void Dispatch::On(const display::protocol::app::TextPointer &pointer) {
  if (text_ != nullptr && FindWindow(pointer.window) != nullptr) {
    text_->Pointer(FieldKey{pointer.window, pointer.node}, pointer);
  }
}

void Dispatch::On(const display::protocol::app::TextFocus &focus) {
  if (text_ != nullptr && FindWindow(focus.window) != nullptr) {
    text_->Focus(FieldKey{focus.window, focus.node}, focus.focused);
  }
}

void Dispatch::On(const display::protocol::app::TextViewport &viewport) {
  if (text_ != nullptr && FindWindow(viewport.window) != nullptr) {
    text_->Viewport(FieldKey{viewport.window, viewport.node}, viewport);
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
  if (text_ != nullptr && set.serial != 0 &&
      FindWindow(set.window) != nullptr) {
    text_->AreaSet(FieldKey{set.window, set.node}, set.serial);
  }
  if (NodeState *node = FindNode(set.window, set.node)) {
    // The copy has the text before the app hears it holds it; and a set that
    // waits behind this one is the text last given, which is not yet held.
    if (node->AnswerArea(std::nullopt) && !node->Area()->HasUnsent()) {
      // The caret went to the end of the text, which the app hears.
      node->Events()->AreaCaret(node->Area()->Report());
      node->Events()->AreaHeld();
    }
  }
}

void Dispatch::On(const display::protocol::app::AreaRefused &refused) {
  if (text_ != nullptr && refused.serial != 0 &&
      FindWindow(refused.window) != nullptr) {
    text_->AreaRefused(FieldKey{refused.window, refused.node}, refused.serial);
  }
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

namespace {

// What the grid's input makes of a press that came on `node`, the grid or its
// bar or open edit's field: nothing for a press outside the grid.
std::optional<display::GridEffects> PressEffects(
    NodeState &grid, const NodeState &node,
    const display::protocol::app::GridPointer &pointer) {
  GridInput &input = *grid.Input();
  if (&grid != &node) {
    if (grid.OpenField() == &node) {
      return input.FieldPress(&node == grid.Bar()
                                  ? display::GridField::kBar
                                  : display::GridField::kEditField);
    }
    return &node == grid.Bar() ? std::optional(input.BarPress()) : std::nullopt;
  }
  const bool inside =
      pointer.row < grid.Props().rows && pointer.column < grid.Props().columns;
  if (!pointer.header && !inside) {
    return std::nullopt;
  }
  const display::scene::GridHit hit{pointer.header
                                        ? display::scene::GridHit::Kind::kHeader
                                        : display::scene::GridHit::Kind::kCell,
                                    {pointer.row, pointer.column}};
  return input.Press(hit, pointer.count, grid.OpenFieldText());
}

}  // namespace

// A press on a grid, or on its bar or open edit's field, which the worker
// names by the field's node: the grid's input decides what it does.
void Dispatch::On(const display::protocol::app::GridPointer &pointer) {
  const WindowModel *window = FindWindow(pointer.window);
  NodeState *node = window == nullptr ? nullptr : window->Find(pointer.node);
  if (node == nullptr) {
    return;
  }
  NodeState *grid = node->Input() != nullptr ? node : window->GridOwning(*node);
  if (grid == nullptr) {
    return;
  }
  if (const auto effects = PressEffects(*grid, *node, pointer)) {
    grid->TakeGridEffects(*effects);
  }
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
