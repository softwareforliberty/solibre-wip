// Which control takes the focus (R22, R23): the focusable nodes, an enabled
// button or field, in tree order, over the frame as it is shown. Pure.
#ifndef SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_FOCUS_H_
#define SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_FOCUS_H_

#include <optional>

#include "frame.h"
#include "scene_tree.h"

namespace solibre::display {

/// Whether the node takes the focus: an enabled button, field, switch, text
/// area, grid or focusable box, but not a grid's cell editor while no edit is
/// open in it.
[[nodiscard]] bool Focusable(const ResolvedNode &node);

/// The focusable node after `current` in tree order, wrapping round to the
/// first; the first from no focus, and when `current` is no longer there.
[[nodiscard]] std::optional<NodeId> NextFocusable(
    const ResolvedFrame &frame, std::optional<NodeId> current);

/// The focusable node before `current`, wrapping round to the last; the last
/// from no focus, and when `current` is no longer there.
[[nodiscard]] std::optional<NodeId> PreviousFocusable(
    const ResolvedFrame &frame, std::optional<NodeId> current);

/// The first enabled grid, else the first enabled field or text area in tree
/// order that may take the first focus (files-app R42), if any.
[[nodiscard]] std::optional<NodeId> FirstField(const ResolvedFrame &frame);

/// Whether the node is there and focusable.
[[nodiscard]] bool StillFocusable(const ResolvedFrame &frame, NodeId node);

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_FOCUS_H_
