// Covers: display-core R15, R16, R18, R21, R22, R23, R24, R27, R29
//
// The session over a fake text shaper: the damage each input makes, the
// frames built from it, and the button, field and variant rules.
#include "core/session.h"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>

#include "../../../support/check.h"
#include "../../drawing/fixtures.h"
#include "core/input_events.h"
#include "core/scene.h"
#include "drawing/colour.h"
#include "drawing/draw_list.h"
#include "drawing/geometry.h"
#include "drawing/roles.h"
#include "drawing/theme.h"

// The coordinates are the scene's at 1280 by 800 and scale 1, with the fake
// shaper's metrics: the card at (400, 270), the field at (424, 346) and the
// button at (736, 470), 120 by 36.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::Button;
using solibre::display::ButtonState;
using solibre::display::ColourRole;
using solibre::display::DrawGlyphs;
using solibre::display::FillPolygon;
using solibre::display::FillRoundedRect;
using solibre::display::Frame;
using solibre::display::InputEvent;
using solibre::display::KeyPress;
using solibre::display::KeyRelease;
using solibre::display::PixelRect;
using solibre::display::PointerAbsolute;
using solibre::display::PointerButton;
using solibre::display::PointerMotion;
using solibre::display::Region;
using solibre::display::ScreenGeometry;
using solibre::display::Session;
using solibre::display::Variant;
using solibre::display::testing::FakeShaper;
using solibre::display::testing::SampleColour;
using solibre::display::testing::SampleTheme;

constexpr ScreenGeometry kScreen{1280, 800, 1};
constexpr std::int64_t kPixels = std::int64_t{1280} * 800;
constexpr PixelRect kButton{736, 470, 120, 36};
constexpr PixelRect kField{424, 346, 432, 36};

// A session whose two buffers have each been drawn, so that later frames are
// partial.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
class Fixture {
 public:
  Fixture() : session(kScreen, SampleTheme(), shaper) {
    Show(1);
    Show(0);
    shaper.ForgetCalls();
  }

  // Builds a frame into the buffer and shows it.
  Frame Show(std::size_t buffer) {
    Frame frame = session.BuildFrame(buffer);
    session.FrameShown(buffer);
    return frame;
  }

  void Move(double dx, double dy) { session.Handle(PointerMotion{dx, dy}); }
  void MoveToButton() { Move(156, 88); }
  void Press() { session.Handle(PointerButton{Button::kLeft, true}); }
  void Release() { session.Handle(PointerButton{Button::kLeft, false}); }
  void Type(const std::string &text) { session.Handle(KeyPress{text, 0}); }

  FakeShaper shaper{1};
  Session session;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

// The hotspot of the cursor in a frame: the first point of its polygon.
solibre::display::PointF Hotspot(const Frame &frame) {
  return std::get<FillPolygon>(frame.list[frame.list.size() - 2]).points[0];
}

bool IsPoint(const solibre::display::PointF &point, double x, double y) {
  return point.x == x && point.y == y;
}

solibre::display::Colour ButtonFill(const Frame &frame) {
  return std::get<FillRoundedRect>(frame.list[7]).colour;
}

void TestTheFirstFrameIsTheWholeScene() {
  FakeShaper shaper(1);
  Session session(kScreen, SampleTheme(), shaper);
  CHECK(session.WantsFrame());
  const Frame frame = session.BuildFrame(1);
  CHECK(frame.list.size() == 9 + 2);
  CHECK(frame.clip.Rects().size() == 1);
  CHECK(frame.clip.Covers({0, 0, 1280, 800}));
  CHECK(frame.kernel.Covers({0, 0, 1280, 800}));
  CHECK(frame.full);
}

void TestTheSessionStartsAsTheSpecSays() {
  FakeShaper shaper(1);
  Session session(kScreen, SampleTheme(), shaper);
  const Frame frame = session.BuildFrame(1);
  CHECK(IsPoint(Hotspot(frame), 640, 400));
  CHECK(session.State().variant == Variant::kLight);
  CHECK(session.State().field_text.empty());
  CHECK(session.State().button == ButtonState::kIdle);
}

void TestNothingIsWantedOnceTheFrameIsShown() {
  FakeShaper shaper(1);
  Session session(kScreen, SampleTheme(), shaper);
  const Frame frame = session.BuildFrame(1);
  CHECK(!frame.list.empty());
  session.FrameShown(1);
  CHECK(!session.WantsFrame());
}

void TestInputThatChangesNothingWantsNoFrame() {
  Fixture f;
  f.session.Handle(KeyRelease{});
  f.session.Handle(PointerButton{Button::kRight, true});
  f.session.Handle(PointerButton{Button::kRight, false});
  f.session.Handle(KeyPress{"", 0});
  f.session.Handle(KeyPress{"\x01", 0});
  f.session.Handle(KeyPress{"", solibre::display::kKeysymBackSpace});
  CHECK(!f.session.WantsFrame());
}

void TestMotionWithinOnePixelWantsNoFrame() {
  Fixture f;
  f.Move(0.4, 0.4);
  f.Move(0.4, 0.4);
  CHECK(!f.session.WantsFrame());
  f.Move(0.4, 0.4);
  CHECK(f.session.WantsFrame());
}

// At 1283 pixels wide and scale 1.5 the card's left is an odd logical unit, so
// the button's left edge falls inside a device pixel and a move within that
// pixel can still cross it.
void TestMotionWithinOnePixelStillCrossesAFractionalButtonEdge() {
  constexpr int kWidth = 1283;
  const ScreenGeometry screen{kWidth, 800, 1.5};
  FakeShaper shaper(1.5);
  const auto layout = solibre::display::Layout(
      screen, solibre::display::Resolve(SampleTheme(), Variant::kLight),
      shaper);
  const double edge = layout.button.x;
  const double middle = layout.button.y + layout.button.height / 2;
  CHECK(edge != std::floor(edge));
  Session session(screen, SampleTheme(), shaper);
  session.Handle(PointerAbsolute{(edge - 0.1) / kWidth, middle / 800});
  CHECK(session.State().button == ButtonState::kIdle);
  session.Handle(PointerAbsolute{(edge + 0.1) / kWidth, middle / 800});
  CHECK(session.State().button == ButtonState::kHovered);
  session.Handle(PointerAbsolute{(edge - 0.1) / kWidth, middle / 800});
  CHECK(session.State().button == ButtonState::kIdle);
}

void TestMotionAgainstAnEdgeWantsNoFrame() {
  Fixture f;
  f.Move(-5000, -5000);
  f.Show(1);
  f.Show(0);
  CHECK(!f.session.WantsFrame());
  f.Move(-10, -10);
  CHECK(!f.session.WantsFrame());
}

void TestMotionDamagesTheCursorBeforeAndAfter() {
  Fixture f;
  f.Move(100, 50);
  CHECK(f.session.WantsFrame());
  const Frame frame = f.session.BuildFrame(1);
  // The hotspot was (640, 400) and is (740, 450); the cursor's bounds run
  // from (-1, -1) to (12, 19) around it.
  CHECK(frame.clip.Rects().size() == 2);
  CHECK(frame.clip.Covers({639, 399, 13, 20}));
  CHECK(frame.clip.Covers({739, 449, 13, 20}));
  CHECK(frame.kernel.Rects().size() == 2);
  CHECK(!frame.full);
  CHECK(IsPoint(Hotspot(frame), 740, 450));
}

void TestMotionBeforeTheNextFrameGivesOneFrameAtTheLatestPosition() {
  Fixture f;
  f.Move(10, 0);
  f.Move(10, 0);
  f.session.Handle(PointerMotion{10, 0});
  const Frame frame = f.Show(1);
  CHECK(IsPoint(Hotspot(frame), 670, 400));
  CHECK(!f.session.WantsFrame());
}

void TestAbsoluteMotionMapsTheRangeOntoTheScreen() {
  Fixture f;
  f.session.Handle(PointerAbsolute{0, 0});
  CHECK(f.session.PointerPosition().x == 0);
  f.session.Handle(PointerAbsolute{1, 1});
  CHECK(f.session.PointerPosition().x == 1279);
  CHECK(f.session.PointerPosition().y == 799);
  CHECK(f.session.WantsFrame());
}

void TestACursorOnlyFrameMakesNoSceneCommandsAndShapesNothing() {
  Fixture f;
  const Frame before = f.session.BuildFrame(1);
  f.session.FrameShown(1);
  f.Move(30, 30);
  f.shaper.ForgetCalls();
  const Frame frame = f.Show(0);
  CHECK(f.shaper.Calls().empty());
  CHECK(frame.list.size() == before.list.size());
  // The scene's commands are the same ones, their shaped runs shared.
  const auto &old_title = std::get<DrawGlyphs>(before.list[3]);
  const auto &new_title = std::get<DrawGlyphs>(frame.list[3]);
  CHECK(old_title.run == new_title.run);
}

void TestABurstWithABoundingRectangleOverHalfTheScreenIsFull() {
  Fixture f;
  // Twenty steps along the screen's diagonal.
  for (int i = 0; i < 20; ++i) {
    f.session.Handle(PointerAbsolute{i / 19.0, i / 19.0});
  }
  const Frame frame = f.Show(1);
  CHECK(frame.clip.Rects().size() <= Region::kMaxRects);
  CHECK(frame.clip.Area() * 2 > kPixels);
  CHECK(frame.full);
}

void TestASmallBurstIsPartial() {
  Fixture f;
  for (int i = 0; i < 20; ++i) {
    f.Move(3, 2);
  }
  const Frame frame = f.Show(1);
  CHECK(frame.clip.Area() * 2 <= kPixels);
  CHECK(!frame.full);
}

void TestALongBurstKeepsEveryRegionWithinSixteenRectangles() {
  Fixture f;
  for (int i = 0; i < 300; ++i) {
    f.Move(i % 2 == 0 ? 17 : -9, i % 3 == 0 ? 11 : -5);
    const Frame frame = f.session.BuildFrame(0);
    CHECK(frame.clip.Rects().size() <= Region::kMaxRects);
    CHECK(frame.kernel.Rects().size() <= Region::kMaxRects);
  }
}

void TestEachBufferRedrawsWhatItMissed() {
  Fixture f;
  f.Type("a");
  const Frame first = f.Show(1);
  CHECK(first.clip.Covers(kField));
  CHECK(first.kernel.Covers(kField));
  CHECK(!f.session.WantsFrame());
  const Frame other = f.session.BuildFrame(0);
  CHECK(other.clip.Covers(kField));
  f.session.FrameShown(0);
  CHECK(f.session.BuildFrame(0).clip.Empty());
}

void TestTheKernelIsToldOnlyTheChangesSinceTheFrameOnScreen() {
  Fixture f;
  f.Type("a");
  f.Show(1);
  f.Move(0, 100);
  const Frame frame = f.session.BuildFrame(0);
  CHECK(frame.kernel.Rects().size() == 2);
  CHECK(!frame.kernel.Covers(kField));
  CHECK(frame.clip.Covers(kField));
}

void TestTheButtonIsHoveredWhileThePointerIsOverIt() {
  Fixture f;
  f.MoveToButton();
  CHECK(f.session.State().button == ButtonState::kHovered);
  const Frame frame = f.Show(1);
  CHECK(frame.clip.Covers(kButton));
  CHECK(ButtonFill(frame) ==
        SampleColour(ColourRole::kButtonFillHover, Variant::kLight));
  f.Move(-156, -88);
  CHECK(f.session.State().button == ButtonState::kIdle);
  const Frame away = f.Show(0);
  CHECK(away.clip.Covers(kButton));
  CHECK(ButtonFill(away) ==
        SampleColour(ColourRole::kButtonFill, Variant::kLight));
}

// The pointer moved to a whole pixel by relative motion, which is exact.
void GoTo(Fixture &f, double x, double y) {
  const auto here = f.session.PointerPosition();
  f.Move(x - here.x, y - here.y);
}

// The box is [736, 856) by [470, 506): each edge pixel is the first one on its
// side of it.
void TestTheButtonsEdgesAreInsideItsBox() {
  Fixture f;
  GoTo(f, 735, 480);
  CHECK(f.session.State().button == ButtonState::kIdle);
  GoTo(f, 736, 480);
  CHECK(f.session.State().button == ButtonState::kHovered);
  GoTo(f, 855, 480);
  CHECK(f.session.State().button == ButtonState::kHovered);
  GoTo(f, 856, 480);
  CHECK(f.session.State().button == ButtonState::kIdle);
  GoTo(f, 800, 469);
  CHECK(f.session.State().button == ButtonState::kIdle);
  GoTo(f, 800, 470);
  CHECK(f.session.State().button == ButtonState::kHovered);
  GoTo(f, 800, 505);
  CHECK(f.session.State().button == ButtonState::kHovered);
  GoTo(f, 800, 506);
  CHECK(f.session.State().button == ButtonState::kIdle);
}

void TestAPressOverTheButtonPressesItUntilTheRelease() {
  Fixture f;
  f.MoveToButton();
  f.Press();
  CHECK(f.session.State().button == ButtonState::kPressed);
  CHECK(ButtonFill(f.Show(1)) ==
        SampleColour(ColourRole::kButtonFillPressed, Variant::kLight));
  // The pointer leaving does not release it.
  f.Move(-400, 0);
  CHECK(f.session.State().button == ButtonState::kPressed);
  f.Move(400, 0);
  f.Release();
  CHECK(f.session.State().button == ButtonState::kHovered);
}

void TestAPressThatBeganElsewhereDoesNotPressTheButton() {
  Fixture f;
  f.Press();
  f.MoveToButton();
  CHECK(f.session.State().button == ButtonState::kHovered);
  f.Release();
  CHECK(f.session.State().variant == Variant::kLight);
  CHECK(f.session.State().button == ButtonState::kHovered);
}

void TestAReleaseOverTheButtonAfterAPressThereSwitchesTheVariant() {
  Fixture f;
  f.MoveToButton();
  f.Press();
  f.Release();
  CHECK(f.session.State().variant == Variant::kDark);
  const Frame frame = f.Show(1);
  CHECK(frame.full);
  CHECK(frame.clip.Covers({0, 0, 1280, 800}));
  CHECK(frame.kernel.Covers({0, 0, 1280, 800}));
  const auto &background = std::get<solibre::display::FillRect>(frame.list[0]);
  CHECK(background.colour ==
        SampleColour(ColourRole::kDesktopBackground, Variant::kDark));
  CHECK(ButtonFill(frame) ==
        SampleColour(ColourRole::kButtonFillHover, Variant::kDark));
  CHECK(std::get<DrawGlyphs>(frame.list[8]).run->glyphs.size() == 5);
  f.Press();
  f.Release();
  CHECK(f.session.State().variant == Variant::kLight);
}

void TestAReleaseAwayFromTheButtonDoesNotSwitchTheVariant() {
  Fixture f;
  f.MoveToButton();
  f.Press();
  f.Move(-300, 0);
  f.Release();
  CHECK(f.session.State().variant == Variant::kLight);
  CHECK(f.session.State().button == ButtonState::kIdle);
}

void TestOnlyTheLeftButtonCounts() {
  Fixture f;
  f.MoveToButton();
  f.Show(1);
  f.Show(0);
  f.session.Handle(PointerButton{Button::kRight, true});
  f.session.Handle(PointerButton{Button::kRight, false});
  CHECK(f.session.State().button == ButtonState::kHovered);
  CHECK(f.session.State().variant == Variant::kLight);
  CHECK(!f.session.WantsFrame());
}

void TestTypedTextAppearsInTheFieldAndDamagesIt() {
  Fixture f;
  f.Type("a");
  f.Type("b");
  CHECK(f.session.State().field_text == "ab");
  const Frame frame = f.Show(1);
  CHECK(frame.clip.Covers(kField));
  CHECK(frame.clip.Area() == std::int64_t{432} * 36);
  CHECK(frame.list.size() == 12);
  CHECK(std::get<DrawGlyphs>(frame.list[7]).run->glyphs.size() == 2);
  // The scene was shaped again for the new text.
  CHECK(!f.shaper.Calls().empty());
}

void TestBackspaceRemovesTheLastCodePoint() {
  Fixture f;
  f.Type("ab");
  f.session.Handle(KeyPress{"", solibre::display::kKeysymBackSpace});
  CHECK(f.session.State().field_text == "a");
  CHECK(f.session.WantsFrame());
}

void TestTextBeyondTheLimitChangesNothing() {
  Fixture f;
  f.Type(std::string(64, 'a'));
  f.Show(1);
  f.Show(0);
  f.Type("b");
  CHECK(!f.session.WantsFrame());
  CHECK(f.session.State().field_text.size() == 64);
}

void TestARestartedSessionStartsAsTheFirst() {
  FakeShaper shaper(1);
  Session used(kScreen, SampleTheme(), shaper);
  used.Handle(KeyPress{"a", 0});
  used.Handle(PointerMotion{156, 88});
  used.Handle(PointerButton{Button::kLeft, true});
  used.Handle(PointerButton{Button::kLeft, false});
  Session fresh(kScreen, SampleTheme(), shaper);
  CHECK(fresh.State().variant == Variant::kLight);
  CHECK(fresh.State().field_text.empty());
  CHECK(IsPoint(fresh.PointerPosition(), 640, 400));
  const Frame frame = fresh.BuildFrame(1);
  CHECK(frame.list.size() == 11);
  CHECK(frame.full);
}

void TestTheSessionWorksAtAnotherScale() {
  FakeShaper shaper(2);
  Session session(ScreenGeometry{1280, 800, 2}, SampleTheme(), shaper);
  session.Handle(PointerMotion{10, 10});
  const Frame frame = session.BuildFrame(1);
  CHECK(IsPoint(Hotspot(frame), 650, 410));
  // The cursor's polygon is twice the size.
  const auto &cursor = std::get<FillPolygon>(frame.list[frame.list.size() - 2]);
  CHECK(cursor.points[1].y == 410 + 32);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestTheFirstFrameIsTheWholeScene();
  TestTheSessionStartsAsTheSpecSays();
  TestNothingIsWantedOnceTheFrameIsShown();
  TestInputThatChangesNothingWantsNoFrame();
  TestMotionWithinOnePixelWantsNoFrame();
  TestMotionWithinOnePixelStillCrossesAFractionalButtonEdge();
  TestMotionAgainstAnEdgeWantsNoFrame();
  TestMotionDamagesTheCursorBeforeAndAfter();
  TestMotionBeforeTheNextFrameGivesOneFrameAtTheLatestPosition();
  TestAbsoluteMotionMapsTheRangeOntoTheScreen();
  TestACursorOnlyFrameMakesNoSceneCommandsAndShapesNothing();
  TestABurstWithABoundingRectangleOverHalfTheScreenIsFull();
  TestASmallBurstIsPartial();
  TestALongBurstKeepsEveryRegionWithinSixteenRectangles();
  TestEachBufferRedrawsWhatItMissed();
  TestTheKernelIsToldOnlyTheChangesSinceTheFrameOnScreen();
  TestTheButtonIsHoveredWhileThePointerIsOverIt();
  TestTheButtonsEdgesAreInsideItsBox();
  TestAPressOverTheButtonPressesItUntilTheRelease();
  TestAPressThatBeganElsewhereDoesNotPressTheButton();
  TestAReleaseOverTheButtonAfterAPressThereSwitchesTheVariant();
  TestAReleaseAwayFromTheButtonDoesNotSwitchTheVariant();
  TestOnlyTheLeftButtonCounts();
  TestTypedTextAppearsInTheFieldAndDamagesIt();
  TestBackspaceRemovesTheLastCodePoint();
  TestTextBeyondTheLimitChangesNothing();
  TestARestartedSessionStartsAsTheFirst();
  TestTheSessionWorksAtAnotherScale();
  return check_status();
}
