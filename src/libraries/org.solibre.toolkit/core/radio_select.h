// The options of a radio group, and how the user's input selects one
// (controls-state-in-app-part-1 R6, R11).
#ifndef SOLIBRE_TOOLKIT_CORE_RADIO_SELECT_H_
#define SOLIBRE_TOOLKIT_CORE_RADIO_SELECT_H_

#include <vector>

namespace solibre::toolkit::detail {

class NodeState;

/// The radio options of `option`'s group other than it, by the one rule the
/// worker holds to (toolkit-showcase R23); none for a checkbox.
[[nodiscard]] std::vector<NodeState *> OthersInGroup(const NodeState &option);

/// Selects the radio option `option` for the user's click or arrow key: it
/// goes on and the others of its group off, or nothing changes when it is on
/// already. It is never refused.
void SelectOption(NodeState &option);

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_CORE_RADIO_SELECT_H_
