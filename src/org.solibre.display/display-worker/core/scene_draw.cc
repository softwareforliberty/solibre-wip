#include "scene_draw.h"

#include <cstddef>
#include <optional>
#include <ranges>
#include <string_view>
#include <variant>
#include <vector>

#include "drawing/colour.h"
#include "drawing/draw_list.h"
#include "drawing/geometry.h"
#include "drawing/glyphs.h"
#include "drawing/text_line.h"
#include "drawing/theme.h"
#include "layout.h"
#include "protocol/app.h"
#include "scene_tree.h"
#include "tokens.h"

namespace solibre::display {
namespace {

using protocol::app::NodeKind;
using protocol::app::TextAlign;

// What drawing a tree reads besides the node.
struct Context {
  const Tree *tree;
  const Layout *layout;
  const Theme *theme;
  Variant variant;
  TextShaper *shaper;
  double scale;
};

RectF DeviceBox(const Context &context, NodeId id) {
  if (id == 0) {
    const PixelRect size = BufferSize(*context.tree, context.scale);
    return {0, 0, static_cast<double>(size.width),
            static_cast<double>(size.height)};
  }
  return ToDevice(context.layout->Box(id).value_or(RectF{}), context.scale);
}

// The clip of a command: the box above's, cut to this node's own box when
// `own` is wanted.
std::optional<PixelRect> CutTo(const std::optional<PixelRect> &clip,
                               const PixelRect &box) {
  return clip ? Intersect(*clip, box) : box;
}

// What a container kind draws and pads, which a box, a button, a scroll, a
// list and a field draw alike until their own looks (R20 to R24) come.
const Container *ContainerOf(const Node &node) {
  const Container *container = nullptr;
  std::visit(
      [&](const auto &props) {
        if constexpr (requires { props.container; }) {
          container = &props.container;
        }
      },
      node.props);
  return container;
}

void DrawBox(DrawList &list, const Context &context, const Container &container,
             const RectF &box, const std::optional<PixelRect> &clip) {
  const double radius =
      ResolveRadius(*context.theme, container.radius) * context.scale;
  const Colour fill =
      ResolveColour(*context.theme, context.variant, container.fill);
  if (fill.alpha > 0) {
    list.emplace_back(FillRoundedRect{box, radius, fill, clip});
  }
  const Colour border =
      ResolveColour(*context.theme, context.variant, container.border);
  if (container.border_width > 0 && border.alpha > 0) {
    list.emplace_back(StrokeRoundedRect{
        box, radius, container.border_width * context.scale, border, clip});
  }
}

void DrawText(DrawList &list, const Context &context, const TextProps &props,
              const RectF &box, const std::optional<PixelRect> &clip) {
  const Colour colour =
      ResolveColour(*context.theme, context.variant, props.colour);
  if (props.text.empty() || colour.alpha == 0) {
    return;
  }
  const FontId font = ResolveFont(*context.theme, props.font);
  DrawTextLine(
      list, context.shaper->Shape(font, props.text), box,
      props.align == TextAlign::kCentre ? Align::kCentre : Align::kStart,
      colour, CutTo(clip, RoundOut(box)));
}

void DrawSurface(DrawList &list, const Context &context,
                 const SurfaceProps &props, const RectF &box,
                 const std::optional<PixelRect> &clip) {
  if (props.pixels == nullptr) {
    return;
  }
  const int left = DevicePixels(static_cast<int>(box.x), context.scale);
  const int top = DevicePixels(static_cast<int>(box.y), context.scale);
  const PixelRect dest{
      left, top,
      DevicePixels(static_cast<int>(box.x + box.width), context.scale) - left,
      DevicePixels(static_cast<int>(box.y + box.height), context.scale) - top};
  list.emplace_back(DrawImage{
      {*props.pixels, props.pixel_width, props.pixel_height, props.pixel_width},
      dest,
      clip});
}

// One node's own commands, and the clip its children draw under.
std::optional<PixelRect> DrawOne(DrawList &list, const Context &context,
                                 NodeId id,
                                 const std::optional<PixelRect> &clip) {
  const Node &node = *context.tree->Find(id);
  const RectF box = DeviceBox(context, id);
  if (const auto *text = std::get_if<TextProps>(&node.props)) {
    DrawText(list, context, *text, box, clip);
  } else if (const auto *surface = std::get_if<SurfaceProps>(&node.props)) {
    DrawSurface(list, context, *surface,
                context.layout->Box(id).value_or(RectF{}), clip);
  } else if (const Container *container = ContainerOf(node)) {
    DrawBox(list, context, *container, box, clip);
    if (container->clip || node.kind == NodeKind::kField) {
      return CutTo(clip, RoundOut(box));
    }
  }
  return clip;
}

// A node still to draw, and the clip it draws under.
struct Pending {
  NodeId id;
  std::optional<PixelRect> clip;
};

// Every node in drawing order: a node, then its children in order.
void DrawTree(DrawList &list, const Context &context) {
  std::vector<Pending> stack = {{0, std::nullopt}};
  while (!stack.empty()) {
    const Pending next = stack.back();
    stack.pop_back();
    const std::optional<PixelRect> below =
        DrawOne(list, context, next.id, next.clip);
    const Node &node = *context.tree->Find(next.id);
    for (const NodeId child : std::views::reverse(node.children)) {
      stack.push_back({child, below});
    }
  }
}

}  // namespace

void DrawWindow(DrawList &list, const Tree &tree, const Layout &layout,
                const Theme &theme, Variant variant, TextShaper &shaper,
                double scale) {
  const Context context{&tree, &layout, &theme, variant, &shaper, scale};
  Colour background = ResolveColour(theme, variant, "window.background");
  background.alpha = kOpaque;
  const PixelRect size = BufferSize(tree, scale);
  list.emplace_back(FillRect{
      {0, 0, static_cast<double>(size.width), static_cast<double>(size.height)},
      background,
      std::nullopt});
  DrawTree(list, context);
}

PixelRect DeviceBounds(const RectF &box, double scale) {
  return RoundOut(ToDevice(box, scale));
}

namespace {

// The boxes of every node in a subtree of a tree, in a layout that has them.
void AddBoxes(Region &damage, const Layout &layout, const Tree &tree,
              NodeId root, double scale) {
  for (const NodeId id : tree.Subtree(root)) {
    if (const auto box = layout.Box(id)) {
      damage.Add(DeviceBounds(*box, scale));
    }
  }
}

}  // namespace

Region ChangeDamage(const ChangedWindow &changed, const Layout &before,
                    const Tree &before_tree, const Layout &after,
                    const Tree &after_tree, double scale) {
  Region damage;
  const auto add = [&](const Layout &layout, NodeId id) {
    if (const auto box = layout.Box(id)) {
      damage.Add(DeviceBounds(*box, scale));
    }
  };
  for (const NodeChange &change : changed.nodes) {
    add(before, change.node);
    add(after, change.node);
    if (change.reclips) {
      AddBoxes(damage, before, before_tree, change.node, scale);
      AddBoxes(damage, after, after_tree, change.node, scale);
    }
  }
  // A box that moved or was resized without a change of its own, because
  // something above it or beside it changed.
  for (const NodeId id : after.Ids()) {
    const auto was = before.Box(id);
    const auto is = after.Box(id);
    if (was && is && DeviceBounds(*was, scale) != DeviceBounds(*is, scale)) {
      damage.Add(DeviceBounds(*was, scale));
      damage.Add(DeviceBounds(*is, scale));
    }
  }
  return damage;
}

PixelRect BufferSize(const Tree &tree, double scale) {
  return {0, 0, DevicePixels(tree.Width(), scale),
          DevicePixels(tree.Height(), scale)};
}

}  // namespace solibre::display
