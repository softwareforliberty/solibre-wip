#include "interaction.h"

#include <optional>
#include <ranges>

#include "drawing/geometry.h"
#include "frame.h"
#include "protocol/app.h"
#include "protocol/worker.h"
#include "scene_tree.h"

namespace solibre::display {
namespace {

using protocol::app::NodeKind;
using protocol::app::RegionKind;
namespace worker = protocol::worker;

// Whether the point, in device pixels, is in the rectangle's half-open box.
bool Holds(const PixelRect &rect, double x, double y) {
  return x >= rect.x && x < rect.Right() && y >= rect.y && y < rect.Bottom();
}

bool Takes(const ResolvedNode &node) {
  return node.kind == NodeKind::kRegion || node.kind == NodeKind::kButton;
}

const ResolvedNode *Find(const ResolvedFrame &frame, NodeId id) {
  for (const ResolvedNode &node : frame.nodes) {
    if (node.id == id) {
      return &node;
    }
  }
  return nullptr;
}

}  // namespace

std::optional<NodeId> Interaction::Hit(const ResolvedFrame &frame, double x,
                                       double y) {
  for (const ResolvedNode &node : std::views::reverse(frame.nodes)) {
    if (Takes(node) && Holds(node.visible, x, y)) {
      return node.id;
    }
  }
  return std::nullopt;
}

Effects Interaction::Press(const ResolvedFrame &frame, double x, double y) {
  Effects effects;
  const std::optional<NodeId> hit = Hit(frame, x, y);
  if (!hit) {
    return effects;
  }
  const ResolvedNode *node = Find(frame, *hit);
  if (node == nullptr || !node->enabled) {
    return effects;
  }
  pressed_ = hit;
  effects.events.push_back({window_, *hit, RegionKind::kPressed});
  return effects;
}

Effects Interaction::Release(const ResolvedFrame &frame, double x, double y) {
  Effects effects;
  if (!pressed_) {
    return effects;
  }
  const NodeId id = *pressed_;
  pressed_.reset();
  const ResolvedNode *node = Find(frame, id);
  if (node == nullptr || !node->enabled) {
    return effects;
  }
  effects.events.push_back({window_, id, RegionKind::kReleased});
  if (Holds(node->visible, x, y)) {
    effects.events.push_back({window_, id, RegionKind::kClicked});
  }
  return effects;
}

Effects Interaction::Hover(std::optional<NodeId> now) {
  Effects effects;
  effects.redraw = now != hovered_;
  hovered_ = now;
  return effects;
}

Effects Interaction::OnPointer(const worker::Pointer &event,
                               const ResolvedFrame &frame) {
  constexpr double kPoint = 1.0 / kPointsPerUnit;
  const double x = event.x * kPoint * frame.scale;
  const double y = event.y * kPoint * frame.scale;
  switch (event.kind) {
    case worker::PointerKind::kEnter:
    case worker::PointerKind::kMotion:
      return Hover(Hit(frame, x, y));
    case worker::PointerKind::kLeave:
      return Hover(std::nullopt);
    case worker::PointerKind::kPress:
      return event.button == worker::Button::kLeft ? Press(frame, x, y)
                                                   : Effects{};
    case worker::PointerKind::kRelease:
      return event.button == worker::Button::kLeft ? Release(frame, x, y)
                                                   : Effects{};
  }
  return {};
}

}  // namespace solibre::display
