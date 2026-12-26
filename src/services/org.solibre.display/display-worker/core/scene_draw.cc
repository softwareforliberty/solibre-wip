#include "scene_draw.h"

#include <algorithm>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include "box_shape.h"
#include "drawing/colour.h"
#include "drawing/draw_list.h"
#include "drawing/geometry.h"
#include "frame.h"
#include "protocol/app.h"
#include "scene/text_layout.h"
#include "scene_tree.h"

namespace solibre::display {
namespace {

using protocol::app::NodeKind;

// The ring is 2 units wide and 2 units outside the box.
constexpr double kRingUnits = 2.0;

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

bool AllOn(const BoxCorners &corners) { return corners == BoxCorners{}; }

bool AllOn(const BoxEdges &edges) { return edges == BoxEdges{}; }

// A box's fill and border. With every corner and edge on, they are the
// rounded rectangles of a box that chooses none; otherwise polygons that
// leave a corner square and an edge bare (toolkit-polish R53).
void DrawBox(DrawList &list, const ResolvedNode &node) {
  const RectF box = AsRect(node.device);
  const bool rounded = AllOn(node.corners);
  if (node.fill.alpha > 0) {
    if (rounded) {
      list.emplace_back(
          FillRoundedRect{box, node.radius, node.fill, node.clip});
    } else {
      list.emplace_back(FillPolygon{BoxOutline(box, node.radius, node.corners),
                                    node.fill, node.clip});
    }
  }
  if (node.border_width <= 0 || node.border.alpha == 0) {
    return;
  }
  if (rounded && AllOn(node.edges)) {
    list.emplace_back(StrokeRoundedRect{box, node.radius, node.border_width,
                                        node.border, node.clip});
    return;
  }
  for (std::vector<PointF> &polygon : BorderPolygons(
           box, node.radius, node.corners, node.edges, node.border_width)) {
    list.emplace_back(FillPolygon{std::move(polygon), node.border, node.clip});
  }
}

// A switch's knob, a circle over its track (system-settings R11).
void DrawKnob(DrawList &list, const ResolvedNode &node) {
  if (node.knob.Empty() || node.knob_colour.alpha == 0) {
    return;
  }
  list.emplace_back(FillRoundedRect{AsRect(node.knob), node.knob_radius,
                                    node.knob_colour, node.clip});
}

// The lines of a node's text, each run from its place on the line's baseline.
void DrawText(DrawList &list, const ResolvedNode &node) {
  if (node.text == nullptr || node.colour.alpha == 0) {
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

// The shown lines of a text area, each run from its place on the line's
// baseline, which is the line's ascender below its top.
void DrawAreaText(DrawList &list, const ResolvedNode &node) {
  if (node.colour.alpha == 0) {
    return;
  }
  for (const AreaLineShown &shown : node.area_lines) {
    const TextLine &line = shown.layout->lines.at(shown.index);
    for (const PlacedRun &placed : line.runs) {
      list.emplace_back(DrawGlyphs{
          placed.run,
          {shown.origin.x + line.x + placed.x, shown.origin.y + line.ascender},
          node.colour,
          node.child_clip});
    }
  }
}

void DrawSurface(DrawList &list, const ResolvedNode &node) {
  if (node.pixels == nullptr) {
    return;
  }
  list.emplace_back(
      DrawImage{{*node.pixels, node.pixel_width, node.pixel_height,
                 node.pixel_width, node.pixels_alpha},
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

// A field's selection, behind its text (R29).
void DrawSelection(DrawList &list, const ResolvedNode &node) {
  if (node.selection_colour.alpha == 0) {
    return;
  }
  for (const PixelRect &rect : node.selection) {
    list.emplace_back(
        FillRect{AsRect(rect), node.selection_colour, node.child_clip});
  }
}

// A field's caret, over its text (R28).
void DrawCaret(DrawList &list, const ResolvedNode &node) {
  if (node.caret.Empty() || node.caret_colour.alpha == 0) {
    return;
  }
  list.emplace_back(
      FillRect{AsRect(node.caret), node.caret_colour, node.child_clip});
}

// The ring of the focused control, 2 units wide around its box (R24).
void DrawRing(DrawList &list, const ResolvedNode &node, double scale) {
  const double grow = kRingUnits * scale;
  const PixelRect &base = node.RingBox();
  const RectF outer{base.x - grow, base.y - grow, base.width + 2 * grow,
                    base.height + 2 * grow};
  if (AllOn(node.corners) || &base != &node.device) {
    list.emplace_back(StrokeRoundedRect{outer, node.ring_radius, grow,
                                        node.ring_colour, node.clip});
    return;
  }
  // A corner that is off has a square ring; the polygon is the ring's center
  // line, half its width inside its outer edge (R53).
  const double half = grow / 2;
  const RectF centre{outer.x + half, outer.y + half, outer.width - grow,
                     outer.height - grow};
  list.emplace_back(
      StrokePolygon{BoxOutline(centre, node.ring_radius - half, node.corners),
                    grow, node.ring_colour, node.clip});
}

// A scroll or list's indicator, a thumb over its content, clipped to its box
// (R40).
void DrawIndicator(DrawList &list, const ResolvedNode &node) {
  if (node.indicator.Empty() || node.indicator_colour.alpha == 0) {
    return;
  }
  list.emplace_back(
      FillRect{AsRect(node.indicator), node.indicator_colour, node.child_clip});
}

// A scroll or list's scroll bar: its track over the band and its thumb with
// rounded ends over that, clipped to the node's box (R72).
void DrawBar(DrawList &list, const ResolvedNode &node) {
  for (const auto &[band, thumb] : {std::pair{node.band, node.thumb},
                                    std::pair{node.band_x, node.thumb_x}}) {
    if (band.Empty()) {
      continue;
    }
    list.emplace_back(
        FillRect{AsRect(band), node.track_colour, node.child_clip});
    list.emplace_back(FillRoundedRect{AsRect(thumb), node.thumb_radius,
                                      node.thumb_colour, node.child_clip});
  }
}

// A grid's parts, back to front: filled rectangles, and texts from their
// places, each cut to its own clip (R14).
void DrawGrid(DrawList &list, const ResolvedNode &node) {
  DrawBox(list, node);
  for (const GridPart &part : node.grid_parts) {
    if (part.text == nullptr) {
      list.emplace_back(FillRect{AsRect(part.rect), part.fill, part.clip});
      continue;
    }
    for (const TextLine &line : part.text->lines) {
      for (const PlacedRun &placed : line.runs) {
        list.emplace_back(DrawGlyphs{placed.run,
                                     {part.origin.x + line.x + placed.x,
                                      part.origin.y + line.top + line.ascender},
                                     part.colour,
                                     part.clip});
      }
    }
  }
}

// A choice's mark inside its box, `unit` device pixels to a unit: a check of
// two strokes (a polygon is closed, so each is a two-point one), a dash or a
// dot (toolkit-showcase R22, R23).
// The numbers are the mark's drawing in the 16-unit box (Stock widgets).
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
void DrawChoiceMark(DrawList &list, const ResolvedNode &node) {
  const RectF box = AsRect(node.choice_box);
  const double unit = node.choice_unit;
  const auto at = [&](double x, double y) {
    return PointF{box.x + x * unit, box.y + y * unit};
  };
  switch (node.choice_mark) {
    case ResolvedNode::ChoiceMark::kCheck:
      list.emplace_back(StrokePolygon{{at(4, 8.5), at(7, 11.5)},
                                      2 * unit,
                                      node.choice_mark_colour,
                                      node.clip});
      list.emplace_back(StrokePolygon{{at(7, 11.5), at(12, 5)},
                                      2 * unit,
                                      node.choice_mark_colour,
                                      node.clip});
      break;
    case ResolvedNode::ChoiceMark::kDash:
      list.emplace_back(
          FillRect{{box.x + 4 * unit, box.y + 7 * unit, 8 * unit, 2 * unit},
                   node.choice_mark_colour,
                   node.clip});
      break;
    case ResolvedNode::ChoiceMark::kDot:
      list.emplace_back(FillRoundedRect{
          {box.x + 5 * unit, box.y + 5 * unit, 6 * unit, 6 * unit},
          3 * unit,
          node.choice_mark_colour,
          node.clip});
      break;
    case ResolvedNode::ChoiceMark::kNone:
      break;
  }
}

// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

// A choice's mark box, filled (a clear fill draws none) and bordered 1 unit
// always, then its mark. The choice's own box is drawn by `DrawBox`, whose
// fill is the app's, none for the toolkit's (toolkit-showcase R22).
void DrawChoice(DrawList &list, const ResolvedNode &node) {
  DrawBox(list, node);
  if (node.choice_box.Empty()) {
    return;
  }
  const RectF box = AsRect(node.choice_box);
  if (node.choice_fill.alpha > 0) {
    list.emplace_back(
        FillRoundedRect{box, node.choice_radius, node.choice_fill, node.clip});
  }
  list.emplace_back(StrokeRoundedRect{box, node.choice_radius, node.choice_unit,
                                      node.choice_border, node.clip});
  DrawChoiceMark(list, node);
}

// The tooltip over the window, after every node (toolkit-showcase R47): its
// box, its border and its one line of text, cut to the window.
void DrawTooltip(DrawList &list, const ResolvedTooltip &tooltip,
                 const PixelRect &window) {
  const RectF box = AsRect(tooltip.box);
  list.emplace_back(FillRoundedRect{box, tooltip.radius, tooltip.fill, window});
  if (tooltip.border_width > 0 && tooltip.border.alpha > 0) {
    list.emplace_back(StrokeRoundedRect{
        box, tooltip.radius, tooltip.border_width, tooltip.border, window});
  }
  if (tooltip.text == nullptr || tooltip.colour.alpha == 0) {
    return;
  }
  for (const TextLine &line : tooltip.text->lines) {
    for (const PlacedRun &placed : line.runs) {
      list.emplace_back(
          DrawGlyphs{placed.run,
                     {tooltip.text_origin.x + line.x + placed.x,
                      tooltip.text_origin.y + line.top + line.ascender},
                     tooltip.colour,
                     tooltip.box});
    }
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
      DrawSelection(list, node);
      DrawText(list, node);
      DrawCaret(list, node);
      break;
    case NodeKind::kList:
      DrawBox(list, node);
      DrawPlaceholders(list, node);
      break;
    case NodeKind::kTextArea:
      DrawBox(list, node);
      DrawSelection(list, node);
      DrawAreaText(list, node);
      DrawCaret(list, node);
      break;
    case NodeKind::kSwitch:
      DrawBox(list, node);
      DrawKnob(list, node);
      break;
    case NodeKind::kChoice:
      DrawChoice(list, node);
      break;
    case NodeKind::kGrid:
      DrawGrid(list, node);
      break;
    default:  // A box, button or scroll: its box alone.
      DrawBox(list, node);
      break;
  }
}

// Whether a node's focus ring is drawn for a damage.
bool RingDrawn(const ResolvedNode &node, const Region &damage) {
  return !node.ring.Empty() && node.ring_colour.alpha > 0 &&
         (Meets(damage, node.ring) || Meets(damage, node.visible));
}

// Whether a node's scroll bar is drawn for a damage.
bool BarDrawn(const ResolvedNode &node, const Region &damage) {
  return node.track_colour.alpha > 0 &&
         ((!node.band.Empty() && Meets(damage, node.band)) ||
          (!node.band_x.Empty() && Meets(damage, node.band_x)));
}

// An indicator or a bar is over the whole of its node's content, as it is
// drawn last.
void DrawOverlays(DrawList &list, const ResolvedNode &node,
                  const Region &damage) {
  if (!node.indicator.Empty() && Meets(damage, node.indicator)) {
    DrawIndicator(list, node);
  }
  if (BarDrawn(node, damage)) {
    DrawBar(list, node);
  }
}

// One layer of a frame: the nodes of the window's content, or the overlaid
// nodes (toolkit-polish R27) with what they hold. The nodes, then their
// indicators and bars, then their focus rings, so a ring is above every other
// node of its layer (R52).
void DrawLayer(DrawList &list, const ResolvedFrame &frame, const Region &damage,
               bool overlaid) {
  const auto in_layer = [overlaid](const ResolvedNode &node) {
    return (node.overlay_root >= 0) == overlaid;
  };
  for (const ResolvedNode &node : frame.nodes) {
    if (in_layer(node) && !node.visible.Empty() &&
        Meets(damage, node.visible)) {
      DrawNode(list, node);
    }
  }
  for (const ResolvedNode &node : frame.nodes) {
    if (in_layer(node)) {
      DrawOverlays(list, node, damage);
    }
  }
  for (const ResolvedNode &node : frame.nodes) {
    if (in_layer(node) && RingDrawn(node, damage)) {
      DrawRing(list, node, frame.scale);
    }
  }
}

}  // namespace

void DrawFrame(DrawList &list, const ResolvedFrame &frame,
               const Region &damage) {
  list.emplace_back(
      FillRect{AsRect(frame.content), frame.background, std::nullopt});
  DrawLayer(list, frame, damage, false);
  DrawLayer(list, frame, damage, true);
  // The tooltip is over everything (toolkit-showcase R47).
  if (frame.tooltip && Meets(damage, frame.tooltip->box)) {
    DrawTooltip(list, *frame.tooltip, frame.content);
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
