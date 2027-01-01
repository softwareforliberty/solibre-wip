// `FlipInputs` (controls-state-in-app-part-1 R9).
#include "flip_inputs.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <set>
#include <variant>
#include <vector>

#include "events.h"
#include "node_state.h"
#include "protocol/app.h"
#include "radio_step.h"
#include "scene/rules.h"

namespace solibre::toolkit::detail {

namespace app = display::protocol::app;

namespace {

using display::scene::Kind;

// The node whose events are the control a click on `node` is an input of, or
// null.
const NodeState *ClickedControl(const NodeState *node) {
  if (node == nullptr || node->NodeKind() == Kind::kSwitch) {
    return node;
  }
  if (node->NodeKind() != Kind::kChoice) {
    return nullptr;
  }
  const NodeState *group = node->RadioParent();
  return group != nullptr ? group : node;
}

// The node whose events are the control `message` is an input of, or null.
const NodeState *ControlOf(const app::FromWorker &message,
                           const FlipInputs::Find &find) {
  if (const auto *region = std::get_if<app::Region>(&message)) {
    return region->kind == app::RegionKind::kClicked
               ? ClickedControl(find(region->window, region->region))
               : nullptr;
  }
  const auto *key = std::get_if<app::Key>(&message);
  if (key == nullptr || !key->pressed || RadioStepOf(key->keysym) == 0 ||
      key->focus < 0) {
    return nullptr;
  }
  const NodeState *option =
      find(key->window, static_cast<std::uint32_t>(key->focus));
  return option == nullptr ? nullptr : option->RadioParent();
}

}  // namespace

FlipInputs::FlipInputs(const std::vector<app::FromWorker> &messages,
                       const Find &find)
    : settled_(messages.size()) {
  // From the end, so that a control's first mention is its last input.
  std::set<std::weak_ptr<NodeEvents>, std::owner_less<>> seen;
  for (std::size_t at = messages.size(); at > 0; --at) {
    const NodeState *node = ControlOf(messages[at - 1], find);
    if (node == nullptr || node->Events() == nullptr) {
      continue;
    }
    const std::weak_ptr<NodeEvents> control = node->Events()->Weak();
    if (seen.insert(control).second) {
      settled_[at - 1] = control;
    }
  }
}

std::shared_ptr<NodeEvents> FlipInputs::SettledBy(std::size_t index) const {
  return settled_.at(index).lock();
}

}  // namespace solibre::toolkit::detail
