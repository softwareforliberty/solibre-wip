#include "layout.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <map>
#include <optional>
#include <utility>
#include <variant>
#include <vector>

#include "drawing/geometry.h"
#include "drawing/theme.h"
#include "protocol/app.h"
#include "scene/text_layout.h"
#include "scene/theme_fonts.h"
#include "scene/values.h"
#include "scene_tree.h"
#include "tokens.h"

namespace solibre::display {
namespace {

using protocol::app::Align;
using protocol::app::AlignSelf;
using protocol::app::Direction;
using protocol::app::Justify;
using protocol::app::NodeKind;
using protocol::app::Overlay;

constexpr double kUnbounded = std::numeric_limits<double>::infinity();

// A switch's auto size in units (system-settings R11, Scene nodes).
constexpr double kSwitchWidth = 40;
constexpr double kSwitchHeight = 24;

// A node's padding on each side, 0 for a kind that has none.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// Plain values that the layout reads.
struct Edges {
  double left = 0;
  double top = 0;
  double right = 0;
  double bottom = 0;

  [[nodiscard]] double Horizontal() const { return left + right; }
  [[nodiscard]] double Vertical() const { return top + bottom; }
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

// The flexible layout of a box or button.
const Flex *FlexOf(const Node &node) {
  if (const auto *box = std::get_if<BoxProps>(&node.props)) {
    return &box->flex;
  }
  if (const auto *button = std::get_if<ButtonProps>(&node.props)) {
    return &button->flex;
  }
  if (const auto *choice = std::get_if<ChoiceProps>(&node.props)) {
    return &choice->flex;
  }
  return nullptr;
}

Edges PaddingOf(const Theme &theme, const Node &node) {
  const Container *container = ContainerOf(node);
  if (container == nullptr) {
    return {};
  }
  const ResolvedPadding padding = ResolvePadding(theme, container->padding);
  return {.left = padding.left,
          .top = padding.top,
          .right = padding.right,
          .bottom = padding.bottom};
}

// A length held between its minimum and its maximum (`none` is below 0),
// the minimum winning as CSS has it.
double Bounded(double value, int minimum, int maximum) {
  if (maximum >= 0) {
    value = std::min(value, static_cast<double>(maximum));
  }
  return std::max(value, static_cast<double>(minimum));
}

Align EffectiveAlign(AlignSelf self, Align container) {
  switch (self) {
    case AlignSelf::kStart:
      return Align::kStart;
    case AlignSelf::kCentre:
      return Align::kCentre;
    case AlignSelf::kEnd:
      return Align::kEnd;
    case AlignSelf::kStretch:
      return Align::kStretch;
    case AlignSelf::kAuto:
      break;
  }
  return container;
}

// Which way a flex container runs, and which of an item's lengths are along
// it.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
// A plain value that the layout reads.
struct Axis {
  bool row = true;

  [[nodiscard]] double Main(const SizeD &size) const {
    return row ? size.width : size.height;
  }
  [[nodiscard]] double Cross(const SizeD &size) const {
    return row ? size.height : size.width;
  }
  [[nodiscard]] SizeD Size(double main, double cross) const {
    return row ? SizeD{.width = main, .height = cross}
               : SizeD{.width = cross, .height = main};
  }
  [[nodiscard]] int Length(const Item &item) const {
    return row ? item.width : item.height;
  }
  [[nodiscard]] int Minimum(const Item &item) const {
    return row ? item.min_width : item.min_height;
  }
  [[nodiscard]] int Maximum(const Item &item) const {
    return row ? item.max_width : item.max_height;
  }
  [[nodiscard]] int CrossLength(const Item &item) const {
    return row ? item.height : item.width;
  }
  [[nodiscard]] int CrossMinimum(const Item &item) const {
    return row ? item.min_height : item.min_width;
  }
  [[nodiscard]] int CrossMaximum(const Item &item) const {
    return row ? item.max_height : item.max_width;
  }
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

// One child of a flex container while its main size is worked out.
struct FlexItem {
  const Node *node = nullptr;
  NodeId id = 0;
  double basis = 0;
  double minimum = 0;
  double maximum = kUnbounded;
  double target = 0;
  double size = 0;
  bool frozen = false;
  /// Whether its `align` is `stretch`.
  bool stretched = false;
};

// A flex container's children's sizes, in order, and the gap between them.
struct FlexPlan {
  std::vector<SizeD> sizes;
  double gap = 0;
};

// How big a share of the free space an item takes: its grow factor, or when
// shrinking its shrink factor scaled by its base size.
double Weight(const FlexItem &item, bool growing) {
  return growing ? item.node->item.grow : item.node->item.shrink * item.basis;
}

// One round of CSS's loop: gives each item that isn't frozen its share of
// what is left of `space`, held between its bounds, and says how far the
// bounds moved them in all. `unclamped` keeps what each was given before.
double Distribute(std::vector<FlexItem> &items, bool growing, double space,
                  std::vector<double> &unclamped) {
  double used = 0;
  double weights = 0;
  for (const FlexItem &item : items) {
    used += item.frozen ? item.size : item.basis;
    weights += item.frozen ? 0.0 : Weight(item, growing);
  }
  if (weights <= 0) {
    return 0;
  }
  const double remaining = space - used;
  double violation = 0;
  for (std::size_t i = 0; i < items.size(); ++i) {
    FlexItem &item = items.at(i);
    if (item.frozen) {
      continue;
    }
    unclamped.at(i) =
        item.basis + (remaining * Weight(item, growing) / weights);
    item.size = std::clamp(unclamped.at(i), item.minimum, item.maximum);
    violation += item.size - unclamped.at(i);
  }
  return violation;
}

// Freezes the items the round's bounds moved in the direction of the total
// violation, or every item when there was none.
void Freeze(std::vector<FlexItem> &items, const std::vector<double> &unclamped,
            double violation) {
  for (std::size_t i = 0; i < items.size(); ++i) {
    FlexItem &item = items.at(i);
    const double moved = item.size - unclamped.at(i);
    item.frozen = item.frozen || violation == 0 ||
                  (violation > 0 ? moved > 0 : moved < 0);
  }
}

// The CSS algorithm that resolves flexible lengths for one line: every
// item's main size from its base size, its grow and shrink factors and its
// bounds, in `space`; an unbounded one gives each item its base size held
// between its bounds.
void ResolveFlexible(std::vector<FlexItem> &items, double space) {
  double hypothetical = 0;
  for (FlexItem &item : items) {
    item.target = std::clamp(item.basis, item.minimum, item.maximum);
    item.size = item.target;
    hypothetical += item.target;
  }
  if (!std::isfinite(space)) {
    return;
  }
  const bool growing = hypothetical < space;
  for (FlexItem &item : items) {
    item.frozen =
        Weight(item, growing) == 0 ||
        (growing ? item.basis > item.target : item.basis < item.target);
  }
  std::vector<double> unclamped(items.size(), 0.0);
  for (std::size_t round = 0; round <= items.size(); ++round) {
    const double violation = Distribute(items, growing, space, unclamped);
    if (violation == 0) {
      break;
    }
    Freeze(items, unclamped, violation);
  }
}

// Where the first of `count` items starts along the main axis and how much
// extra space follows each, when `free` is what the items leave over.
std::pair<double, double> JustifyOf(Justify justify, double free,
                                    double count) {
  switch (justify) {
    case Justify::kCentre:
      return {free / 2, 0};
    case Justify::kEnd:
      return {free, 0};
    case Justify::kSpaceBetween:
      return {0, count > 1 && free > 0 ? free / (count - 1) : 0};
    case Justify::kStart:
      break;
  }
  return {0, 0};
}

// An item's offset across the container, from the space it leaves over there.
double AcrossOf(Align align, double left_over) {
  switch (align) {
    case Align::kCentre:
      return left_over / 2;
    case Align::kEnd:
      return left_over;
    case Align::kStart:
    case Align::kStretch:
      break;
  }
  return 0;
}

// What lays one tree out: the tree, the theme and the text layouter, and each
// node's content size at a width, worked out once.
// The tree is at most 32 levels deep (Limits), so the recursions are bounded.
// NOLINTBEGIN(misc-no-recursion)
class Placer {
 public:
  Placer(const Tree &tree, const Theme &theme, TextLayouter &text,
         std::vector<Placement> &entries, std::map<NodeId, std::size_t> &index)
      : tree_(&tree),
        theme_(&theme),
        text_(&text),
        entries_(&entries),
        index_(&index) {}

  void Run(SizeD size) {
    FindPanes();
    Arrange(0, 0, {.x = 0, .y = 0, .width = size.width, .height = size.height},
            size);
  }

 private:
  // R9: each divider's pane takes the divider's width, whatever its own item
  // says, and neither grows nor shrinks. The override is the layout's alone:
  // the tree is read, never copied or changed.
  void FindPanes() {
    for (const NodeId id : tree_->Ids()) {
      const Node &node = *tree_->Find(id);
      const auto *divider = std::get_if<DividerProps>(&node.props);
      if (divider == nullptr || tree_->Find(divider->pane) == nullptr) {
        continue;
      }
      Item item = tree_->Find(divider->pane)->item;
      item.width = item.min_width = item.max_width = divider->width;
      item.grow = 0;
      item.shrink = 0;
      panes_.insert_or_assign(divider->pane, std::move(item));
    }
  }

  // The item a node is laid out by: its own, or its divider's pane override.
  [[nodiscard]] const Item &ItemOf(NodeId id, const Node &node) const {
    const auto found = panes_.find(id);
    return found == panes_.end() ? node.item : found->second;
  }

  // How tall a scroll or list's content is, before its child is known: its
  // padding, and for a list all its rows, built or not. A scroll's child makes
  // its own taller.
  [[nodiscard]] double ContentOf(const Node &node) const {
    const double padding = PaddingOf(*theme_, node).Vertical();
    if (const auto *list = std::get_if<ListProps>(&node.props)) {
      return padding + list->rows * static_cast<double>(list->row_height);
    }
    return padding;
  }

  // The children that are laid out: a hidden box and what is in it has no
  // place and takes no room (R70).
  [[nodiscard]] std::vector<NodeId> LiveChildrenOf(const Node &node) const {
    std::vector<NodeId> live;
    live.reserve(node.children.size());
    for (const NodeId child_id : node.children) {
      const Node &child = *tree_->Find(child_id);
      if (!IsHidden(child) && child.item.overlay == Overlay::kNone) {
        live.push_back(child_id);
      }
    }
    return live;
  }

  // The overlaid children, placed after the flow's: each takes no room, sizes
  // to its content up to half the parent's width, and sits with its bottom
  // leading corner on the parent's (toolkit-polish R27).
  void ArrangeOverlays(const Node &node, std::size_t index,
                       const RectF &space) {
    for (const NodeId child_id : node.children) {
      const Node &child = *tree_->Find(child_id);
      if (child.item.overlay == Overlay::kNone || IsHidden(child)) {
        continue;
      }
      const SizeD wanted = OwnSize(child_id, child);
      const double width = std::min(wanted.width, space.width / 2);
      const SizeD size = OwnSizeAt(child_id, child.item, width);
      Arrange(child_id, index,
              {.x = space.x,
               .y = space.y + space.height - size.height,
               .width = width,
               .height = size.height},
              {.width = space.width, .height = space.height});
    }
  }

  // Records the node's place, then places its children inside it.
  void Arrange(NodeId id, std::size_t parent, const RectF &box,
               const SizeD &basis) {
    const std::size_t index = entries_->size();
    entries_->push_back({.id = id,
                         .parent = id == 0 ? index : parent,
                         .box = box,
                         .basis = basis,
                         .content = std::nullopt,
                         .content_width = std::nullopt});
    index_->emplace(id, index);
    const Node &node = *tree_->Find(id);
    if (node.kind == NodeKind::kScroll || node.kind == NodeKind::kList) {
      entries_->at(index).content = ContentOf(node);
    }
    if (TwoWay(node)) {
      entries_->at(index).content = std::max(box.height, ContentOf(node));
      entries_->at(index).content_width = box.width;
    }
    if (node.children.empty()) {
      return;
    }
    // A frame's children are from its own top-left.
    const RectF space =
        IsFrame(id, node)
            ? RectF{.x = 0, .y = 0, .width = box.width, .height = box.height}
            : box;
    ArrangeFlow(node, index, space);
    ArrangeOverlays(node, index, space);
  }

  // The children in the node's flow.
  void ArrangeFlow(const Node &node, std::size_t index, const RectF &space) {
    const Edges padding = PaddingOf(*theme_, node);
    const SizeD inner{
        .width = std::max(0.0, space.width - padding.Horizontal()),
        .height = std::max(0.0, space.height - padding.Vertical())};
    if (node.kind == NodeKind::kScroll) {
      ArrangeScroll(node, index, space, padding, inner);
    } else if (node.kind == NodeKind::kList) {
      ArrangeList(node, index, space, padding, inner);
    } else if (const Flex *flex = FlexOf(node);
               flex != nullptr && flex->direction != Direction::kNone) {
      ArrangeFlex(node, index, space, padding, inner, *flex);
    } else {
      ArrangeNone(node, index, space, padding, inner);
    }
  }

  void ArrangeNone(const Node &node, std::size_t index, const RectF &space,
                   const Edges &padding, const SizeD &inner) {
    for (const NodeId child_id : LiveChildrenOf(node)) {
      const Node &child = *tree_->Find(child_id);
      SizeD size = OwnSize(child_id, child);
      // A child that grows takes the box's inner width, and one that
      // stretches its inner height (toolkit-showcase R19, R20).
      if (ItemOf(child_id, child).grow > 0) {
        size.width = inner.width;
      }
      if (child.item.align_self == AlignSelf::kStretch) {
        size.height = inner.height;
      }
      Arrange(child_id, index,
              {.x = space.x + padding.left + child.item.x,
               .y = space.y + padding.top + child.item.y,
               .width = size.width,
               .height = size.height},
              inner);
    }
  }

  // Whether the node is a view that scrolls across as well as down (R20).
  [[nodiscard]] static bool TwoWay(const Node &node) {
    const auto *scroll = std::get_if<ScrollProps>(&node.props);
    return scroll != nullptr &&
           scroll->axes == protocol::app::ScrollAxes::kBoth;
  }

  // The width of a two-way view's content (R20): its child's own and the
  // padding, and at least the view's, which `space` is. Never the view's less
  // and plus its padding, which rounding can leave wider than the view.
  [[nodiscard]] double WidthAcross(NodeId child_id, const Node &child,
                                   const RectF &space, const Edges &padding) {
    const double own =
        Bounded(child.item.width >= 0 ? child.item.width
                                      : Content(child_id, kUnbounded).width,
                child.item.min_width, child.item.max_width);
    return std::max(space.width, padding.Horizontal() + own);
  }

  // The scroll's one child, at the scroll's width less padding and as high as
  // it is. A two-way view's is as wide and as high as it is, and at least as
  // large as the view less padding each way (R20).
  void ArrangeScroll(const Node &node, std::size_t index, const RectF &space,
                     const Edges &padding, const SizeD &inner) {
    const std::vector<NodeId> live = LiveChildrenOf(node);
    if (live.empty()) {
      return;
    }
    const NodeId child_id = live.front();
    const Node &child = *tree_->Find(child_id);
    double width = inner.width;
    if (TwoWay(node)) {
      const double content = WidthAcross(child_id, child, space, padding);
      entries_->at(index).content_width = content;
      width = content - padding.Horizontal();
    }
    double height = OwnSizeAt(child_id, child.item, width).height;
    double content = padding.Vertical() + height;
    if (TwoWay(node)) {
      content = std::max(space.height, content);
      height = content - padding.Vertical();
    }
    entries_->at(index).content = content;
    Arrange(child_id, index,
            {.x = space.x + padding.left,
             .y = space.y + padding.top,
             .width = width,
             .height = height},
            inner);
  }

  // A list's rows, each at the list's width and `row-height`.
  void ArrangeList(const Node &node, std::size_t index, const RectF &space,
                   const Edges &padding, const SizeD &inner) {
    const double row_height = std::get<ListProps>(node.props).row_height;
    for (const NodeId child_id : LiveChildrenOf(node)) {
      const Node &child = *tree_->Find(child_id);
      Arrange(child_id, index,
              {.x = space.x + padding.left,
               .y = space.y + padding.top + child.row * row_height,
               .width = inner.width,
               .height = row_height},
              inner);
    }
  }

  void ArrangeFlex(const Node &node, std::size_t index, const RectF &space,
                   const Edges &padding, const SizeD &inner, const Flex &flex) {
    const Axis axis{flex.direction == Direction::kRow};
    const FlexPlan plan = Plan(node, axis, inner.width, inner.height);
    const auto count = static_cast<double>(plan.sizes.size());
    double total = plan.gap * (count - 1);
    for (const SizeD &size : plan.sizes) {
      total += axis.Main(size);
    }
    const double free = axis.Main(inner) - total;
    const auto [position_start, extra] = JustifyOf(flex.justify, free, count);
    double position = position_start;
    const double cross_space = axis.Cross(inner);
    const std::vector<NodeId> live = LiveChildrenOf(node);
    for (std::size_t i = 0; i < plan.sizes.size(); ++i) {
      const NodeId child_id = live.at(i);
      const Node &child = *tree_->Find(child_id);
      const SizeD &size = plan.sizes.at(i);
      const double across =
          AcrossOf(EffectiveAlign(child.item.align_self, flex.align),
                   cross_space - axis.Cross(size));
      const SizeD offset = axis.Size(position, across);
      Arrange(child_id, index,
              {.x = space.x + padding.left + offset.width,
               .y = space.y + padding.top + offset.height,
               .width = size.width,
               .height = size.height},
              inner);
      position += axis.Main(size) + plan.gap + extra;
    }
  }

  // A node's own size: each length its own, `auto` the content size, each
  // held between its bounds.
  SizeD OwnSize(NodeId id, const Node &node) {
    const Item &item = ItemOf(id, node);
    return OwnSizeAt(
        id, item,
        Bounded(item.width >= 0 ? item.width : Content(id, kUnbounded).width,
                item.min_width, item.max_width));
  }

  // A node's size at a given width: the height its own, or the content's at
  // that width.
  SizeD OwnSizeAt(NodeId id, const Item &item, double width) {
    const double height =
        Bounded(item.height >= 0 ? item.height : Content(id, width).height,
                item.min_height, item.max_height);
    return {.width = width, .height = height};
  }

  // An item's length along the main axis before it grows or shrinks.
  double BasisOf(NodeId id, const Item &item, const Axis &axis, double cross) {
    if (axis.Length(item) >= 0) {
      return axis.Length(item);
    }
    return axis.row ? Content(id, kUnbounded).width : Content(id, cross).height;
  }

  // The sizes of a flex container's children when its content box is `width`
  // by `height`, either of which may be unbounded.
  FlexPlan Plan(const Node &node, const Axis &axis, double width,
                double height) {
    const Flex &flex = *FlexOf(node);
    const double space = axis.row ? width : height;
    const double cross_space = axis.row ? height : width;
    FlexPlan plan;
    plan.gap = ResolveSpacing(*theme_, flex.gap);
    std::vector<FlexItem> items;
    std::vector<double> crosses;
    for (const NodeId child_id : LiveChildrenOf(node)) {
      const Node &child = *tree_->Find(child_id);
      const Item &item = ItemOf(child_id, child);
      const bool stretched =
          EffectiveAlign(item.align_self, flex.align) == Align::kStretch;
      // The cross length, which a column's items need to know their height.
      double cross = 0;
      if (!axis.row) {
        cross = CrossSize(child_id, child, axis, stretched, cross_space,
                          kUnbounded);
      }
      FlexItem flexible;
      flexible.stretched = stretched;
      flexible.node = &child;
      flexible.id = child_id;
      flexible.basis = BasisOf(child_id, item, axis, cross);
      flexible.minimum = axis.Minimum(item);
      flexible.maximum =
          axis.Maximum(item) >= 0 ? axis.Maximum(item) : kUnbounded;
      flexible.maximum = std::max(flexible.maximum, flexible.minimum);
      items.push_back(flexible);
      crosses.push_back(cross);
    }
    const double gaps =
        plan.gap * static_cast<double>(items.empty() ? 0 : items.size() - 1);
    ResolveFlexible(items, space - gaps);
    for (std::size_t i = 0; i < items.size(); ++i) {
      const FlexItem &flexible = items.at(i);
      if (axis.row) {
        crosses.at(i) =
            CrossSize(flexible.id, *flexible.node, axis, flexible.stretched,
                      cross_space, flexible.size);
      }
      plan.sizes.push_back(axis.Size(flexible.size, crosses.at(i)));
    }
    return plan;
  }

  // An item's size across its container: its own length, else the whole of
  // the cross space when it stretches, else its content size (at `main` wide
  // for a row's items, which is the width they are given).
  double CrossSize(NodeId id, const Node &node, const Axis &axis,
                   bool stretched, double cross_space, double main) {
    const Item &item = ItemOf(id, node);
    double cross = 0;
    if (axis.CrossLength(item) >= 0) {
      cross = axis.CrossLength(item);
    } else if (stretched && std::isfinite(cross_space)) {
      cross = cross_space;
    } else if (axis.row) {
      cross = Content(id, main).height;
    } else {
      cross = Content(id, kUnbounded).width;
    }
    return Bounded(cross, axis.CrossMinimum(item), axis.CrossMaximum(item));
  }

  // A node's content size at `width` (R13): `width` matters to a text that
  // wraps and to what contains one, and is unbounded when none is offered.
  SizeD Content(NodeId id, double width) {
    const std::pair<NodeId, double> key{id, width};
    if (const auto found = content_.find(key); found != content_.end()) {
      return found->second;
    }
    const SizeD size = ContentOf(*tree_->Find(id), width);
    content_.emplace(key, size);
    return size;
  }

  SizeD ContentOf(const Node &node, double width) {
    if (const auto *text = std::get_if<TextProps>(&node.props)) {
      return TextSize(TextSpecOf(*theme_, *text), text->wrap, width);
    }
    if (node.kind == NodeKind::kSwitch) {
      return {.width = kSwitchWidth, .height = kSwitchHeight};
    }
    const Edges padding = PaddingOf(*theme_, node);
    if (const auto *field = std::get_if<FieldProps>(&node.props)) {
      const TextExtent line =
          text_->MaxContent(FieldSpecOf(*theme_, *field, true));
      const double scale = text_->Scale();
      return {.width = line.width / scale + padding.Horizontal(),
              .height = line.height / scale + padding.Vertical()};
    }
    if (const auto *area = std::get_if<AreaProps>(&node.props)) {
      // Its text is laid out as it is shown: one line of its font.
      const double line =
          text_->LineHeight(ResolveFont(*theme_, area->font)) / text_->Scale();
      return {.width = padding.Horizontal(),
              .height = line + padding.Vertical()};
    }
    if (const auto *surface = std::get_if<SurfaceProps>(&node.props)) {
      return {.width = static_cast<double>(surface->pixel_width),
              .height = static_cast<double>(surface->pixel_height)};
    }
    SizeD size{.width = padding.Horizontal(), .height = padding.Vertical()};
    if (node.kind != NodeKind::kBox && node.kind != NodeKind::kButton &&
        node.kind != NodeKind::kChoice) {
      return size;
    }
    const Flex &flex = *FlexOf(node);
    if (flex.direction == Direction::kNone) {
      return NoneContent(node, size);
    }
    return FlexContent(node, flex, padding, width);
  }

  SizeD TextSize(const TextSpec &spec, protocol::app::TextWrap wrap,
                 double width) {
    const double scale = text_->Scale();
    if (wrap == protocol::app::TextWrap::kWords && std::isfinite(width)) {
      const auto layout = text_->Lay(spec, width * scale);
      return {.width = layout->width / scale, .height = layout->height / scale};
    }
    const TextExtent extent = text_->MaxContent(spec);
    return {.width = extent.width / scale, .height = extent.height / scale};
  }

  // The furthest right and bottom edges of the children, plus `padding`.
  SizeD NoneContent(const Node &node, SizeD padding) {
    double right = 0;
    double bottom = 0;
    for (const NodeId child_id : LiveChildrenOf(node)) {
      const Node &child = *tree_->Find(child_id);
      const SizeD size = OwnSize(child_id, child);
      right = std::max(right, child.item.x + size.width);
      bottom = std::max(bottom, child.item.y + size.height);
    }
    return {.width = padding.width + right, .height = padding.height + bottom};
  }

  // CSS's max-content size of a row or column: its children as they are
  // sized (in `width`, when it is bounded), with the gaps and the padding.
  SizeD FlexContent(const Node &node, const Flex &flex, const Edges &padding,
                    double width) {
    const Axis axis{flex.direction == Direction::kRow};
    const FlexPlan loose = Plan(node, axis, kUnbounded, kUnbounded);
    const FlexPlan fitted =
        std::isfinite(width)
            ? Plan(node, axis, std::max(0.0, width - padding.Horizontal()),
                   kUnbounded)
            : loose;
    // Along the axis the children's max-content sizes add up, as high as the
    // tallest across it; a column's height and a row's wrapped texts follow
    // the width they are given.
    const FlexPlan &along = axis.row ? loose : fitted;
    const FlexPlan &across = axis.row ? fitted : loose;
    double main =
        along.gap *
        static_cast<double>(along.sizes.empty() ? 0 : along.sizes.size() - 1);
    for (const SizeD &size : along.sizes) {
      main += axis.Main(size);
    }
    double cross = 0;
    for (const SizeD &size : across.sizes) {
      cross = std::max(cross, axis.Cross(size));
    }
    const SizeD content = axis.Size(main, cross);
    return {.width = content.width + padding.Horizontal(),
            .height = content.height + padding.Vertical()};
  }

  const Tree *tree_;
  const Theme *theme_;
  TextLayouter *text_;
  std::vector<Placement> *entries_;
  std::map<NodeId, std::size_t> *index_;
  std::map<NodeId, Item> panes_;
  std::map<std::pair<NodeId, double>, SizeD> content_;
};
// NOLINTEND(misc-no-recursion)

bool SameBox(const RectF &a, const RectF &b) {
  return a.x == b.x && a.y == b.y && a.width == b.width && a.height == b.height;
}

}  // namespace

std::optional<RectF> Layout::Box(NodeId id) const {
  const auto found = index_.find(id);
  if (found == index_.end()) {
    return std::nullopt;
  }
  return entries_.at(found->second).box;
}

std::optional<SizeD> Layout::Basis(NodeId id) const {
  const auto found = index_.find(id);
  if (found == index_.end()) {
    return std::nullopt;
  }
  return entries_.at(found->second).basis;
}

std::vector<NodeId> Layout::Ids() const {
  std::vector<NodeId> ids;
  ids.reserve(index_.size());
  for (const auto &entry : index_) {
    ids.push_back(entry.first);
  }
  return ids;
}

std::optional<double> Layout::ContentHeight(NodeId id) const {
  const auto found = index_.find(id);
  return found == index_.end() ? std::nullopt
                               : entries_.at(found->second).content;
}

std::optional<double> Layout::ContentWidth(NodeId id) const {
  const auto found = index_.find(id);
  return found == index_.end() ? std::nullopt
                               : entries_.at(found->second).content_width;
}

std::vector<NodeId> Layout::ChangedFrom(const Layout &before) const {
  std::vector<NodeId> changed;
  for (const Placement &entry : entries_) {
    const std::optional<RectF> was = before.Box(entry.id);
    if (!was || !SameBox(*was, entry.box)) {
      changed.push_back(entry.id);
    }
  }
  std::ranges::sort(changed);
  return changed;
}

double ResolveOffset(const scene::Offset &offset, double basis) {
  return offset.percent ? offset.amount * basis / 100.0 : offset.amount;
}

TextSpec TextSpecOf(const Theme &theme, const TextProps &props) {
  TextSpec spec;
  spec.text = props.text;
  spec.font = ResolveFont(theme, props.font);
  spec.align = props.align;
  spec.wrap = props.wrap;
  spec.max_lines = props.max_lines;
  spec.overflow = props.overflow;
  return spec;
}

TextSpec FieldSpecOf(const Theme &theme, const FieldProps &props,
                     bool placeholder) {
  TextSpec spec;
  spec.text = placeholder ? props.placeholder : props.text;
  spec.font = ResolveFont(theme, props.font);
  return spec;
}

Layout LayOut(const Tree &tree, SizeD size, const Theme &theme,
              TextLayouter &layouter) {
  Layout layout;
  Placer(tree, theme, layouter, layout.entries_, layout.index_).Run(size);
  return layout;
}

}  // namespace solibre::display
