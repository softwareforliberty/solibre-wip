#include "layout.h"

#include <algorithm>
#include <map>
#include <optional>
#include <variant>
#include <vector>

#include "drawing/geometry.h"
#include "protocol/app.h"
#include "scene/values.h"
#include "scene_tree.h"

namespace solibre::display {
namespace {

// A spacing in units; a theme name counts as 0 until the theme is known.
double Units(const scene::Quantity &spacing) {
  return spacing.IsName() ? 0.0 : spacing.number;
}

// A node's padding on each side, 0 for a kind that has none.
struct Edges {
  double left = 0;
  double top = 0;
  double right = 0;
  double bottom = 0;
};

Edges PaddingOf(const Node &node) {
  const Padding *padding = nullptr;
  std::visit(
      [&](const auto &props) {
        if constexpr (requires { props.container; }) {
          padding = &props.container.padding;
        }
      },
      node.props);
  if (padding == nullptr) {
    return {};
  }
  return {Units(padding->left), Units(padding->top), Units(padding->right),
          Units(padding->bottom)};
}

// What lays one tree out: the tree, and each node's content size, worked out
// once.
// The tree is at most 32 levels deep (Limits), so the recursions are bounded.
// NOLINTBEGIN(misc-no-recursion)
class Placer {
 public:
  explicit Placer(const Tree &tree) : tree_(&tree) {}

  // Places the node's children at their places inside `box`, and theirs in
  // turn.
  void Place(NodeId id, const RectF &box, std::map<NodeId, RectF> &boxes) {
    boxes.emplace(id, box);
    const Node &node = *tree_->Find(id);
    const Edges padding = PaddingOf(node);
    for (const NodeId child_id : node.children) {
      const Node &child = *tree_->Find(child_id);
      const SizeD size = SizeOf(child_id);
      Place(child_id,
            {box.x + padding.left + child.item.x,
             box.y + padding.top + child.item.y, size.width, size.height},
            boxes);
    }
  }

  // A node's size: each length its own, or the content size when it is auto.
  SizeD SizeOf(NodeId id) {
    const Node &node = *tree_->Find(id);
    const SizeD content = ContentSize(id);
    return {node.item.width >= 0 ? node.item.width : content.width,
            node.item.height >= 0 ? node.item.height : content.height};
  }

 private:
  // A node's content size by its kind (R13): the furthest right and bottom
  // edges of its children plus its padding; a surface's pixels in units;
  // padding alone for the rest, until text and fields are measured.
  SizeD ContentSize(NodeId id) {
    if (const auto found = content_.find(id); found != content_.end()) {
      return found->second;
    }
    const Node &node = *tree_->Find(id);
    const Edges padding = PaddingOf(node);
    SizeD size{padding.left + padding.right, padding.top + padding.bottom};
    if (const auto *surface = std::get_if<SurfaceProps>(&node.props)) {
      size = {static_cast<double>(surface->pixel_width),
              static_cast<double>(surface->pixel_height)};
    } else if (node.kind == protocol::app::NodeKind::kBox ||
               node.kind == protocol::app::NodeKind::kButton) {
      double right = 0;
      double bottom = 0;
      for (const NodeId child_id : node.children) {
        const Node &child = *tree_->Find(child_id);
        const SizeD child_size = SizeOf(child_id);
        right = std::max(right, child.item.x + child_size.width);
        bottom = std::max(bottom, child.item.y + child_size.height);
      }
      size.width += right;
      size.height += bottom;
    }
    content_.emplace(id, size);
    return size;
  }

  const Tree *tree_;
  std::map<NodeId, SizeD> content_;
};
// NOLINTEND(misc-no-recursion)

}  // namespace

std::optional<RectF> Layout::Box(NodeId id) const {
  const auto found = boxes_.find(id);
  if (found == boxes_.end()) {
    return std::nullopt;
  }
  return found->second;
}

std::vector<NodeId> Layout::Ids() const {
  std::vector<NodeId> ids;
  ids.reserve(boxes_.size());
  for (const auto &entry : boxes_) {
    ids.push_back(entry.first);
  }
  return ids;
}

Layout LayOut(const Tree &tree, SizeD size) {
  Layout layout;
  Placer placer(tree);
  placer.Place(0, {0, 0, size.width, size.height}, layout.boxes_);
  return layout;
}

}  // namespace solibre::display
