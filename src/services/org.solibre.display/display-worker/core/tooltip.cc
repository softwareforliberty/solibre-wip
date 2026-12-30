#include "tooltip.h"

#include <algorithm>
#include <cstdint>
#include <optional>
#include <ranges>

#include "drawing/geometry.h"
#include "drawing/theme.h"
#include "frame.h"
#include "layout.h"
#include "protocol/app.h"
#include "scene/text_layout.h"
#include "scene/theme_fonts.h"
#include "scene_draw.h"
#include "scene_tree.h"
#include "tokens.h"

namespace solibre::display {

namespace {

// How many units a tooltip sits from the node it is for.
constexpr double kGap = 4;

}  // namespace

std::optional<NodeId> TooltipUnder(const ResolvedFrame &frame, double x,
                                   double y) {
  if (!frame.has_tooltips) {
    return std::nullopt;
  }
  // The innermost is the last in tree order.
  for (const ResolvedNode &node : std::views::reverse(frame.nodes)) {
    if (node.has_tooltip && !node.hidden && Holds(node.visible, x, y)) {
      return node.id;
    }
  }
  return std::nullopt;
}

RectF PlaceTooltip(SizeD window, const RectF &node,
                   const std::optional<RectF> &beside, SizeD box) {
  RectF place{.x = 0,
              .y = 0,
              .width = std::min(box.width, window.width),
              .height = std::min(box.height, window.height)};
  if (beside) {
    place.x = beside->x + beside->width + kGap;
    place.y = node.y + ((node.height - place.height) / 2);
  } else {
    place.x = node.x;
    place.y = node.y + node.height + kGap;
    if (place.y + place.height > window.height) {
      place.y = node.y - kGap - place.height;
    }
  }
  place.x = std::max(0.0, std::min(place.x, window.width - place.width));
  place.y = std::max(0.0, std::min(place.y, window.height - place.height));
  return place;
}

std::optional<ResolvedTooltip> ResolveTooltip(const ResolvedFrame &frame,
                                              const Tree &tree, NodeId node,
                                              const Theme &theme,
                                              Variant variant,
                                              TextLayouter &text) {
  constexpr double kPadX = 8;
  constexpr double kPadY = 4;
  constexpr double kRadius = 4;
  const Node *held = tree.Find(node);
  const auto of = [&frame](NodeId id) {
    return std::ranges::find(frame.nodes, id, &ResolvedNode::id);
  };
  const auto target = of(node);
  if (held == nullptr || !held->tooltip || target == frame.nodes.end() ||
      target->visible.Empty()) {
    return std::nullopt;
  }
  const double scale = frame.scale;
  const SizeD window{.width = frame.content.width / scale,
                     .height = frame.content.height / scale};
  TextSpec spec;
  spec.text = held->tooltip->text;
  spec.font = ResolveFont(theme, "font.menu");
  spec.max_lines = 1;
  spec.overflow = protocol::app::Overflow::kEllipsis;
  const auto laid =
      text.Lay(spec, std::max(0.0, window.width - (2 * kPadX)) * scale);
  const SizeD size{.width = (laid->width / scale) + (2 * kPadX),
                   .height = (laid->height / scale) + (2 * kPadY)};
  std::optional<RectF> beside;
  if (held->tooltip->beside >= 0) {
    if (const auto other = of(static_cast<NodeId>(held->tooltip->beside));
        other != frame.nodes.end()) {
      beside = other->box;
    }
  }
  const RectF place = PlaceTooltip(window, target->box, beside, size);
  ResolvedTooltip tooltip;
  tooltip.box = DeviceBounds(place, scale);
  tooltip.radius = kRadius * scale;
  tooltip.border_width = scale;
  tooltip.fill = ResolveColour(theme, variant, "menu.fill");
  tooltip.border = ResolveColour(theme, variant, "menu.border");
  tooltip.colour = ResolveColour(theme, variant, "menu.text");
  tooltip.text = laid;
  tooltip.text_origin = {.x = (place.x + kPadX) * scale,
                         .y = (place.y + kPadY) * scale};
  return tooltip;
}

void Tooltip::Over(std::optional<NodeId> node, std::int64_t now) {
  if (node == over_) {
    return;
  }
  // Another node: a tooltip a press or a key hid stays hidden while the
  // pointer stays on its node, so it is only here, on a change of node, that
  // a rest begins again.
  over_ = node;
  due_.reset();
  if (!node) {
    shown_.reset();
  } else if (shown_) {
    shown_ = node;
  } else {
    due_ = now + kRestMs;
  }
}

void Tooltip::Dismiss() {
  shown_.reset();
  due_.reset();
}

std::optional<std::int64_t> Tooltip::Deadline() const { return due_; }

bool Tooltip::Tick(std::int64_t now) {
  if (!due_ || now < *due_) {
    return false;
  }
  due_.reset();
  shown_ = over_;
  return shown_.has_value();
}

}  // namespace solibre::display
