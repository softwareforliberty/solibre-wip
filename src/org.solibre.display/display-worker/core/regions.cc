#include "regions.h"

#include <optional>
#include <ranges>
#include <vector>

#include "drawing/geometry.h"
#include "layout.h"
#include "protocol/app.h"
#include "protocol/worker.h"
#include "scene_tree.h"

namespace solibre::display {
namespace {

using protocol::app::NodeKind;
using protocol::app::RegionKind;
namespace worker = protocol::worker;

// Whether the point, in points, is in the box, in logical units.
bool Holds(const RectF &box, int x, int y) {
  return x >= box.x * kPointsPerUnit &&
         x < (box.x + box.width) * kPointsPerUnit &&
         y >= box.y * kPointsPerUnit &&
         y < (box.y + box.height) * kPointsPerUnit;
}

// The last region in tree order that holds the point.
std::optional<NodeId> RegionAt(const Tree &tree, const Layout &layout, int x,
                               int y) {
  std::optional<NodeId> found;
  std::vector<NodeId> stack = {0};
  while (!stack.empty()) {
    const NodeId id = stack.back();
    stack.pop_back();
    const Node &node = *tree.Find(id);
    const auto box = layout.Box(id);
    if (node.kind == NodeKind::kRegion && box && Holds(*box, x, y)) {
      found = id;
    }
    // Pushed last first, so the first child is visited first and the last
    // region of the walk is the last in tree order.
    for (const NodeId child : std::views::reverse(node.children)) {
      stack.push_back(child);
    }
  }
  return found;
}

}  // namespace

std::vector<protocol::app::Region> RegionTracker::OnPointer(
    WindowId window, const Tree &tree, const Layout &layout,
    const worker::Pointer &event) {
  std::vector<protocol::app::Region> events;
  if (event.button != worker::Button::kLeft) {
    return events;
  }
  if (event.kind == worker::PointerKind::kPress) {
    if (const std::optional<NodeId> region =
            RegionAt(tree, layout, event.x, event.y)) {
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
  const std::optional<RectF> box = layout.Box(region);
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
