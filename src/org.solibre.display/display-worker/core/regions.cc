#include "regions.h"

#include <optional>
#include <ranges>
#include <vector>

#include "drawing/geometry.h"
#include "protocol/app.h"
#include "protocol/worker.h"
#include "scene_tree.h"

namespace solibre::display {
namespace {

using protocol::app::NodeKind;
using protocol::app::RegionKind;
namespace worker = protocol::worker;

// A node still to visit and where its parent's box starts.
struct Visit {
  NodeId id;
  int x;
  int y;
};

// Whether the point, in points, is in the box, in logical units.
bool Holds(const UnitRect &box, int x, int y) {
  return x >= box.x * kPointsPerUnit && x < box.Right() * kPointsPerUnit &&
         y >= box.y * kPointsPerUnit && y < box.Bottom() * kPointsPerUnit;
}

// The last region in tree order that holds the point, from one walk of the
// tree that carries each node's offset down with it.
std::optional<NodeId> RegionAt(const Tree &tree, int x, int y) {
  std::optional<NodeId> found;
  std::vector<Visit> stack = {{0, 0, 0}};
  while (!stack.empty()) {
    const Visit visit = stack.back();
    stack.pop_back();
    const Node &node = *tree.Find(visit.id);
    const int left = visit.x + node.x;
    const int top = visit.y + node.y;
    if (node.kind == NodeKind::kRegion &&
        Holds({left, top, node.width, node.height}, x, y)) {
      found = visit.id;
    }
    // Pushed last first, so the first child is visited first and the last
    // region of the walk is the last in tree order.
    for (const NodeId child : std::views::reverse(node.children)) {
      stack.push_back({child, left, top});
    }
  }
  return found;
}

}  // namespace

std::vector<protocol::app::Region> RegionTracker::OnPointer(
    WindowId window, const Tree &tree, const worker::Pointer &event) {
  std::vector<protocol::app::Region> events;
  if (event.button != worker::Button::kLeft) {
    return events;
  }
  if (event.kind == worker::PointerKind::kPress) {
    if (const std::optional<NodeId> region = RegionAt(tree, event.x, event.y)) {
      press_ = Press{window, *region};
      events.push_back({window, *region, RegionKind::kPressed});
    }
    return events;
  }
  if (event.kind != worker::PointerKind::kRelease || !press_ ||
      press_->window != window) {
    return events;
  }
  const NodeId region = press_->region;
  press_.reset();
  const std::optional<UnitRect> box = tree.BoxOf(region);
  if (!box) {
    return events;
  }
  events.push_back({window, region, RegionKind::kReleased});
  if (Holds(*box, event.x, event.y)) {
    events.push_back({window, region, RegionKind::kClicked});
  }
  return events;
}

void RegionTracker::Forget(WindowId window) {
  if (press_ && press_->window == window) {
    press_.reset();
  }
}

}  // namespace solibre::display
