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

// A switch's knob, a circle over its track (system-settings R11).
void DrawKnob(DrawList &list, const ResolvedNode &node) {
  if (node.knob.Empty() || node.knob_colour.alpha == 0) {
    return;
  }
  list.emplace_back(FillRoundedRect{AsRect(node.knob), node.knob_radius,
                                    node.knob_colour, node.clip});
}

// A slider: its track, its fill to the knob, and the knob with its border.
void DrawSlider(DrawList &list, const ResolvedNode &node) {
  if (!node.slider_track.Empty()) {
    list.emplace_back(FillRoundedRect{AsRect(node.slider_track),
                                      node.slider_track_radius,
                                      node.slider_track_colour, node.clip});
  }
  if (!node.slider_fill.Empty()) {
    list.emplace_back(FillRoundedRect{AsRect(node.slider_fill),
                                      node.slider_track_radius,
                                      node.slider_fill_colour, node.clip});
  }
  list.emplace_back(FillRoundedRect{AsRect(node.knob), node.knob_radius,
                                    node.knob_colour, node.clip});
  if (node.knob_border_width > 0 && node.knob_border_colour.alpha > 0) {
    list.emplace_back(StrokeRoundedRect{AsRect(node.knob), node.knob_radius,
                                        node.knob_border_width,
                                        node.knob_border_colour, node.clip});
  }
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
  const RectF outer{node.device.x - grow, node.device.y - grow,
                    node.device.width + 2 * grow,
                    node.device.height + 2 * grow};
  list.emplace_back(StrokeRoundedRect{outer, node.ring_radius, grow,
                                      node.ring_colour, node.clip});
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
  list.emplace_back(
      FillRect{AsRect(node.band), node.track_colour, node.child_clip});
  list.emplace_back(FillRoundedRect{AsRect(node.thumb), node.thumb_radius,
                                    node.thumb_colour, node.child_clip});
}

// A scroll's bar across its bottom edge, drawn as the bar down is.
void DrawBarAcross(DrawList &list, const ResolvedNode &node) {
  list.emplace_back(FillRect{AsRect(node.band_across), node.track_across_colour,
                             node.child_clip});
  list.emplace_back(FillRoundedRect{AsRect(node.thumb_across),
                                    node.thumb_radius, node.thumb_across_colour,
                                    node.child_clip});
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
    case NodeKind::kSlider:
      DrawSlider(list, node);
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

// Whether a node's scroll bar across is drawn for a damage.
bool BarAcrossDrawn(const ResolvedNode &node, const Region &damage) {
  return !node.band_across.Empty() && node.track_across_colour.alpha > 0 &&
         Meets(damage, node.band_across);
}

// Whether a node's scroll bar is drawn for a damage.
bool BarDrawn(const ResolvedNode &node, const Region &damage) {
  return !node.band.Empty() && node.track_colour.alpha > 0 &&
         Meets(damage, node.band);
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
    if (RingDrawn(node, damage)) {
      DrawRing(list, node, frame.scale);
    }
  }
  // An indicator or a bar is over the whole of its node's content, as it is
  // drawn last.
  for (const ResolvedNode &node : frame.nodes) {
    if (!node.indicator.Empty() && Meets(damage, node.indicator)) {
      DrawIndicator(list, node);
    }
    if (BarDrawn(node, damage)) {
      DrawBar(list, node);
    }
    if (BarAcrossDrawn(node, damage)) {
      DrawBarAcross(list, node);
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
