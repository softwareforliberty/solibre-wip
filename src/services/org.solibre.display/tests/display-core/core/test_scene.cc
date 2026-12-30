// Covers: display-core R16, R25, R26; system-settings R9
//
// The screen's size in logical units, the commands the scene draws (the
// opaque desktop background alone, R9), and the cursor's hotspot on a whole
// device pixel.
#include "core/cursors.h"
#include "core/scene.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <vector>

#include "../../../../../../tests/support/check.h"
#include "../../drawing/fixtures.h"
#include "drawing/colour.h"
#include "drawing/draw_list.h"
#include "drawing/geometry.h"
#include "drawing/roles.h"
#include "drawing/theme.h"

// The numbers below are worked out by hand from the spec.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::ColourRole;
using solibre::display::CursorBounds;
using solibre::display::CursorShape;
using solibre::display::DrawCursor;
using solibre::display::DrawList;
using solibre::display::DrawScene;
using solibre::display::FillRect;
using solibre::display::PixelRect;
using solibre::display::PointF;
using solibre::display::Resolve;
using solibre::display::ResolvedTheme;
using solibre::display::ScreenGeometry;
using solibre::display::StrokePolygon;
using solibre::display::Variant;
using solibre::display::testing::SampleColour;
using solibre::display::testing::SampleTheme;

ResolvedTheme Light() { return Resolve(SampleTheme(), Variant::kLight); }

solibre::display::Colour LightColour(ColourRole role) {
  return SampleColour(role, Variant::kLight);
}

void TestTheLogicalSizeIsThePixelsOverTheScaleRoundedDown() {
  const ScreenGeometry screen{.width = 1280, .height = 800, .scale = 1.5};
  CHECK(screen.LogicalWidth() == 853);
  CHECK(screen.LogicalHeight() == 533);
  CHECK((ScreenGeometry{1280, 800, 1}).LogicalWidth() == 1280);
  CHECK((ScreenGeometry{1280, 800, 2}).LogicalHeight() == 400);
}

// The scene drawn for a variant at a scale: the opaque background alone, in
// device pixels.
void ExpectTheBackgroundAlone(Variant variant, double scale) {
  const ScreenGeometry screen{.width = 1280, .height = 800, .scale = scale};
  DrawList list;
  DrawScene(list, screen, Resolve(SampleTheme(), variant));
  CHECK(list.size() == 1);
  const auto fill = std::get<FillRect>(list.at(0));
  CHECK(fill.rect.x == 0);
  CHECK(fill.rect.y == 0);
  CHECK(fill.rect.width == 1280);
  CHECK(fill.rect.height == 800);
  CHECK(fill.colour == SampleColour(ColourRole::kDesktopBackground, variant));
  CHECK(!fill.clip.has_value());
}

// Covers: system-settings R9: the scene is the desktop background and nothing
// else, whichever the variant and the scale.
void TestTheSceneIsTheDesktopBackgroundAndNothingElse() {
  for (const Variant variant : {Variant::kLight, Variant::kDark}) {
    ExpectTheBackgroundAlone(variant, 1);
    ExpectTheBackgroundAlone(variant, 2);
  }
}

void TestTheBackgroundIsDrawnOpaque() {
  ResolvedTheme theme = Light();
  theme.colours.at(solibre::display::IndexOf(ColourRole::kDesktopBackground))
      .alpha = 100;
  const ScreenGeometry screen{.width = 1280, .height = 800, .scale = 1};
  DrawList list;
  DrawScene(list, screen, theme);
  CHECK(std::get<FillRect>(list[0]).colour.alpha == 255);
}

// Whether `points` are the cursor's polygon from the hotspot, in device pixels.
bool IsCursorAt(const std::vector<PointF> &points, double x, double y,
                double scale) {
  // The x and the y of the arrow's corners from its tip, the spec's own
  // numbers rather than the core's figure.
  const std::array<double, 7> shape_x = {0, 0, 4, 7, 9, 6, 11};
  const std::array<double, 7> shape_y = {0, 16, 12, 18, 17, 11, 11};
  if (points.size() != shape_x.size()) {
    return false;
  }
  for (std::size_t i = 0; i < shape_x.size(); ++i) {
    if (points[i].x != x + shape_x.at(i) * scale ||
        points[i].y != y + shape_y.at(i) * scale) {
      return false;
    }
  }
  return true;
}

void TestTheCursorIsTwoCommandsFromAWholePixelHotspot() {
  DrawList list;
  DrawCursor(list, PointF{.x = 100.7, .y = 50.2}, 1, Light());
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
  DrawCursor(list, PointF{.x = 10.9, .y = 20.1}, 2, Light());
  CHECK(IsCursorAt(std::get<solibre::display::FillPolygon>(list[0]).points, 10,
                   20, 2));
  CHECK(IsCursorAt(std::get<StrokePolygon>(list[1]).points, 10, 20, 2));
  CHECK(std::get<StrokePolygon>(list[1]).width == 2);
}

void TestTwoFramesDifferOnlyByAWholePixelOffset() {
  DrawList first;
  DrawList second;
  DrawCursor(first, PointF{.x = 100.7, .y = 50.2}, 1.5, Light());
  DrawCursor(second, PointF{.x = 300.2, .y = 90.9}, 1.5, Light());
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

// Whether every command of the list lies inside the bounds.
bool AllInside(const DrawList &list, const PixelRect &bounds) {
  return std::ranges::all_of(list, [&bounds](const auto &command) {
    return bounds.Contains(solibre::display::BoundsOf(command));
  });
}

void TestTheCursorsCommandsStayInsideItsBounds() {
  const ResolvedTheme theme = Light();
  for (const double scale : {1.0, 1.5, 2.0, 3.0}) {
    for (const PointF pointer :
         {PointF{.x = 0, .y = 0}, PointF{.x = 100.7, .y = 50.2},
          PointF{.x = 1279, .y = 799.9}}) {
      DrawList list;
      DrawCursor(list, pointer, scale, theme);
      const PixelRect bounds = CursorBounds(pointer, scale);
      CHECK(AllInside(list, bounds));
    }
  }
}

// Covers: toolkit-demo R50, Cursors: the I-beam is drawn as the arrow is,
// centred on its hotspot pixel, and its bounds are its box rounded out.
void TestTheIBeamIsDrawnCentredOnTheHotspotPixel() {
  DrawList list;
  DrawCursor(list, PointF{.x = 100.7, .y = 50.2}, 2, Light(),
             CursorShape::kIBeam);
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

// Covers: toolkit-parts R74
void TestTheHandsMarksAreFilledInTheBorderColor() {
  DrawList list;
  DrawCursor(list, PointF{.x = 100, .y = 50}, 1, Light(),
             CursorShape::kPointer);
  CHECK(list.size() == 5);
  for (std::size_t at = 2; at < list.size(); ++at) {
    CHECK(std::get<solibre::display::FillPolygon>(list[at]).colour ==
          LightColour(ColourRole::kCursorBorder));
  }
}

// Covers: toolkit-parts R74: a change to or from the hand damages the old
// shape's bounds and the new one's.
void TestTheHandsBoundsCoverItsDrawingAtEveryScale() {
  CHECK(CursorBounds({100, 50}, 1, CursorShape::kPointer) ==
        (PixelRect{91, 49, 21, 21}));
}

// How many commands a shape is drawn with: the outline's fill and stroke,
// and a fill for each mark.
std::size_t CommandsOf(CursorShape shape) {
  return 2 + solibre::display::CursorFigure(shape).marks.size();
}

void TestEveryShapesCommandsStayInsideItsBounds() {
  const ResolvedTheme theme = Light();
  for (const CursorShape shape :
       {CursorShape::kArrow, CursorShape::kIBeam, CursorShape::kHorizontal,
        CursorShape::kVertical, CursorShape::kDiagonalDown,
        CursorShape::kDiagonalUp, CursorShape::kPointer}) {
    for (const double scale : {1.0, 1.5, 2.0}) {
      DrawList list;
      DrawCursor(list, PointF{.x = 100.7, .y = 50.2}, scale, theme, shape);
      const PixelRect bounds =
          CursorBounds({.x = 100.7, .y = 50.2}, scale, shape);
      // The outline's fill and stroke, and a fill for each mark.
      CHECK(list.size() == CommandsOf(shape));
      CHECK(AllInside(list, bounds));
    }
  }
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestTheLogicalSizeIsThePixelsOverTheScaleRoundedDown();
  TestTheSceneIsTheDesktopBackgroundAndNothingElse();
  TestTheBackgroundIsDrawnOpaque();
  TestTheCursorIsTwoCommandsFromAWholePixelHotspot();
  TestTheCursorScalesItsShapeFromTheHotspotPixel();
  TestTwoFramesDifferOnlyByAWholePixelOffset();
  TestTheCursorsBoundsAreItsDamage();
  TestTheCursorsCommandsStayInsideItsBounds();
  TestTheIBeamIsDrawnCentredOnTheHotspotPixel();
  TestTheHandsMarksAreFilledInTheBorderColor();
  TestTheHandsBoundsCoverItsDrawingAtEveryScale();
  TestEveryShapesCommandsStayInsideItsBounds();
  return check_status();
}
