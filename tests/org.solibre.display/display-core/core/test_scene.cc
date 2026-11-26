// Covers: display-core R16, R18, R21, R22, R25, R26
//
// The scene's boxes at several scales, the commands it draws for each state,
// and the cursor's hotspot on a whole device pixel, all against a fake text
// shaper.
#include "core/cursors.h"
#include "core/scene.h"

#include <cstddef>
#include <variant>
#include <vector>

#include "../../../support/check.h"
#include "../../drawing/fixtures.h"
#include "drawing/colour.h"
#include "drawing/draw_list.h"
#include "drawing/geometry.h"
#include "drawing/roles.h"
#include "drawing/theme.h"

// The numbers below are the layout's, worked out by hand from the spec's
// scene table and the fake shaper's metrics.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::ButtonState;
using solibre::display::Colour;
using solibre::display::ColourRole;
using solibre::display::Command;
using solibre::display::CursorBounds;
using solibre::display::CursorShape;
using solibre::display::DrawCursor;
using solibre::display::DrawGlyphs;
using solibre::display::DrawList;
using solibre::display::DrawScene;
using solibre::display::FillRect;
using solibre::display::FillRoundedRect;
using solibre::display::FontRole;
using solibre::display::Layout;
using solibre::display::PixelRect;
using solibre::display::PointF;
using solibre::display::RectF;
using solibre::display::Resolve;
using solibre::display::ResolvedTheme;
using solibre::display::SceneLayout;
using solibre::display::SceneState;
using solibre::display::ScreenGeometry;
using solibre::display::StrokePolygon;
using solibre::display::StrokeRoundedRect;
using solibre::display::Variant;
using solibre::display::testing::FakeShaper;
using solibre::display::testing::kSampleTitleId;
using solibre::display::testing::SampleColour;
using solibre::display::testing::SampleTheme;

ResolvedTheme Light() { return Resolve(SampleTheme(), Variant::kLight); }

Colour LightColour(ColourRole role) {
  return SampleColour(role, Variant::kLight);
}

bool IsBox(const RectF &box, double x, double y, double width, double height) {
  return box.x == x && box.y == y && box.width == width && box.height == height;
}

bool IsFill(const Command &command, const RectF &rect, const Colour &colour) {
  const auto *fill = std::get_if<FillRect>(&command);
  return fill != nullptr &&
         IsBox(fill->rect, rect.x, rect.y, rect.width, rect.height) &&
         fill->colour == colour && !fill->clip;
}

bool IsRoundedFill(const Command &command, const RectF &rect, double radius,
                   const Colour &colour) {
  const auto *fill = std::get_if<FillRoundedRect>(&command);
  return fill != nullptr &&
         IsBox(fill->rect, rect.x, rect.y, rect.width, rect.height) &&
         fill->radius == radius && fill->colour == colour;
}

bool IsBorder(const Command &command, const RectF &rect, double radius,
              double width, const Colour &colour) {
  const auto *stroke = std::get_if<StrokeRoundedRect>(&command);
  return stroke != nullptr &&
         IsBox(stroke->rect, rect.x, rect.y, rect.width, rect.height) &&
         stroke->radius == radius && stroke->width == width &&
         stroke->colour == colour;
}

// The expected place, colour, clip and length of a shaped text.
struct Text {
  PointF origin;
  Colour colour;
  PixelRect clip;
  std::size_t glyphs = 0;
};

bool IsText(const Command &command, const Text &text) {
  const auto *glyphs = std::get_if<DrawGlyphs>(&command);
  return glyphs != nullptr && glyphs->origin.x == text.origin.x &&
         glyphs->origin.y == text.origin.y && glyphs->colour == text.colour &&
         glyphs->clip == text.clip && glyphs->run->glyphs.size() == text.glyphs;
}

// The scene drawn at 1280 by 800 and scale 1 for a state.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
struct Drawn {
  Drawn(const SceneState &state, Variant variant) {
    const ResolvedTheme theme = Resolve(SampleTheme(), variant);
    layout = Layout({1280, 800, 1}, theme, shaper);
    shaper.ForgetCalls();
    DrawScene(list, layout, state, theme, shaper);
  }

  FakeShaper shaper{1};
  SceneLayout layout;
  DrawList list;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

void TestTheLogicalSizeIsThePixelsOverTheScaleRoundedDown() {
  const ScreenGeometry screen{1280, 800, 1.5};
  CHECK(screen.LogicalWidth() == 853);
  CHECK(screen.LogicalHeight() == 533);
  CHECK((ScreenGeometry{1280, 800, 1}).LogicalWidth() == 1280);
  CHECK((ScreenGeometry{1280, 800, 2}).LogicalHeight() == 400);
}

void TestTheCardAndItsTextsAtScaleOne() {
  FakeShaper shaper(1);
  const SceneLayout layout = Layout({1280, 800, 1}, Light(), shaper);
  CHECK(IsBox(layout.screen, 0, 0, 1280, 800));
  CHECK(IsBox(layout.card, 400, 270, 480, 260));
  CHECK(IsBox(layout.title, 424, 294, 432, 20));
  CHECK(IsBox(layout.label, 424, 322, 432, 16));
}

void TestTheFieldAndButtonAtScaleOne() {
  FakeShaper shaper(1);
  const SceneLayout layout = Layout({1280, 800, 1}, Light(), shaper);
  CHECK(IsBox(layout.field, 424, 346, 432, 36));
  CHECK(IsBox(layout.field_text, 432, 356, 416, 16));
  CHECK(IsBox(layout.button, 736, 470, 120, 36));
  CHECK(IsBox(layout.button_text, 736, 480, 120, 16));
}

// A body font taller than the field's 36 units, as a theme may give.
// Whether the rectangle lies inside the outer one.
bool IsInside(const RectF &box, const RectF &outer) {
  return box.x >= outer.x && box.y >= outer.y &&
         box.x + box.width <= outer.x + outer.width &&
         box.y + box.height <= outer.y + outer.height;
}

void TestTheTypedTextsClipStaysInsideTheFieldForATallFont() {
  FakeShaper shaper(3);
  const SceneLayout layout = Layout({1280, 800, 1}, Light(), shaper);
  CHECK(IsInside(layout.field_text_clip, layout.field));
  // The text's own box is not cut, so its baseline stays where the font
  // centres it, above the field's top for a font taller than the field.
  CHECK(layout.field_text.y < layout.field.y);
}

void TestTheTypedTextOfATallFontKeepsItsBaselineAndIsClippedToTheField() {
  FakeShaper shaper(3);
  const ResolvedTheme theme = Light();
  const SceneLayout layout = Layout({1280, 800, 1}, theme, shaper);
  SceneState state;
  state.field_text = "abc";
  DrawList list;
  DrawScene(list, layout, state, theme, shaper);
  const auto &glyphs = std::get<DrawGlyphs>(list[7]);
  // The 3-times font's ascender is 36.
  CHECK(glyphs.origin.y == layout.field_text.y + 36);
  const PixelRect clip = glyphs.clip.value_or(PixelRect{0, 0, 0, 0});
  CHECK(IsInside(
      {static_cast<double>(clip.x), static_cast<double>(clip.y),
       static_cast<double>(clip.width), static_cast<double>(clip.height)},
      layout.field));
  CHECK(clip.width > 0);
}

void TestTheLayoutAtScaleOneAndAHalf() {
  FakeShaper shaper(1.5);
  const SceneLayout layout = Layout({1280, 800, 1.5}, Light(), shaper);
  CHECK(IsBox(layout.card, 279, 204, 720, 390));
  CHECK(IsBox(layout.title, 315, 240, 648, 30));
  CHECK(IsBox(layout.label, 315, 282, 648, 24));
  CHECK(IsBox(layout.field, 315, 318, 648, 54));
  CHECK(IsBox(layout.field_text, 327, 333, 624, 24));
  CHECK(IsBox(layout.button, 783, 504, 180, 54));
  CHECK(IsBox(layout.button_text, 783, 519, 180, 24));
}

void TestTheLayoutAtScaleTwo() {
  FakeShaper shaper(2);
  const SceneLayout layout = Layout({1280, 800, 2}, Light(), shaper);
  CHECK(IsBox(layout.card, 160, 140, 960, 520));
  CHECK(IsBox(layout.title, 208, 188, 864, 40));
  CHECK(IsBox(layout.label, 208, 244, 864, 32));
  CHECK(IsBox(layout.field, 208, 292, 864, 72));
  CHECK(IsBox(layout.field_text, 224, 312, 832, 32));
  CHECK(IsBox(layout.button, 832, 540, 240, 72));
  CHECK(IsBox(layout.button_text, 832, 560, 240, 32));
}

void TestTheSampleThemesFontIdsAreTheOnesTheFixtureSays() {
  const ResolvedTheme theme = Light();
  CHECK(theme.IdOf(FontRole::kTitle) == kSampleTitleId);
  CHECK(theme.IdOf(FontRole::kBody) ==
        solibre::display::testing::kSampleBodyId);
}

void TestTheLayoutShapesTheTitleTheLabelAndTheFontMetrics() {
  FakeShaper shaper(1);
  const SceneLayout layout = Layout({1280, 800, 1}, Light(), shaper);
  CHECK(layout.scale == 1);
  CHECK(shaper.Calls().size() == 3);
  CHECK(shaper.Calls()[0].first == kSampleTitleId);
  CHECK(shaper.Calls()[0].second == "Solibre");
  CHECK(shaper.Calls()[1].first == solibre::display::testing::kSampleBodyId);
  CHECK(shaper.Calls()[1].second == "Type something:");
  CHECK(shaper.Calls()[2].second.empty());
}

void TestAScreenOddInSizeRoundsTheCardDown() {
  FakeShaper shaper(1);
  const SceneLayout layout = Layout({1001, 701, 1}, Light(), shaper);
  CHECK(layout.card.x == 260);
  CHECK(layout.card.y == 220);
}

void TestTheBackgroundCardAndTextsAreDrawnFirst() {
  const Drawn drawn(SceneState{}, Variant::kLight);
  const SceneLayout &layout = drawn.layout;
  CHECK(drawn.list.size() == 9);
  CHECK(IsFill(drawn.list[0], layout.screen,
               LightColour(ColourRole::kDesktopBackground)));
  CHECK(IsRoundedFill(drawn.list[1], layout.card, 12,
                      LightColour(ColourRole::kCardFill)));
  CHECK(IsBorder(drawn.list[2], layout.card, 12, 1,
                 LightColour(ColourRole::kCardBorder)));
  CHECK(IsText(drawn.list[3], {{424, 310},
                               LightColour(ColourRole::kTextTitle),
                               {424, 294, 432, 20},
                               7}));
  CHECK(IsText(drawn.list[4], {{424, 334},
                               LightColour(ColourRole::kTextSecondary),
                               {424, 322, 432, 16},
                               15}));
}

void TestTheFieldAndButtonAreDrawnLast() {
  const Drawn drawn(SceneState{}, Variant::kLight);
  const SceneLayout &layout = drawn.layout;
  CHECK(IsRoundedFill(drawn.list[5], layout.field, 6,
                      LightColour(ColourRole::kFieldFill)));
  CHECK(IsBorder(drawn.list[6], layout.field, 6, 1,
                 LightColour(ColourRole::kFieldBorder)));
  CHECK(IsRoundedFill(drawn.list[7], layout.button, 8,
                      LightColour(ColourRole::kButtonFill)));
  // "Dark" is 40 wide, centred in the 120 wide button: 40 from its left.
  CHECK(IsText(drawn.list[8], {{776, 492},
                               LightColour(ColourRole::kButtonText),
                               {736, 480, 120, 16},
                               4}));
}

void TestTheBackgroundIsDrawnOpaque() {
  FakeShaper shaper(1);
  ResolvedTheme theme = Light();
  theme.colours.at(solibre::display::IndexOf(ColourRole::kDesktopBackground))
      .alpha = 100;
  const SceneLayout layout = Layout({1280, 800, 1}, theme, shaper);
  DrawList list;
  DrawScene(list, layout, SceneState{}, theme, shaper);
  CHECK(IsFill(list[0], layout.screen,
               LightColour(ColourRole::kDesktopBackground)));
  CHECK(std::get<FillRect>(list[0]).colour.alpha == 255);
}

void TestEachTextIsShapedOnceWhenTheSceneIsDrawn() {
  const Drawn drawn(SceneState{}, Variant::kLight);
  CHECK(drawn.shaper.Calls().size() == 3);
  CHECK(drawn.shaper.Calls()[0].second == "Solibre");
  CHECK(drawn.shaper.Calls()[1].second == "Type something:");
  CHECK(drawn.shaper.Calls()[2].second == "Dark");
}

void TestTheButtonLabelNamesTheOtherVariant() {
  SceneState state;
  state.variant = Variant::kDark;
  const Drawn drawn(state, Variant::kDark);
  CHECK(drawn.shaper.Calls().back().second == "Light");
  // "Light" is 50 wide: 35 from the button's left.
  const Colour text = SampleColour(ColourRole::kButtonText, Variant::kDark);
  CHECK(IsText(drawn.list.back(), {{771, 492}, text, {736, 480, 120, 16}, 5}));
  CHECK(IsFill(drawn.list[0], drawn.layout.screen,
               SampleColour(ColourRole::kDesktopBackground, Variant::kDark)));
}

void TestTypedTextIsDrawnInTheFieldAndClippedToItsBox() {
  SceneState state;
  state.field_text = "abc";
  const Drawn drawn(state, Variant::kLight);
  CHECK(drawn.list.size() == 10);
  CHECK(IsText(drawn.list[7], {{432, 368},
                               LightColour(ColourRole::kTextBody),
                               {432, 356, 416, 16},
                               3}));
  CHECK(drawn.shaper.Calls()[2].second == "abc");
}

void TestEachButtonStateDrawsItsFillRole() {
  const auto fill = [](ButtonState button) {
    SceneState state;
    state.button = button;
    const Drawn drawn(state, Variant::kLight);
    return std::get<FillRoundedRect>(drawn.list[7]).colour;
  };
  CHECK(fill(ButtonState::kIdle) == LightColour(ColourRole::kButtonFill));
  CHECK(fill(ButtonState::kHovered) ==
        LightColour(ColourRole::kButtonFillHover));
  CHECK(fill(ButtonState::kPressed) ==
        LightColour(ColourRole::kButtonFillPressed));
}

void TestLengthsAreMultipliedByTheScale() {
  FakeShaper shaper(2);
  const ResolvedTheme theme = Light();
  const SceneLayout layout = Layout({1280, 800, 2}, theme, shaper);
  DrawList list;
  DrawScene(list, layout, SceneState{}, theme, shaper);
  CHECK(std::get<FillRoundedRect>(list[1]).radius == 24);
  CHECK(std::get<StrokeRoundedRect>(list[2]).width == 2);
  CHECK(std::get<FillRoundedRect>(list[5]).radius == 12);
  CHECK(std::get<FillRoundedRect>(list[7]).radius == 16);
}

// Whether `points` are the cursor's polygon from the hotspot, in device pixels.
bool IsCursorAt(const std::vector<PointF> &points, double x, double y,
                double scale) {
  const std::vector<PointF> shape = {{0, 0},  {0, 16}, {4, 12}, {7, 18},
                                     {9, 17}, {6, 11}, {11, 11}};
  if (points.size() != shape.size()) {
    return false;
  }
  for (std::size_t i = 0; i < shape.size(); ++i) {
    if (points[i].x != x + shape[i].x * scale ||
        points[i].y != y + shape[i].y * scale) {
      return false;
    }
  }
  return true;
}

void TestTheCursorIsTwoCommandsFromAWholePixelHotspot() {
  DrawList list;
  DrawCursor(list, PointF{100.7, 50.2}, 1, Light());
  CHECK(list.size() == 2);
  const auto &fill = std::get<solibre::display::FillPolygon>(list[0]);
  const auto &stroke = std::get<StrokePolygon>(list[1]);
  CHECK(fill.colour == LightColour(ColourRole::kCursorFill));
  CHECK(stroke.colour == LightColour(ColourRole::kCursorBorder));
  CHECK(stroke.width == 1);
  CHECK(IsCursorAt(fill.points, 100, 50, 1));
  CHECK(IsCursorAt(stroke.points, 100, 50, 1));
}

void TestTheCursorScalesItsShapeFromTheHotspotPixel() {
  DrawList list;
  DrawCursor(list, PointF{10.9, 20.1}, 2, Light());
  CHECK(IsCursorAt(std::get<solibre::display::FillPolygon>(list[0]).points, 10,
                   20, 2));
  CHECK(IsCursorAt(std::get<StrokePolygon>(list[1]).points, 10, 20, 2));
  CHECK(std::get<StrokePolygon>(list[1]).width == 2);
}

void TestTwoFramesDifferOnlyByAWholePixelOffset() {
  DrawList first;
  DrawList second;
  DrawCursor(first, PointF{100.7, 50.2}, 1.5, Light());
  DrawCursor(second, PointF{300.2, 90.9}, 1.5, Light());
  const auto &a = std::get<solibre::display::FillPolygon>(first[0]).points;
  const auto &b = std::get<solibre::display::FillPolygon>(second[0]).points;
  CHECK(a.size() == b.size());
  for (std::size_t i = 0; i < a.size() && i < b.size(); ++i) {
    CHECK(b[i].x - a[i].x == 200);
    CHECK(b[i].y - a[i].y == 40);
  }
}

void TestTheCursorsBoundsAreItsDamage() {
  CHECK(CursorBounds({100.7, 50.2}, 1) == (PixelRect{99, 49, 13, 20}));
  CHECK(CursorBounds({100.7, 50.2}, 1.5) == (PixelRect{98, 48, 20, 31}));
  CHECK(CursorBounds({0, 0}, 2) == (PixelRect{-2, -2, 26, 40}));
}

void TestTheCursorsCommandsStayInsideItsBounds() {
  const ResolvedTheme theme = Light();
  for (const double scale : {1.0, 1.5, 2.0, 3.0}) {
    for (const PointF pointer :
         {PointF{0, 0}, PointF{100.7, 50.2}, PointF{1279, 799.9}}) {
      DrawList list;
      DrawCursor(list, pointer, scale, theme);
      const PixelRect bounds = CursorBounds(pointer, scale);
      for (const auto &command : list) {
        CHECK(bounds.Contains(solibre::display::BoundsOf(command)));
      }
    }
  }
}

// Covers: toolkit-demo R50, Cursors: the I-beam is drawn as the arrow is,
// centred on its hotspot pixel, and its bounds are its box rounded out.
void TestTheIBeamIsDrawnCentredOnTheHotspotPixel() {
  DrawList list;
  DrawCursor(list, PointF{100.7, 50.2}, 2, Light(), CursorShape::kIBeam);
  CHECK(list.size() == 2);
  const auto &fill = std::get<solibre::display::FillPolygon>(list[0]);
  CHECK(fill.points.size() == 12);
  CHECK(fill.points[0] == (PointF{100 - 2.5 * 2, 50 - 6 * 2}));
  CHECK(fill.colour == LightColour(ColourRole::kCursorFill));
  CHECK(std::get<StrokePolygon>(list[1]).points == fill.points);
  CHECK(CursorBounds({100.7, 50.2}, 1, CursorShape::kIBeam) ==
        (PixelRect{96, 43, 8, 14}));
  CHECK(CursorBounds({0, 0}, 2, CursorShape::kIBeam) ==
        (PixelRect{-7, -14, 14, 28}));
}

void TestEveryShapesCommandsStayInsideItsBounds() {
  const ResolvedTheme theme = Light();
  for (const CursorShape shape :
       {CursorShape::kArrow, CursorShape::kIBeam, CursorShape::kHorizontal,
        CursorShape::kVertical, CursorShape::kDiagonalDown,
        CursorShape::kDiagonalUp}) {
    for (const double scale : {1.0, 1.5, 2.0}) {
      DrawList list;
      DrawCursor(list, PointF{100.7, 50.2}, scale, theme, shape);
      const PixelRect bounds = CursorBounds({100.7, 50.2}, scale, shape);
      CHECK(list.size() == 2);
      for (const auto &command : list) {
        CHECK(bounds.Contains(solibre::display::BoundsOf(command)));
      }
    }
  }
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestTheLogicalSizeIsThePixelsOverTheScaleRoundedDown();
  TestTheCardAndItsTextsAtScaleOne();
  TestTheFieldAndButtonAtScaleOne();
  TestTheTypedTextsClipStaysInsideTheFieldForATallFont();
  TestTheTypedTextOfATallFontKeepsItsBaselineAndIsClippedToTheField();
  TestTheLayoutAtScaleOneAndAHalf();
  TestTheLayoutAtScaleTwo();
  TestTheSampleThemesFontIdsAreTheOnesTheFixtureSays();
  TestTheLayoutShapesTheTitleTheLabelAndTheFontMetrics();
  TestAScreenOddInSizeRoundsTheCardDown();
  TestTheBackgroundCardAndTextsAreDrawnFirst();
  TestTheFieldAndButtonAreDrawnLast();
  TestTheBackgroundIsDrawnOpaque();
  TestEachTextIsShapedOnceWhenTheSceneIsDrawn();
  TestTheButtonLabelNamesTheOtherVariant();
  TestTypedTextIsDrawnInTheFieldAndClippedToItsBox();
  TestEachButtonStateDrawsItsFillRole();
  TestLengthsAreMultipliedByTheScale();
  TestTheCursorIsTwoCommandsFromAWholePixelHotspot();
  TestTheCursorScalesItsShapeFromTheHotspotPixel();
  TestTwoFramesDifferOnlyByAWholePixelOffset();
  TestTheCursorsBoundsAreItsDamage();
  TestTheCursorsCommandsStayInsideItsBounds();
  TestTheIBeamIsDrawnCentredOnTheHotspotPixel();
  TestEveryShapesCommandsStayInsideItsBounds();
  return check_status();
}
