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
  return {.x = static_cast<double>(rect.x),
          .y = static_cast<double>(rect.y),
          .width = static_cast<double>(rect.width),
          .height = static_cast<double>(rect.height)};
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
      list.emplace_back(FillRoundedRect{.rect = box,
                                        .radius = node.radius,
                                        .colour = node.fill,
                                        .clip = node.clip});
    } else {
      list.emplace_back(
          FillPolygon{.points = BoxOutline(box, node.radius, node.corners),
                      .colour = node.fill,
                      .clip = node.clip});
    }
  }
  if (node.border_width <= 0 || node.border.alpha == 0) {
    return;
  }
  if (rounded && AllOn(node.edges)) {
    list.emplace_back(StrokeRoundedRect{.rect = box,
                                        .radius = node.radius,
                                        .width = node.border_width,
                                        .colour = node.border,
                                        .clip = node.clip});
    return;
  }
  for (std::vector<PointF> &polygon : BorderPolygons(
           box, node.radius, node.corners, node.edges, node.border_width)) {
    list.emplace_back(FillPolygon{.points = std::move(polygon),
                                  .colour = node.border,
                                  .clip = node.clip});
  }
}

// A switch's knob, a circle over its track (system-settings R11).
void DrawKnob(DrawList &list, const ResolvedNode &node) {
  if (node.knob.Empty() || node.knob_colour.alpha == 0) {
    return;
  }
  list.emplace_back(FillRoundedRect{.rect = AsRect(node.knob),
                                    .radius = node.knob_radius,
                                    .colour = node.knob_colour,
                                    .clip = node.clip});
}

// The lines of a node's text, each run from its place on the line's baseline.
void DrawText(DrawList &list, const ResolvedNode &node) {
  if (node.text == nullptr || node.colour.alpha == 0) {
    return;
  }
  for (const TextLine &line : node.text->lines) {
    for (const PlacedRun &placed : line.runs) {
      list.emplace_back(DrawGlyphs{
          .run = placed.run,
          .origin = {.x = node.text_origin.x + line.x + placed.x,
                     .y = node.text_origin.y + line.top + line.ascender},
          .colour = node.colour,
          .clip = node.text_clip});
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
      list.emplace_back(
          DrawGlyphs{.run = placed.run,
                     .origin = {.x = shown.origin.x + line.x + placed.x,
                                .y = shown.origin.y + line.ascender},
                     .colour = node.colour,
                     .clip = node.child_clip});
    }
  }
}

void DrawSurface(DrawList &list, const ResolvedNode &node) {
  if (node.pixels == nullptr) {
    return;
  }
  list.emplace_back(DrawImage{.source = {.pixels = *node.pixels,
                                         .width = node.pixel_width,
                                         .height = node.pixel_height,
                                         .stride = node.pixel_width,
                                         .premultiplied = node.pixels_alpha},
                              .dest = node.device,
                              .clip = node.clip,
                              .alpha = node.opacity});
}

// A list's rows that its app has not built, each a box in one colour, clipped
// to the list.
void DrawPlaceholders(DrawList &list, const ResolvedNode &node) {
  if (node.placeholder.alpha == 0) {
    return;
  }
  for (const PixelRect &rect : node.placeholders) {
    list.emplace_back(FillRoundedRect{.rect = AsRect(rect),
                                      .radius = 0,
                                      .colour = node.placeholder,
                                      .clip = node.child_clip});
  }
}

// A field's selection, behind its text (R29).
void DrawSelection(DrawList &list, const ResolvedNode &node) {
  if (node.selection_colour.alpha == 0) {
    return;
  }
  for (const PixelRect &rect : node.selection) {
    list.emplace_back(FillRect{.rect = AsRect(rect),
                               .colour = node.selection_colour,
                               .clip = node.child_clip});
  }
}

// A field's caret, over its text (R28).
void DrawCaret(DrawList &list, const ResolvedNode &node) {
  if (node.caret.Empty() || node.caret_colour.alpha == 0) {
    return;
  }
  list.emplace_back(FillRect{.rect = AsRect(node.caret),
                             .colour = node.caret_colour,
                             .clip = node.child_clip});
}

// The ring of the focused control, 2 units wide around its box (R24).
void DrawRing(DrawList &list, const ResolvedNode &node, double scale) {
  const double grow = kRingUnits * scale;
  const PixelRect &base = node.RingBox();
  const RectF outer{.x = base.x - grow,
                    .y = base.y - grow,
                    .width = base.width + 2 * grow,
                    .height = base.height + 2 * grow};
  if (AllOn(node.corners) || &base != &node.device) {
    list.emplace_back(StrokeRoundedRect{.rect = outer,
                                        .radius = node.ring_radius,
                                        .width = grow,
                                        .colour = node.ring_colour,
                                        .clip = node.clip});
    return;
  }
  // A corner that is off has a square ring; the polygon is the ring's center
  // line, half its width inside its outer edge (R53).
  const double half = grow / 2;
  const RectF centre{.x = outer.x + half,
                     .y = outer.y + half,
                     .width = outer.width - grow,
                     .height = outer.height - grow};
  list.emplace_back(StrokePolygon{
      .points = BoxOutline(centre, node.ring_radius - half, node.corners),
      .width = grow,
      .colour = node.ring_colour,
      .clip = node.clip});
}

// A scroll or list's indicator, a thumb over its content, clipped to its box
// (R40).
void DrawIndicator(DrawList &list, const ResolvedNode &node,
                   const ScrollParts &parts) {
  if (parts.indicator.Empty() || parts.indicator_colour.alpha == 0) {
    return;
  }
  list.emplace_back(FillRect{.rect = AsRect(parts.indicator),
                             .colour = parts.indicator_colour,
                             .clip = node.child_clip});
}

// A node's scroll bars: each one's track over its band and its thumb with
// rounded ends over that, clipped to the node's box (R72).
void DrawBar(DrawList &list, const ResolvedNode &node) {
  for (const ScrollParts *parts : {&node.scroll_y, &node.scroll_x}) {
    if (parts->band.Empty() || parts->track_colour.alpha == 0) {
      continue;
    }
    list.emplace_back(FillRect{.rect = AsRect(parts->band),
                               .colour = parts->track_colour,
                               .clip = node.child_clip});
    list.emplace_back(FillRoundedRect{.rect = AsRect(parts->thumb),
                                      .radius = parts->thumb_radius,
                                      .colour = parts->thumb_colour,
                                      .clip = node.child_clip});
  }
}

// A grid's parts, back to front: filled rectangles, and texts from their
// places, each cut to its own clip (R14).
void DrawGrid(DrawList &list, const ResolvedNode &node) {
  DrawBox(list, node);
  for (const GridPart &part : node.grid_parts) {
    if (part.text == nullptr) {
      list.emplace_back(FillRect{
          .rect = AsRect(part.rect), .colour = part.fill, .clip = part.clip});
      continue;
    }
    for (const TextLine &line : part.text->lines) {
      for (const PlacedRun &placed : line.runs) {
        list.emplace_back(DrawGlyphs{
            .run = placed.run,
            .origin = {.x = part.origin.x + line.x + placed.x,
                       .y = part.origin.y + line.top + line.ascender},
            .colour = part.colour,
            .clip = part.clip});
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
    return PointF{.x = box.x + x * unit, .y = box.y + y * unit};
  };
  switch (node.choice_mark) {
    case ResolvedNode::ChoiceMark::kCheck:
      list.emplace_back(StrokePolygon{.points = {at(4, 8.5), at(7, 11.5)},
                                      .width = 2 * unit,
                                      .colour = node.choice_mark_colour,
                                      .clip = node.clip});
      list.emplace_back(StrokePolygon{.points = {at(7, 11.5), at(12, 5)},
                                      .width = 2 * unit,
                                      .colour = node.choice_mark_colour,
                                      .clip = node.clip});
      break;
    case ResolvedNode::ChoiceMark::kDash:
      list.emplace_back(FillRect{.rect = {.x = box.x + 4 * unit,
                                          .y = box.y + 7 * unit,
                                          .width = 8 * unit,
                                          .height = 2 * unit},
                                 .colour = node.choice_mark_colour,
                                 .clip = node.clip});
      break;
    case ResolvedNode::ChoiceMark::kDot:
      list.emplace_back(FillRoundedRect{.rect = {.x = box.x + 5 * unit,
                                                 .y = box.y + 5 * unit,
                                                 .width = 6 * unit,
                                                 .height = 6 * unit},
                                        .radius = 3 * unit,
                                        .colour = node.choice_mark_colour,
                                        .clip = node.clip});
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
    list.emplace_back(FillRoundedRect{.rect = box,
                                      .radius = node.choice_radius,
                                      .colour = node.choice_fill,
                                      .clip = node.clip});
  }
  list.emplace_back(StrokeRoundedRect{.rect = box,
                                      .radius = node.choice_radius,
                                      .width = node.choice_unit,
                                      .colour = node.choice_border,
                                      .clip = node.clip});
  DrawChoiceMark(list, node);
}

// The tooltip over the window, after every node (toolkit-showcase R47): its
// box, its border and its one line of text, cut to the window.
void DrawTooltip(DrawList &list, const ResolvedTooltip &tooltip,
                 const PixelRect &window) {
  const RectF box = AsRect(tooltip.box);
  list.emplace_back(FillRoundedRect{.rect = box,
                                    .radius = tooltip.radius,
                                    .colour = tooltip.fill,
                                    .clip = window});
  if (tooltip.border_width > 0 && tooltip.border.alpha > 0) {
    list.emplace_back(StrokeRoundedRect{.rect = box,
                                        .radius = tooltip.radius,
                                        .width = tooltip.border_width,
                                        .colour = tooltip.border,
                                        .clip = window});
  }
  if (tooltip.text == nullptr || tooltip.colour.alpha == 0) {
    return;
  }
  for (const TextLine &line : tooltip.text->lines) {
    for (const PlacedRun &placed : line.runs) {
      list.emplace_back(DrawGlyphs{
          .run = placed.run,
          .origin = {.x = tooltip.text_origin.x + line.x + placed.x,
                     .y = tooltip.text_origin.y + line.top + line.ascender},
          .colour = tooltip.colour,
          .clip = tooltip.box});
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
  const auto drawn = [&damage](const ScrollParts &parts) {
    return parts.track_colour.alpha > 0 && !parts.band.Empty() &&
           Meets(damage, parts.band);
  };
  return drawn(node.scroll_y) || drawn(node.scroll_x);
}

// An indicator or a bar is over the whole of its node's content, as it is
// drawn last.
void DrawOverlays(DrawList &list, const ResolvedNode &node,
                  const Region &damage) {
  for (const ScrollParts *parts : {&node.scroll_y, &node.scroll_x}) {
    if (!parts->indicator.Empty() && Meets(damage, parts->indicator)) {
      DrawIndicator(list, node, *parts);
    }
  }
  for (const GridPart &strip : node.grid_outline) {
    if (Meets(damage, strip.rect)) {
      list.emplace_back(FillRect{.rect = AsRect(strip.rect),
                                 .colour = strip.fill,
                                 .clip = strip.clip});
    }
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
  list.emplace_back(FillRect{.rect = AsRect(frame.content),
                             .colour = frame.background,
                             .clip = std::nullopt});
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
  return {.x = 0,
          .y = 0,
          .width = DevicePixels(tree.Width(), scale),
          .height = DevicePixels(tree.Height(), scale)};
}

}  // namespace solibre::display
