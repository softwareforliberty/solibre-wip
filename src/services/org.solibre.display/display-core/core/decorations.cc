#include "decorations.h"

#include <array>
#include <optional>

#include "drawing/colour.h"
#include "drawing/draw_list.h"
#include "drawing/geometry.h"
#include "drawing/glyphs.h"
#include "drawing/roles.h"
#include "drawing/text_line.h"
#include "drawing/theme.h"
#include "windows.h"

namespace solibre::display {

namespace {

// The title is kept this far from both ends of the title bar's width.
constexpr int kTitleMargins = 64;
constexpr int kCloseDiameter = 12;
constexpr double kCloseRadius = kCloseDiameter / 2.0;

RectF Unit(const PixelRect &box) {
  return {static_cast<double>(box.x), static_cast<double>(box.y),
          static_cast<double>(box.width), static_cast<double>(box.height)};
}

// A box of logical units, in device pixels.
RectF Device(const PixelRect &box, double scale) {
  return ToDevice(Unit(box), scale);
}

ColourRole TitleFill(const Window &window, bool focused, bool not_responding) {
  if (window.unresponsive || not_responding) {
    return ColourRole::kWindowTitleFillUnresponsive;
  }
  return focused ? ColourRole::kWindowTitleFill
                 : ColourRole::kWindowTitleFillInactive;
}

// The four strips of the border: the frame less the title bar and content.
void DrawBorder(DrawList &list, const FrameBoxes &boxes, const Colour &colour,
                double scale) {
  const PixelRect &frame = boxes.frame;
  const std::array<PixelRect, 4> strips = {{
      {frame.x, frame.y, frame.width, kFrameBorder},
      {frame.x, frame.Bottom() - kFrameBorder, frame.width, kFrameBorder},
      {frame.x, frame.y, kFrameBorder, frame.height},
      {frame.Right() - kFrameBorder, frame.y, kFrameBorder, frame.height},
  }};
  for (const PixelRect &strip : strips) {
    list.emplace_back(FillRect{Device(strip, scale), colour, std::nullopt});
  }
}

}  // namespace

FrameBoxes FrameGeometry(const PixelRect &content) {
  FrameBoxes boxes;
  boxes.frame = FrameOf(content);
  boxes.content = content;
  boxes.title_bar = {content.x, content.y - kTitleBarHeight, content.width,
                     kTitleBarHeight};
  boxes.title_clip = {content.x + (kTitleMargins / 2), boxes.title_bar.y,
                      content.width - kTitleMargins, kTitleBarHeight};
  boxes.close_square = {content.x + kCloseCentreX - (kCloseSquare / 2),
                        content.y - kCloseCentreY - (kCloseSquare / 2),
                        kCloseSquare, kCloseSquare};
  boxes.close_circle = {content.x + kCloseCentreX - (kCloseDiameter / 2),
                        content.y - kCloseCentreY - (kCloseDiameter / 2),
                        kCloseDiameter, kCloseDiameter};
  return boxes;
}

void DrawDecorations(DrawList &list, const Window &window, bool focused,
                     bool hovered, bool not_responding,
                     const ResolvedTheme &theme, TextShaper &shaper,
                     double scale) {
  const FrameBoxes boxes = FrameGeometry(window.content);
  DrawBorder(list, boxes, theme.At(ColourRole::kWindowBorder), scale);
  list.emplace_back(FillRect{
      Device(boxes.title_bar, scale),
      theme.At(TitleFill(window, focused, not_responding)), std::nullopt});
  // `unresponsive` takes precedence: its title is the app's own.
  const bool marked = not_responding && !window.unresponsive;
  const GlyphRun title =
      shaper.Shape(theme.IdOf(FontRole::kWindowTitle),
                   marked ? window.title + " (not responding)" : window.title);
  const PixelRect clip = RoundOut(Device(boxes.title_clip, scale));
  DrawTextLine(list, title, Device(boxes.title_bar, scale), Align::kCentre,
               theme.At(ColourRole::kWindowTitleText), clip);
  // A window without the close button draws no circle for it (R10).
  if (window.buttons.HasClose()) {
    list.emplace_back(
        FillRoundedRect{Device(boxes.close_circle, scale), kCloseRadius * scale,
                        theme.At(hovered ? ColourRole::kWindowCloseFillHover
                                         : ColourRole::kWindowCloseFill),
                        std::nullopt});
  }
  if (window.unresponsive) {
    list.emplace_back(FillRect{Device(boxes.content, scale),
                               theme.At(ColourRole::kWindowUnresponsiveOverlay),
                               std::nullopt});
  }
}

}  // namespace solibre::display
