#include "edits.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <functional>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <solibre/toolkit/error.h>
#include <solibre/toolkit/types.h>

#include "area_text_body.h"
#include "node_state.h"
#include "ports.h"
#include "protocol/app.h"
#include "scene/rules.h"
#include "sides.h"
#include "values.h"
#include "window_model.h"

namespace solibre::toolkit::detail::edit {
namespace {

namespace app = display::protocol::app;
namespace scene = display::scene;

// The grow factor of content that fills its parent.
constexpr std::uint16_t kFillGrow = 1;

// Changes the record with `apply` and the value, if the value is one.
template <typename T, typename Apply>
Result With(NodeState &node, const std::expected<T, Error> &value,
            Apply apply) {
  if (!value) {
    return std::unexpected(value.error());
  }
  return node.Edit([&](Properties &record) { apply(record, *value); });
}

// The first error of two checked values, or both.
template <typename A, typename B>
std::expected<std::pair<A, B>, Error> Both(
    const std::expected<A, Error> &first,
    const std::expected<B, Error> &second) {
  if (!first) {
    return std::unexpected(first.error());
  }
  if (!second) {
    return std::unexpected(second.error());
  }
  return std::pair<A, B>(*first, *second);
}

}  // namespace

Result Restyle(NodeState &node, const Properties &look) {
  return node.Edit([&](Properties &record) { record = look; });
}

Result SetPosition(NodeState &node, int x, int y) {
  const auto across = Checked(app::kItemX, x);
  const auto down = Checked(app::kItemY, y);
  return With(node, Both(across, down),
              [](Properties &record, const std::pair<int, int> &place) {
                record.item.x = place.first;
                record.item.y = place.second;
              });
}

Result SetWidth(NodeState &node, const Length &width) {
  return With(
      node, LengthWire(width, app::kItemWidth),
      [](Properties &record, std::int32_t v) { record.item.width = v; });
}

Result SetHeight(NodeState &node, const Length &height) {
  return With(
      node, LengthWire(height, app::kItemHeight),
      [](Properties &record, std::int32_t v) { record.item.height = v; });
}

Result SetMinSize(NodeState &node, Size size) {
  const auto width = Checked(app::kItemMinWidth, size.width);
  const auto height = Checked(app::kItemMinHeight, size.height);
  return With(node, Both(width, height),
              [](Properties &record, const std::pair<int, int> &sides) {
                record.item.min_width = sides.first;
                record.item.min_height = sides.second;
              });
}

Result SetMaxSize(NodeState &node, const Length &width, const Length &height) {
  return With(node,
              Both(LengthWire(width, app::kItemMaxWidth),
                   LengthWire(height, app::kItemMaxHeight)),
              [](Properties &record,
                 const std::pair<std::int32_t, std::int32_t> &sides) {
                record.item.max_width = sides.first;
                record.item.max_height = sides.second;
              });
}

Result SetGrow(NodeState &node, int grow) {
  return With(node, Checked(kGrowBounds, grow), [](Properties &record, int v) {
    record.item.grow = static_cast<std::uint16_t>(v);
  });
}

Result SetGrowShares(std::span<const GrowShare> shares) {
  const auto set = [](NodeState &node, std::uint16_t grow) {
    return node.Edit([grow](Properties &record) { record.item.grow = grow; });
  };
  std::vector<std::uint16_t> held;
  for (const auto &[node, grow] : shares) {
    held.push_back(node->Props().item.grow);
    if (const auto taken = set(*node, grow); !taken) {
      // Putting one back takes no room, as its node is already due.
      for (std::size_t index = 0; index + 1 < held.size(); ++index) {
        [[maybe_unused]] const auto back =
            set(*shares[index].node, held[index]);
      }
      return taken;
    }
  }
  return {};
}

Result SetShrink(NodeState &node, int shrink) {
  return With(node, Checked(app::kItemShrink, shrink),
              [](Properties &record, int v) {
                record.item.shrink = static_cast<std::uint16_t>(v);
              });
}

Result SetAlignSelf(NodeState &node, AlignSelf align) {
  return node.Edit(
      [&](Properties &record) { record.item.align_self = ToWire(align); });
}

Result SetOpacity(NodeState &node, int opacity) {
  return With(node, Checked(kOpacityBounds, opacity),
              [](Properties &record, int v) {
                record.item.opacity = static_cast<std::uint8_t>(v);
              });
}

Result SetOffset(NodeState &node, Offset x, Offset y) {
  return With(
      node, Both(OffsetWire(x), OffsetWire(y)),
      [](Properties &record, const std::pair<std::string, std::string> &axes) {
        record.item.offset_x = axes.first;
        record.item.offset_y = axes.second;
      });
}

Result SetLabel(NodeState &node, std::string label) {
  return node.Edit([&](Properties &record) {
    record.item.label = std::move(label);
    record.custom_label = true;
  });
}

Result SetTransition(NodeState &node, Property property,
                     const Duration &duration, Easing easing) {
  const auto wire = DurationWire(duration);
  if (!wire) {
    return std::unexpected(wire.error());
  }
  app::SetTransition message;
  message.property = ToWire(property);
  message.duration = *wire;
  message.easing = ToWire(easing);
  return node.AddMotion(std::move(message));
}

Result Animate(NodeState &node, Property property, const Animation &animation) {
  const auto values = Both(KeyframeWire(property, animation.from),
                           KeyframeWire(property, animation.to));
  const auto timing = Both(DurationWire(animation.duration),
                           Checked(app::kAnimateRepeat, animation.repeat));
  const auto checked = Both(values, timing);
  if (!checked) {
    return std::unexpected(checked.error());
  }
  app::Animate message;
  message.property = ToWire(property);
  message.from = checked->first.first;
  message.to = checked->first.second;
  message.duration = checked->second.first;
  message.easing = ToWire(animation.easing);
  message.repeat = static_cast<std::uint16_t>(checked->second.second);
  message.alternate = animation.alternate;
  return node.AddMotion(std::move(message));
}

Result StopAnimation(NodeState &node, Property property) {
  app::StopAnimation message;
  message.property = ToWire(property);
  return node.AddMotion(message);
}

Result SetGap(NodeState &node, const Metric &gap) {
  return With(node, MetricWire(gap),
              [](Properties &record, const std::string &v) { record.gap = v; });
}

Result SetPadding(NodeState &node, const Metric &top, const Metric &right,
                  const Metric &bottom, const Metric &left) {
  const auto top_wire = MetricWire(top);
  const auto right_wire = MetricWire(right);
  const auto bottom_wire = MetricWire(bottom);
  const auto left_wire = MetricWire(left);
  const auto sides =
      Both(Both(top_wire, right_wire), Both(bottom_wire, left_wire));
  return With(node, sides, [](Properties &record, const auto &pairs) {
    record.container.padding_top = pairs.first.first;
    record.container.padding_right = pairs.first.second;
    record.container.padding_bottom = pairs.second.first;
    record.container.padding_left = pairs.second.second;
  });
}

Result SetJustify(NodeState &node, Justify justify) {
  return node.Edit(
      [&](Properties &record) { record.justify = ToWire(justify); });
}

Result SetAlign(NodeState &node, Align align) {
  return node.Edit(
      [&](Properties &record) { record.align_items = ToWire(align); });
}

Result SetFill(NodeState &node, std::string_view colour) {
  return With(node, NameWire(colour),
              [](Properties &record, const std::string &v) {
                record.container.fill = v;
              });
}

Result SetBorder(NodeState &node, std::string_view colour, int width) {
  return With(
      node, Both(NameWire(colour), Checked(app::kContainerBorderWidth, width)),
      [](Properties &record, const std::pair<std::string, int> &border) {
        record.container.border = border.first;
        record.container.border_width =
            static_cast<std::uint8_t>(border.second);
      });
}

Result SetRadius(NodeState &node, const Metric &radius) {
  return With(node, MetricWire(radius),
              [](Properties &record, const std::string &v) {
                record.container.radius = v;
              });
}

Result SetCorners(NodeState &node, const Corners &corners) {
  return node.Edit([&](Properties &record) {
    record.container.radius_corners = CornerBits(corners);
  });
}

Result SetBorderEdges(NodeState &node, const Edges &edges) {
  return node.Edit([&](Properties &record) {
    record.container.border_edges = EdgeBits(edges);
  });
}

Result SetClip(NodeState &node, bool clip) {
  return node.Edit([&](Properties &record) { record.container.clip = clip; });
}

Result SetHidden(NodeState &node, bool hidden) {
  return node.Edit([&](Properties &record) { record.hidden = hidden; });
}

Result SetReportSize(NodeState &node, bool report) {
  return node.Edit([&](Properties &record) { record.report_size = report; });
}

Result SetScrollsBoth(NodeState &node, bool both) {
  return node.Edit([&](Properties &record) {
    record.axes = both ? app::ScrollAxes::kBoth : app::ScrollAxes::kVertical;
  });
}

Result SetKeepsCenter(NodeState &node, bool keeps) {
  return node.Edit([&](Properties &record) { record.keep_center = keeps; });
}

namespace {

// Whether `stop` is a node under `box`.
bool IsUnder(const NodeState &box, const NodeState &stop) {
  for (const NodeState *up = stop.Parent(); up != nullptr; up = up->Parent()) {
    if (up == &box) {
      return true;
    }
  }
  return false;
}

}  // namespace

Result SetFocusStop(NodeState &node, const NodeState *stop) {
  if (const auto inside = Mapped(scene::CheckFocusStop(
          stop == nullptr ? -1 : static_cast<std::int32_t>(stop->Id()),
          stop != nullptr && IsUnder(node, *stop)));
      !inside) {
    return inside;
  }
  return node.Edit([&](Properties &record) { record.focus_stop = stop; });
}

namespace {

// Whether `pane` is a box among the children of `node`'s parent.
bool IsSiblingBox(const NodeState &node, const NodeState *pane) {
  const NodeState *parent = node.Parent();
  if (parent == nullptr || pane == nullptr ||
      pane->NodeKind() != scene::Kind::kBox) {
    return false;
  }
  return std::ranges::find(parent->Children(), pane) !=
         parent->Children().end();
}

}  // namespace

Result SetDivider(NodeState &node, const DividerShape &shape) {
  if (const auto fits = Mapped(scene::CheckDivider(
          IsSiblingBox(node, shape.pane), shape.least, shape.most));
      !fits) {
    return fits;
  }
  return node.Edit([&](Properties &record) {
    record.divider_pane = shape.pane;
    record.divider_width = shape.width;
    record.divider_min = shape.least;
    record.divider_max = shape.most;
    record.item.enabled = shape.enabled;
  });
}

Result SetText(NodeState &node, std::string text) {
  return node.Edit([&](Properties &record) {
    if (!record.custom_label) {
      record.item.label = LabelFor(text);
    }
    record.text = std::move(text);
  });
}

Result SetFont(NodeState &node, std::string_view font) {
  return With(
      node, NameWire(font),
      [](Properties &record, const std::string &v) { record.font = v; });
}

Result SetColour(NodeState &node, std::string_view colour) {
  return With(
      node, NameWire(colour),
      [](Properties &record, const std::string &v) { record.colour = v; });
}

Result SetTextAlign(NodeState &node, TextAlign align) {
  return node.Edit([&](Properties &record) { record.align = ToWire(align); });
}

Result SetWrap(NodeState &node, Wrap wrap) {
  return node.Edit([&](Properties &record) { record.wrap = ToWire(wrap); });
}

Result SetMaxLines(NodeState &node, int lines) {
  return With(node, Checked(app::kSetTextMaxLines, lines),
              [](Properties &record, int v) {
                record.max_lines = static_cast<std::uint16_t>(v);
              });
}

Result SetOverflow(NodeState &node, Overflow overflow) {
  return node.Edit(
      [&](Properties &record) { record.overflow = ToWire(overflow); });
}

Result SetEnabled(NodeState &node, bool enabled) {
  return node.Edit([&](Properties &record) { record.item.enabled = enabled; });
}

Result SetFocusRing(NodeState &node, bool on) {
  return node.Edit([&](Properties &record) { record.item.focus_ring = on; });
}

namespace {

using display::protocol::app::ChoiceState;

ChoiceState WireOf(ChoiceMark mark) {
  switch (mark) {
    case ChoiceMark::kOn:
      return ChoiceState::kOn;
    case ChoiceMark::kMixed:
      return ChoiceState::kMixed;
    case ChoiceMark::kOff:
      break;
  }
  return ChoiceState::kOff;
}

}  // namespace

Result SetChoiceMark(NodeState &node, ChoiceMark mark) {
  if (node.Props().choice_state == WireOf(mark)) {
    return {};
  }
  return node.Edit(
      [&](Properties &record) { record.choice_state = WireOf(mark); });
}

ChoiceMark ChoiceMarkOf(const NodeState &node) {
  switch (node.Props().choice_state) {
    case ChoiceState::kOn:
      return ChoiceMark::kOn;
    case ChoiceState::kMixed:
      return ChoiceMark::kMixed;
    case ChoiceState::kOff:
      break;
  }
  return ChoiceMark::kOff;
}

Result SetTooltip(NodeState &node, std::string text, const NodeState *beside) {
  return node.Edit([&](Properties &record) {
    record.tooltip = std::move(text);
    record.tooltip_ever = true;
    record.tooltip_beside = beside;
  });
}

Result SetOn(NodeState &node, bool on) {
  if (node.Props().on == on) {
    return {};
  }
  return node.Edit([&](Properties &record) { record.on = on; });
}

Result SetHoverEvents(NodeState &node, bool wanted) {
  return node.Edit([&](Properties &record) { record.hover_events = wanted; });
}

Result SetButtonLabelAndText(
    NodeState &node, std::string text, std::string_view previous,
    const std::function<Result(std::string)> &set_text) {
  if (const auto labelled = SetButtonLabel(node, text); !labelled) {
    return labelled;
  }
  const Result set = set_text(std::move(text));
  if (!set) {
    [[maybe_unused]] const auto restored = SetButtonLabel(node, previous);
  }
  return set;
}

Result SetButtonLabel(NodeState &node, std::string_view text) {
  return node.Edit([&](Properties &record) {
    if (!record.custom_label) {
      record.item.label = LabelFor(text);
    }
  });
}

Result SetFieldText(NodeState &node, std::string text) {
  return node.Edit([&](Properties &record) { record.text = std::move(text); });
}

std::expected<std::shared_ptr<const AreaTextBody>, Error> SetAreaText(
    NodeState &node, std::string_view text, TextMemory &memory) {
  if (node.Area() == nullptr) {
    return std::unexpected(Error::kOutOfRange);
  }
  if (const auto room = node.CheckRoom(1); !room) {
    return std::unexpected(room.error());
  }
  auto body = node.Area()->Set(text, memory);
  if (body) {
    node.AreaSetQueued();
  }
  return body;
}

Result SetPlaceholder(NodeState &node, std::string text) {
  return node.Edit([&](Properties &record) {
    if (!record.custom_label) {
      record.item.label = LabelFor(text);
    }
    record.placeholder = std::move(text);
  });
}

Result SetMaxLength(NodeState &node, int length) {
  return With(node, Checked(app::kSetFieldMaxLength, length),
              [](Properties &record, int v) {
                record.max_length = static_cast<std::uint16_t>(v);
              });
}

Result SetRowCount(NodeState &node, int rows) {
  return With(node, Checked(app::kSetListRows, rows),
              [](Properties &record, int v) {
                record.rows = static_cast<std::uint32_t>(v);
              });
}

Result CheckRoom(const NodeState &node, std::size_t more) {
  return node.CheckRoom(more);
}

Result SetRowHeight(NodeState &node, int height) {
  return With(node, Checked(app::kSetListRowHeight, height),
              [](Properties &record, int v) { record.row_height = v; });
}

Result SetPixels(NodeState &node, std::shared_ptr<const SealedPixels> pixels,
                 int width, int height, bool alpha) {
  return node.Edit([&](Properties &record) {
    record.pixels = std::move(pixels);
    record.pixel_width = static_cast<std::uint32_t>(width);
    record.pixel_height = static_cast<std::uint32_t>(height);
    record.alpha = alpha;
  });
}

Result ReplaceChild(NodeState &parent, NodeState *old_child, NodeState &next) {
  // Tested with the old child gone, before anything changes, so a refusal
  // leaves it where it is, however big it is.
  if (const auto fits = parent.CheckReplacement(old_child, next); !fits) {
    return fits;
  }
  if (old_child != nullptr) {
    parent.Release(*old_child);
  }
  return parent.Adopt(next);
}

Result FillParent(NodeState &content) {
  return content.Edit([](Properties &record) { record.item.grow = kFillGrow; });
}

}  // namespace solibre::toolkit::detail::edit
