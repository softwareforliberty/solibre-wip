// The selection in a radio group (controls-state-in-app-part-1 R6, R11).
#include "radio_select.h"

#include <algorithm>
#include <cstddef>
#include <vector>

#include "node_state.h"
#include "protocol/app.h"
#include "scene/rules.h"
#include "window_model.h"

namespace solibre::toolkit::detail {
namespace {

// The radio options of `option`'s group other than it, by the one rule the
// worker holds to (toolkit-showcase R23).
std::vector<NodeState *> OtherOptions(const NodeState &option) {
  namespace scene = display::scene;
  const NodeState *parent = option.RadioParent();
  std::vector<NodeState *> others;
  if (parent == nullptr) {
    return others;
  }
  const std::vector<NodeState *> &children = parent->Children();
  std::vector<scene::Sibling> siblings;
  siblings.reserve(children.size());
  for (const NodeState *child : children) {
    siblings.push_back({.kind = child->NodeKind(),
                        .shape = static_cast<scene::ChoiceShape>(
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

void SelectOption(NodeState &option, SelectedBy by) {
  using display::protocol::app::ChoiceState;
  if (option.Props().choice_state == ChoiceState::kOn) {
    return;
  }
  option.Choose(ChoiceState::kOn);
  for (NodeState *other : OtherOptions(option)) {
    if (other->Props().choice_state != ChoiceState::kOff) {
      other->Choose(ChoiceState::kOff);
    }
  }
  if (WindowModel *window = option.Window()) {
    window->MoveFocusWithin(*option.RadioParent(), option,
                            by == SelectedBy::kKey);
  }
}

}  // namespace solibre::toolkit::detail
