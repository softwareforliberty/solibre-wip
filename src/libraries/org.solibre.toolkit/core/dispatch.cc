#include "dispatch.h"

#include <algorithm>
#include <cstdint>
#include <optional>
#include <set>
#include <variant>

#include <solibre/toolkit/types.h>

#include "events.h"
#include "node_state.h"
#include "protocol/app.h"
#include "rows.h"
#include "scene/rules.h"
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
    node->Events()->Region(region.kind, region.count);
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

void Dispatch::On(const display::protocol::app::Pointer &pointer) {
  namespace app = display::protocol::app;
  const NodeState *node = FindNode(pointer.window, pointer.region);
  if (node == nullptr || node->NodeKind() != display::scene::Kind::kRegion) {
    return;
  }
  PointerEvent event;
  switch (pointer.kind) {
    case app::PointerKind::kPress:
      event.kind = PointerKind::kPress;
      break;
    case app::PointerKind::kMotion:
      event.kind = PointerKind::kMotion;
      break;
    case app::PointerKind::kRelease:
      event.kind = PointerKind::kRelease;
      break;
  }
  event.button = pointer.button == app::PointerButton::kRight
                     ? PointerButton::kRight
                     : PointerButton::kLeft;
  event.place = Point{pointer.x, pointer.y};
  event.shift = pointer.shift;
  node->Events()->Pointer(event);
}

void Dispatch::On(const display::protocol::app::Slid &slid) {
  NodeState *node = FindNode(slid.window, slid.node);
  if (node == nullptr || node->NodeKind() != display::scene::Kind::kSlider) {
    return;
  }
  const bool changed = node->Props().slider_value != slid.value;
  // The record follows the move first, so the app's callback reads it.
  node->Slide(slid.value, slid.serial);
  if (changed) {
    node->Events()->Slid(slid.value);
  }
}

void Dispatch::On(const display::protocol::app::Key &key) {
  const WindowModel *window = FindWindow(key.window);
  if (window != nullptr && window->Events() != nullptr) {
    window->Events()->Key(
        toolkit::Key{key.keysym, key.text, key.pressed, key.repeat});
  }
}

void Dispatch::On(const display::protocol::app::Focus &focus) {
  const WindowModel *window = FindWindow(focus.window);
  if (window != nullptr && window->Events() != nullptr) {
    window->Events()->Focused(focus.focused);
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

void Dispatch::On(const display::protocol::app::AreaSet &set) {
  if (NodeState *node = FindNode(set.window, set.node)) {
    node->AnswerArea(std::nullopt);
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
  if (node->AnswerArea(reason)) {
    node->Events()->AreaRefused(reason);
  }
}

}  // namespace solibre::toolkit::detail
