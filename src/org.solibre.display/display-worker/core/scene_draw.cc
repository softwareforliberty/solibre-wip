#include "scene_draw.h"

#include <algorithm>
#include <memory>
#include <optional>

#include "drawing/colour.h"
#include "drawing/draw_list.h"
#include "drawing/geometry.h"
#include "frame.h"
#include "protocol/app.h"
#include "scene_tree.h"
#include "text_layout.h"

namespace solibre::display {
namespace {

using protocol::app::NodeKind;

RectF AsRect(const PixelRect &rect) {
  return {static_cast<double>(rect.x), static_cast<double>(rect.y),
          static_cast<double>(rect.width), static_cast<double>(rect.height)};
}

// Whether any rectangle of the damage meets the rectangle.
bool Meets(const Region &damage, const PixelRect &rect) {
  return std::ranges::any_of(damage.Rects(), [&](const PixelRect &held) {
    return !Intersect(held, rect).Empty();
  });
}

void DrawBox(DrawList &list, const ResolvedNode &node) {
  const RectF box = AsRect(node.device);
  if (node.fill.alpha > 0) {
    list.emplace_back(FillRoundedRect{box, node.radius, node.fill, node.clip});
  }
  if (node.border_width > 0 && node.border.alpha > 0) {
    list.emplace_back(StrokeRoundedRect{box, node.radius, node.border_width,
                                        node.border, node.clip});
  }
}

// The lines of a node's text, each run from its place on the line's baseline.
void DrawText(DrawList &list, const ResolvedNode &node) {
  if (node.text == nullptr) {
    return;
  }
  for (const TextLine &line : node.text->lines) {
    for (const PlacedRun &placed : line.runs) {
      list.emplace_back(
          DrawGlyphs{placed.run,
                     {node.text_origin.x + line.x + placed.x,
                      node.text_origin.y + line.top + line.ascender},
                     node.colour,
                     node.visible});
    }
  }
}

void DrawSurface(DrawList &list, const ResolvedNode &node) {
  if (node.pixels == nullptr) {
    return;
  }
  list.emplace_back(DrawImage{
      {*node.pixels, node.pixel_width, node.pixel_height, node.pixel_width},
      node.device,
      node.clip,
      node.opacity});
}

// A list's rows that its app has not built, each a box in one colour, clipped
// to the list.
void DrawPlaceholders(DrawList &list, const ResolvedNode &node) {
  if (node.placeholder.alpha == 0) {
    return;
  }
  for (const PixelRect &rect : node.placeholders) {
    list.emplace_back(
        FillRoundedRect{AsRect(rect), 0, node.placeholder, node.child_clip});
  }
}

void DrawNode(DrawList &list, const ResolvedNode &node) {
  switch (node.kind) {
    case NodeKind::kText:
      DrawText(list, node);
      break;
    case NodeKind::kSurface:
      DrawSurface(list, node);
      break;
    case NodeKind::kRegion:
      break;
    case NodeKind::kField:
      DrawBox(list, node);
      DrawText(list, node);
      break;
    case NodeKind::kList:
      DrawBox(list, node);
      DrawPlaceholders(list, node);
      break;
    case NodeKind::kBox:
    case NodeKind::kButton:
    case NodeKind::kScroll:
      DrawBox(list, node);
      break;
  }
}

}  // namespace

void DrawFrame(DrawList &list, const ResolvedFrame &frame,
               const Region &damage) {
  list.emplace_back(
      FillRect{AsRect(frame.content), frame.background, std::nullopt});
  for (const ResolvedNode &node : frame.nodes) {
    if (!node.visible.Empty() && Meets(damage, node.visible)) {
      DrawNode(list, node);
    }
  }
}

PixelRect DeviceBounds(const RectF &box, double scale) {
  return RoundOut(ToDevice(box, scale));
}

PixelRect BufferSize(const Tree &tree, double scale) {
  return {0, 0, DevicePixels(tree.Width(), scale),
          DevicePixels(tree.Height(), scale)};
}

}  // namespace solibre::display
