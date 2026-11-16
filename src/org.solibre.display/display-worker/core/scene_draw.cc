#include "scene_draw.h"

#include <cstddef>
#include <optional>
#include <ranges>
#include <string_view>
#include <vector>

#include "drawing/colour.h"
#include "drawing/draw_list.h"
#include "drawing/geometry.h"
#include "drawing/glyphs.h"
#include "drawing/text_line.h"
#include "drawing/theme.h"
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
  const UnitRect box = context.tree->BoxOf(id).value_or(UnitRect{});
  return ToDevice(
      {static_cast<double>(box.x), static_cast<double>(box.y),
       static_cast<double>(box.width), static_cast<double>(box.height)},
      context.scale);
}

// The clip of a command: the box above's, cut to this node's own box when
// `own` is wanted.
std::optional<PixelRect> CutTo(const std::optional<PixelRect> &clip,
                               const PixelRect &box) {
  return clip ? Intersect(*clip, box) : box;
}

void DrawBox(DrawList &list, const Context &context, const Node &node,
             const RectF &box, const std::optional<PixelRect> &clip) {
  const double radius =
      ResolveRadius(*context.theme, node.radius) * context.scale;
  const Colour fill = ResolveColour(*context.theme, context.variant, node.fill);
  if (fill.alpha > 0) {
    list.emplace_back(FillRoundedRect{box, radius, fill, clip});
  }
  const Colour border =
      ResolveColour(*context.theme, context.variant, node.border);
  if (node.border_width > 0 && border.alpha > 0) {
    list.emplace_back(StrokeRoundedRect{
        box, radius, node.border_width * context.scale, border, clip});
  }
}

void DrawText(DrawList &list, const Context &context, const Node &node,
              const RectF &box, const std::optional<PixelRect> &clip) {
  const Colour colour =
      ResolveColour(*context.theme, context.variant, node.colour);
  if (node.text.empty() || colour.alpha == 0) {
    return;
  }
  const FontId font = ResolveFont(*context.theme, node.font);
  DrawTextLine(
      list, context.shaper->Shape(font, node.text), box,
      node.align == TextAlign::kCentre ? Align::kCentre : Align::kStart, colour,
      CutTo(clip, RoundOut(box)));
}

void DrawSurface(DrawList &list, const Context &context, const Node &node,
                 const UnitRect &box, const std::optional<PixelRect> &clip) {
  if (node.pixels == nullptr) {
    return;
  }
  const int left = DevicePixels(box.x, context.scale);
  const int top = DevicePixels(box.y, context.scale);
  const PixelRect dest{left, top,
                       DevicePixels(box.x + box.width, context.scale) - left,
                       DevicePixels(box.y + box.height, context.scale) - top};
  list.emplace_back(DrawImage{
      {*node.pixels, node.pixel_width, node.pixel_height, node.pixel_width},
      dest,
      clip});
}

// One node's own commands, and the clip its children draw under.
std::optional<PixelRect> DrawOne(DrawList &list, const Context &context,
                                 NodeId id,
                                 const std::optional<PixelRect> &clip) {
  const Node &node = *context.tree->Find(id);
  const RectF box = DeviceBox(context, id);
  switch (node.kind) {
    case NodeKind::kBox:
      DrawBox(list, context, node, box, clip);
      return node.clip ? CutTo(clip, RoundOut(box)) : clip;
    case NodeKind::kText:
      DrawText(list, context, node, box, clip);
      break;
    case NodeKind::kSurface:
      DrawSurface(list, context, node,
                  context.tree->BoxOf(id).value_or(UnitRect{}), clip);
      break;
    case NodeKind::kRegion:
      break;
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

void DrawWindow(DrawList &list, const Tree &tree, const Theme &theme,
                Variant variant, TextShaper &shaper, double scale) {
  const Context context{&tree, &theme, variant, &shaper, scale};
  Colour background = ResolveColour(theme, variant, "window.background");
  background.alpha = kOpaque;
  const PixelRect size = BufferSize(tree, scale);
  list.emplace_back(FillRect{
      {0, 0, static_cast<double>(size.width), static_cast<double>(size.height)},
      background,
      std::nullopt});
  DrawTree(list, context);
}

PixelRect DeviceBounds(const UnitRect &box, double scale) {
  return RoundOut(ToDevice(
      {static_cast<double>(box.x), static_cast<double>(box.y),
       static_cast<double>(box.width), static_cast<double>(box.height)},
      scale));
}

Region ChangeDamage(const ChangedWindow &changed, double scale) {
  Region damage;
  for (const NodeChange &change : changed.nodes) {
    damage.Add(DeviceBounds(change.old_box, scale));
    damage.Add(DeviceBounds(change.new_box, scale));
  }
  return damage;
}

PixelRect BufferSize(const Tree &tree, double scale) {
  return {0, 0, DevicePixels(tree.Width(), scale),
          DevicePixels(tree.Height(), scale)};
}

PixelRect NodeBounds(const Tree &tree, NodeId node, double scale) {
  if (node == 0) {
    return BufferSize(tree, scale);
  }
  const std::optional<UnitRect> box = tree.BoxOf(node);
  return box ? DeviceBounds(*box, scale) : PixelRect{};
}

}  // namespace solibre::display
