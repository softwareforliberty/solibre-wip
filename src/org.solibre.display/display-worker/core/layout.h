// The layout of a window's tree: every node's box in logical units, from the
// content box's top-left (R12, R13). It starts with `none` placement, where
// each child sits at its `x` and `y` inside its parent's padding, and the
// content size an `auto` length takes. Pure.
#ifndef SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_LAYOUT_H_
#define SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_LAYOUT_H_

#include <map>
#include <optional>
#include <vector>

#include "drawing/geometry.h"
#include "scene_tree.h"

namespace solibre::display {

/// A size in logical units.
struct SizeD {
  double width = 0;
  double height = 0;
};

/// Every node's box.
class Layout {
 public:
  /// The node's box in logical units from the content box's top-left, or
  /// nothing for a node the layout doesn't hold.
  [[nodiscard]] std::optional<RectF> Box(NodeId id) const;

  /// The ids of the nodes it holds, ascending.
  [[nodiscard]] std::vector<NodeId> Ids() const;

 private:
  friend Layout LayOut(const Tree &tree, SizeD size);

  std::map<NodeId, RectF> boxes_;
};

/// Lays `tree` out in a content box of `size`: node 0 is that box, and every
/// other node is placed as `none` says, whatever its parent's `direction`
/// (the flexible placement comes with R12's rows and columns). A padding
/// that names a theme token counts as 0 until the layout takes the theme.
[[nodiscard]] Layout LayOut(const Tree &tree, SizeD size);

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_LAYOUT_H_
