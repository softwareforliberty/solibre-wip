#include "scene.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "drawing/colour.h"
#include "drawing/draw_list.h"
#include "drawing/geometry.h"
#include "drawing/glyphs.h"
#include "drawing/roles.h"
#include "drawing/theme.h"

namespace solibre::display {
namespace {

// The scene's fixed sizes, in logical units.
constexpr double kCardWidth = 480;
constexpr double kCardHeight = 260;
constexpr double kFieldHeight = 36;
constexpr double kFieldTextInset = 8;
constexpr double kButtonWidth = 120;
constexpr double kButtonHeight = 36;
constexpr double kBorderWidth = 1;
constexpr double kHalf = 0.5;

constexpr std::string_view kTitleText = "Solibre";
constexpr std::string_view kLabelText = "Type something:";
constexpr std::string_view kLightButtonText = "Dark";
constexpr std::string_view kDarkButtonText = "Light";

// The cursor's polygon from its hotspot, in logical units.
constexpr std::array<PointF, 7> kCursor = {
    {{0, 0}, {0, 16}, {4, 12}, {7, 18}, {9, 17}, {6, 11}, {11, 11}}};
// Its bounds' corners: (-1, -1) to (12, 19).
constexpr RectF kCursorBounds = {-1, -1, 13, 20};

double TextHeight(const GlyphRun &run) { return run.ascender - run.descender; }

// A box in logical units, in device pixels.
RectF Box(double x, double y, double width, double height, double scale) {
  return ToDevice({x, y, width, height}, scale);
}

// A text's box: its place and width in logical units, and its height in device
// pixels, as the shaper gives it.
RectF TextBox(double x, double y, double width, double height, double scale) {
  return {x * scale, y * scale, width * scale, height};
}

// The box cut to the outer box, the part of it that lies inside.
RectF Within(const RectF &box, const RectF &outer) {
  const double left = std::max(box.x, outer.x);
  const double top = std::max(box.y, outer.y);
  const double right = std::min(box.x + box.width, outer.x + outer.width);
  const double bottom = std::min(box.y + box.height, outer.y + outer.height);
  return {left, top, std::max(0.0, right - left), std::max(0.0, bottom - top)};
}

ColourRole ButtonFill(ButtonState state) {
  switch (state) {
    case ButtonState::kPressed:
      return ColourRole::kButtonFillPressed;
    case ButtonState::kHovered:
      return ColourRole::kButtonFillHover;
    case ButtonState::kIdle:
      break;
  }
  return ColourRole::kButtonFill;
}

// Adds a shaped text with its origin on the baseline, clipped to `clip`.
void AddText(DrawList &list, TextShaper &shaper, FontRole font,
             std::string_view text, const RectF &box, const RectF &clip,
             double ascender, bool centred, const Colour &colour) {
  auto run = std::make_shared<const GlyphRun>(shaper.Shape(font, text));
  const double indent = centred ? (box.width - run->advance) * kHalf : 0;
  list.emplace_back(DrawGlyphs{std::move(run),
                               {box.x + indent, box.y + ascender},
                               colour,
                               RoundOut(clip)});
}

}  // namespace

int ScreenGeometry::LogicalWidth() const {
  return static_cast<int>(std::floor(width / scale));
}

int ScreenGeometry::LogicalHeight() const {
  return static_cast<int>(std::floor(height / scale));
}

SceneLayout Layout(const ScreenGeometry &screen, const ResolvedTheme &theme,
                   TextShaper &shaper) {
  const double scale = screen.scale;
  const double padding = theme.At(SpacingRole::kCardPadding);
  const double gap = theme.At(SpacingRole::kCardGap);
  const GlyphRun title = shaper.Shape(FontRole::kTitle, kTitleText);
  const GlyphRun label = shaper.Shape(FontRole::kBody, kLabelText);
  const GlyphRun body = shaper.Shape(FontRole::kBody, "");
  // The shaper works in device pixels; the scene's positions are logical.
  const double title_height = TextHeight(title) / scale;
  const double label_height = TextHeight(label) / scale;
  const double body_height = TextHeight(body) / scale;

  const double card_x =
      std::floor((screen.LogicalWidth() - kCardWidth) * kHalf);
  const double card_y =
      std::floor((screen.LogicalHeight() - kCardHeight) * kHalf);
  const double inner_x = card_x + padding;
  const double inner_width = kCardWidth - 2 * padding;
  const double title_y = card_y + padding;
  const double label_y = std::floor(title_y + title_height + gap);
  const double field_y = std::floor(label_y + label_height + gap);
  const double text_y =
      std::floor(field_y + (kFieldHeight - body_height) * kHalf);
  const double button_x = card_x + kCardWidth - padding - kButtonWidth;
  const double button_y = card_y + kCardHeight - padding - kButtonHeight;
  const double button_text_y =
      std::floor(button_y + (kFieldHeight - body_height) * kHalf);

  SceneLayout layout;
  layout.scale = scale;
  layout.screen = {0, 0, static_cast<double>(screen.width),
                   static_cast<double>(screen.height)};
  layout.card = Box(card_x, card_y, kCardWidth, kCardHeight, scale);
  layout.title =
      TextBox(inner_x, title_y, inner_width, TextHeight(title), scale);
  layout.label =
      TextBox(inner_x, label_y, inner_width, TextHeight(label), scale);
  layout.field = Box(inner_x, field_y, inner_width, kFieldHeight, scale);
  layout.field_text =
      TextBox(inner_x + kFieldTextInset, text_y,
              inner_width - 2 * kFieldTextInset, TextHeight(body), scale);
  layout.field_text_clip = Within(layout.field_text, layout.field);
  layout.button = Box(button_x, button_y, kButtonWidth, kButtonHeight, scale);
  layout.button_text =
      TextBox(button_x, button_text_y, kButtonWidth, TextHeight(body), scale);
  layout.title_ascender = title.ascender;
  layout.body_ascender = body.ascender;
  return layout;
}

void DrawScene(DrawList &list, const SceneLayout &layout,
               const SceneState &state, const ResolvedTheme &theme,
               TextShaper &shaper) {
  const double scale = layout.scale;
  Colour background = theme.At(ColourRole::kDesktopBackground);
  background.alpha = kOpaque;
  list.emplace_back(FillRect{layout.screen, background, std::nullopt});

  const double card_radius = theme.At(RadiusRole::kCardRadius) * scale;
  list.emplace_back(FillRoundedRect{
      layout.card, card_radius, theme.At(ColourRole::kCardFill), std::nullopt});
  list.emplace_back(
      StrokeRoundedRect{layout.card, card_radius, kBorderWidth * scale,
                        theme.At(ColourRole::kCardBorder), std::nullopt});
  AddText(list, shaper, FontRole::kTitle, kTitleText, layout.title,
          layout.title, layout.title_ascender, false,
          theme.At(ColourRole::kTextTitle));
  AddText(list, shaper, FontRole::kBody, kLabelText, layout.label, layout.label,
          layout.body_ascender, false, theme.At(ColourRole::kTextSecondary));

  const double field_radius = theme.At(RadiusRole::kFieldRadius) * scale;
  list.emplace_back(FillRoundedRect{layout.field, field_radius,
                                    theme.At(ColourRole::kFieldFill),
                                    std::nullopt});
  list.emplace_back(
      StrokeRoundedRect{layout.field, field_radius, kBorderWidth * scale,
                        theme.At(ColourRole::kFieldBorder), std::nullopt});
  if (!state.field_text.empty()) {
    AddText(list, shaper, FontRole::kBody, state.field_text, layout.field_text,
            layout.field_text_clip, layout.body_ascender, false,
            theme.At(ColourRole::kTextBody));
  }

  list.emplace_back(FillRoundedRect{
      layout.button, theme.At(RadiusRole::kButtonRadius) * scale,
      theme.At(ButtonFill(state.button)), std::nullopt});
  AddText(list, shaper, FontRole::kBody,
          state.variant == Variant::kLight ? kLightButtonText : kDarkButtonText,
          layout.button_text, layout.button_text, layout.body_ascender, true,
          theme.At(ColourRole::kButtonText));
}

void DrawCursor(DrawList &list, const PointF &pointer, double scale,
                const ResolvedTheme &theme) {
  const double hotspot_x = std::floor(pointer.x);
  const double hotspot_y = std::floor(pointer.y);
  std::vector<PointF> points;
  points.reserve(kCursor.size());
  for (const PointF &point : kCursor) {
    points.push_back(
        {hotspot_x + point.x * scale, hotspot_y + point.y * scale});
  }
  list.emplace_back(
      FillPolygon{points, theme.At(ColourRole::kCursorFill), std::nullopt});
  list.emplace_back(StrokePolygon{std::move(points), kBorderWidth * scale,
                                  theme.At(ColourRole::kCursorBorder),
                                  std::nullopt});
}

PixelRect CursorBounds(const PointF &pointer, double scale) {
  const RectF at_hotspot = ToDevice(kCursorBounds, scale);
  return RoundOut({std::floor(pointer.x) + at_hotspot.x,
                   std::floor(pointer.y) + at_hotspot.y, at_hotspot.width,
                   at_hotspot.height});
}

}  // namespace solibre::display
