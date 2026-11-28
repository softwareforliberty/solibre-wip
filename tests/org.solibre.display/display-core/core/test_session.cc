// Covers: display-core R15, R16, R18, R21, R22, R23, R24, R27, R29
//
// The session over a fake text shaper: the damage each input makes, the
// frames built from it, and the button, field and variant rules.
#include "core/session.h"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "../../../support/check.h"
#include "../../drawing/fixtures.h"
#include "../pixel_leases.h"
#include "core/cursors.h"
#include "core/input_events.h"
#include "core/pixels.h"
#include "core/scene.h"
#include "core/windows.h"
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
using solibre::display::DrawImage;
using solibre::display::FillPolygon;
using solibre::display::FillRect;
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
using solibre::display::WindowKey;
using solibre::display::WindowStack;
using solibre::display::testing::FakeShaper;
using solibre::display::testing::PixelBlock;
using solibre::display::testing::SampleColour;
using solibre::display::testing::SampleTheme;

constexpr ScreenGeometry kScreen{1280, 800, 1};
constexpr std::int64_t kPixels = std::int64_t{1280} * 800;
const WindowStack kNoWindows(1280, 800);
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
    Frame frame = session.BuildFrame(buffer, kNoWindows);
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
  const Frame frame = session.BuildFrame(1, kNoWindows);
  CHECK(frame.list.size() == 9 + 2);
  CHECK(frame.clip.Rects().size() == 1);
  CHECK(frame.clip.Covers({0, 0, 1280, 800}));
  CHECK(frame.kernel.Covers({0, 0, 1280, 800}));
  CHECK(frame.full);
}

void TestTheSessionStartsAsTheSpecSays() {
  FakeShaper shaper(1);
  Session session(kScreen, SampleTheme(), shaper);
  const Frame frame = session.BuildFrame(1, kNoWindows);
  CHECK(IsPoint(Hotspot(frame), 640, 400));
  CHECK(session.State().variant == Variant::kLight);
  CHECK(session.State().field_text.empty());
  CHECK(session.State().button == ButtonState::kIdle);
}

void TestNothingIsWantedOnceTheFrameIsShown() {
  FakeShaper shaper(1);
  Session session(kScreen, SampleTheme(), shaper);
  const Frame frame = session.BuildFrame(1, kNoWindows);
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
  // The card takes no scroll.
  f.session.Handle(solibre::display::Scroll{
      solibre::display::ScrollSource::kWheel, 0, 120, false});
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
  const Frame frame = f.session.BuildFrame(1, kNoWindows);
  // The hotspot was (640, 400) and is (740, 450); the cursor's bounds run
  // from (-1, -1) to (12, 19) around it.
  CHECK(frame.clip.Rects().size() == 2);
  CHECK(frame.clip.Covers({639, 399, 13, 20}));
  CHECK(frame.clip.Covers({739, 449, 13, 20}));
  CHECK(frame.kernel.Rects().size() == 2);
  CHECK(!frame.full);
  CHECK(IsPoint(Hotspot(frame), 740, 450));
}

// Covers: toolkit-demo R50, Cursors, Damage: a change of shape damages the old
// shape's bounds and the new one's, and the frame draws the new shape.
void TestAChangeOfCursorShapeDamagesTheOldAndNewBoundsAndDrawsTheNewShape() {
  Fixture f;
  f.session.SetCursorShape(solibre::display::CursorShape::kIBeam);
  CHECK(f.session.WantsFrame());
  const Frame frame = f.session.BuildFrame(1, kNoWindows);
  // At (640, 400): the arrow's bounds are (639, 399, 13, 20) and the I-beam's
  // (636, 393, 8, 14).
  CHECK(frame.clip.Covers({639, 399, 13, 20}));
  CHECK(frame.clip.Covers({636, 393, 8, 14}));
  CHECK(!frame.full);
  const auto &cursor = std::get<FillPolygon>(frame.list[frame.list.size() - 2]);
  CHECK(cursor.points.size() == 12);
  f.session.FrameShown(1);
  // The same shape again changes nothing.
  (void)f.Show(0);
  f.session.SetCursorShape(solibre::display::CursorShape::kIBeam);
  CHECK(!f.session.WantsFrame());
}

// Covers: toolkit-demo R50: motion damages the cursor's bounds in the shape it
// has.
void TestMotionDamagesTheBoundsOfTheShapeTheCursorHas() {
  Fixture f;
  f.session.SetCursorShape(solibre::display::CursorShape::kIBeam);
  (void)f.Show(1);
  (void)f.Show(0);
  f.Move(100, 50);
  const Frame frame = f.session.BuildFrame(1, kNoWindows);
  CHECK(frame.clip.Covers({636, 393, 8, 14}));
  CHECK(frame.clip.Covers({736, 443, 8, 14}));
  CHECK(!frame.clip.Covers({739, 449, 13, 20}));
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
  const Frame before = f.session.BuildFrame(1, kNoWindows);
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
    const Frame frame = f.session.BuildFrame(0, kNoWindows);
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
  const Frame other = f.session.BuildFrame(0, kNoWindows);
  CHECK(other.clip.Covers(kField));
  f.session.FrameShown(0);
  CHECK(f.session.BuildFrame(0, kNoWindows).clip.Empty());
}

void TestTheKernelIsToldOnlyTheChangesSinceTheFrameOnScreen() {
  Fixture f;
  f.Type("a");
  f.Show(1);
  f.Move(0, 100);
  const Frame frame = f.session.BuildFrame(0, kNoWindows);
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

bool HasFill(const solibre::display::DrawList &list,
             const solibre::display::Colour &colour) {
  for (const auto &command : list) {
    if (const auto *fill = std::get_if<FillRect>(&command)) {
      if (fill->colour == colour) {
        return true;
      }
    }
    if (const auto *rounded = std::get_if<FillRoundedRect>(&command)) {
      if (rounded->colour == colour) {
        return true;
      }
    }
  }
  return false;
}

solibre::display::Colour Role(ColourRole role) {
  return solibre::display::Resolve(SampleTheme(), Variant::kLight).At(role);
}

// A window of 200 by 100 units, at (40, 72), that shows pixels of its size.
solibre::display::Window *ShowingWindow(WindowStack &stack, std::uint32_t id,
                                        double scale) {
  solibre::display::Window *window =
      stack.Place(WindowKey{1, id}, "w", 200, 100);
  const int width = static_cast<int>(200 * scale);
  const int height = static_cast<int>(100 * scale);
  window->shown = std::make_unique<PixelBlock>(
      std::vector<std::uint32_t>(
          static_cast<std::size_t>(width) * static_cast<std::size_t>(height),
          0xff102030U),
      width, height);
  return window;
}

// The index of the first image in a frame's list, or the list's size.
std::size_t FirstImage(const Frame &frame) {
  for (std::size_t i = 0; i < frame.list.size(); ++i) {
    if (std::holds_alternative<DrawImage>(frame.list[i])) {
      return i;
    }
  }
  return frame.list.size();
}

void TestAWindowIsDrawnOverTheCardAndUnderItsDecorationsAndTheCursor() {
  FakeShaper shaper(1);
  Session session(kScreen, SampleTheme(), shaper);
  WindowStack stack(1280, 800);
  ShowingWindow(stack, 1, 1);
  const Frame frame = session.BuildFrame(1, stack);
  CHECK(frame.list.size() > 9 + 1 + 2);
  CHECK(FirstImage(frame) == 9);
  // The decorations follow the image and the cursor ends the list.
  CHECK(HasFill(frame.list, Role(ColourRole::kWindowTitleFill)));
  CHECK(IsPoint(Hotspot(frame), 640, 400));
}

// Covers: desktop R35: a desktop window is drawn with no decorations.
void TestADesktopWindowIsDrawnWithNoDecorations() {
  FakeShaper shaper(1);
  Session session(kScreen, SampleTheme(), shaper);
  WindowStack stack(1280, 800);
  // A menu has the focus, so its title bar would be the focused one's.
  solibre::display::Window *bar =
      stack.PlaceDesktop(WindowKey{2, 1}, solibre::display::WindowKind::kMenu,
                         "", PixelRect{0, 28, 40, 28});
  bar->shown = std::make_unique<PixelBlock>(
      std::vector<std::uint32_t>(1120, 0xff102030U), 40, 28);
  const Frame frame = session.BuildFrame(1, stack);
  const auto &image = std::get<DrawImage>(frame.list[FirstImage(frame)]);
  CHECK(IsPoint(Hotspot(frame), 640, 400));
  CHECK(image.dest.width == 40);
  CHECK(image.dest.height == 28);
  CHECK(!HasFill(frame.list, Role(ColourRole::kWindowTitleFill)));
}

void TestAWindowsImageIsItsLastFramesPixelsInItsContentBox() {
  FakeShaper shaper(1);
  Session session(kScreen, SampleTheme(), shaper);
  WindowStack stack(1280, 800);
  const solibre::display::Window *window = ShowingWindow(stack, 1, 1);
  const Frame frame = session.BuildFrame(1, stack);
  const auto &image = std::get<DrawImage>(frame.list[9]);
  CHECK(image.dest.x == 40);
  CHECK(image.dest.y == 72);
  CHECK(image.dest.width == 200);
  CHECK(image.dest.height == 100);
  CHECK(image.source.pixels.data() == window->shown->View().pixels.data());
}

void TestAWindowIsDrawnInDevicePixelsAtTheScale() {
  FakeShaper shaper(2);
  Session session(ScreenGeometry{1280, 800, 2}, SampleTheme(), shaper);
  WindowStack stack(640, 400);
  ShowingWindow(stack, 1, 2);
  const Frame frame = session.BuildFrame(1, stack);
  const auto &image = std::get<DrawImage>(frame.list[FirstImage(frame)]);
  CHECK(image.dest.x == 80);
  CHECK(image.dest.y == 144);
  CHECK(image.dest.width == 400);
  CHECK(image.dest.height == 200);
}

// Whether a rectangle is the box, in device pixels.
template <typename Box>
bool IsBox(const Box &box, int x, int y, int width, int height) {
  return box.x == x && box.y == y && box.width == width && box.height == height;
}

// Covers: toolkit-demo R47: a window whose latest frame is smaller than its
// content box shows it at the box's top left over `window.background`.
void TestAFrameSmallerThanTheContentBoxIsDrawnAtItsTopLeftOverTheBackground() {
  FakeShaper shaper(1);
  Session session(kScreen, SampleTheme(), shaper);
  WindowStack stack(1280, 800);
  solibre::display::Window *window = ShowingWindow(stack, 1, 1);
  // The window was resized to 260 by 100 units; its frame is still 200 by 100.
  window->content.width = 260;
  const Frame frame = session.BuildFrame(1, stack);
  const auto &fill = std::get<FillRect>(frame.list[9]);
  CHECK(fill.colour == Role(ColourRole::kWindowBackground));
  CHECK(IsBox(fill.rect, 40, 72, 260, 100));
  const auto &image = std::get<DrawImage>(frame.list[10]);
  CHECK(IsBox(image.dest, 40, 72, 200, 100));
  CHECK(image.source.pixels.data() == window->shown->View().pixels.data());
}

// Covers: toolkit-demo R47: one larger than the box is cut to it, not scaled.
void TestAFrameLargerThanTheContentBoxIsCutToItNotScaled() {
  FakeShaper shaper(1);
  Session session(kScreen, SampleTheme(), shaper);
  WindowStack stack(1280, 800);
  solibre::display::Window *window = ShowingWindow(stack, 1, 1);
  window->content.height = 60;
  const Frame frame = session.BuildFrame(1, stack);
  const auto &image = std::get<DrawImage>(frame.list[FirstImage(frame)]);
  CHECK(IsBox(image.dest, 40, 72, 200, 100));
  CHECK(image.clip.has_value());
  CHECK(IsBox(image.clip.value_or(PixelRect{}), 40, 72, 200, 60));
}

// Covers: toolkit-demo R47: at the scale the frame is its device pixels, so a
// window that is resized is not stretched.
void TestAFrameIsKeptAtItsDevicePixelSizeAtTheScale() {
  FakeShaper shaper(2);
  Session session(ScreenGeometry{1280, 800, 2}, SampleTheme(), shaper);
  WindowStack stack(640, 400);
  solibre::display::Window *window = ShowingWindow(stack, 1, 2);
  window->content.width = 230;
  const Frame frame = session.BuildFrame(1, stack);
  const auto &image = std::get<DrawImage>(frame.list[FirstImage(frame)]);
  CHECK(image.dest.width == 400);
  CHECK(image.dest.height == 200);
  const auto &fill = std::get<FillRect>(frame.list[FirstImage(frame) - 1]);
  CHECK(fill.rect.width == 460);
  CHECK(fill.rect.height == 200);
}

void TestAWindowWithNoFrameYetShowsItsBackground() {
  FakeShaper shaper(1);
  Session session(kScreen, SampleTheme(), shaper);
  WindowStack stack(1280, 800);
  stack.Place(WindowKey{1, 1}, "w", 200, 100);
  const Frame frame = session.BuildFrame(1, stack);
  CHECK(FirstImage(frame) == frame.list.size());
  const auto &fill = std::get<FillRect>(frame.list[9]);
  CHECK(fill.colour == Role(ColourRole::kWindowBackground));
  CHECK(fill.rect.x == 40);
  CHECK(fill.rect.y == 72);
  CHECK(fill.rect.width == 200);
  CHECK(fill.rect.height == 100);
}

void TestWindowsAreDrawnBottomToTop() {
  FakeShaper shaper(1);
  Session session(kScreen, SampleTheme(), shaper);
  WindowStack stack(1280, 800);
  ShowingWindow(stack, 1, 1);
  ShowingWindow(stack, 2, 1);
  stack.Raise(WindowKey{1, 1});
  const Frame frame = session.BuildFrame(1, stack);
  std::vector<int> xs;
  for (const auto &command : frame.list) {
    if (const auto *image = std::get_if<DrawImage>(&command)) {
      xs.push_back(image->dest.x);
    }
  }
  // solibre::display::Window 2 was placed 32 units down and right of window 1.
  CHECK((xs == std::vector<int>{72, 40}));
}

void TestOnlyTheFocusedWindowHasTheFocusedTitleBar() {
  FakeShaper shaper(1);
  Session session(kScreen, SampleTheme(), shaper);
  WindowStack stack(1280, 800);
  ShowingWindow(stack, 1, 1);
  stack.Focus(std::nullopt);
  const Frame none = session.BuildFrame(1, stack);
  CHECK(!HasFill(none.list, Role(ColourRole::kWindowTitleFill)));
  CHECK(HasFill(none.list, Role(ColourRole::kWindowTitleFillInactive)));
  stack.Focus(WindowKey{1, 1});
  const Frame focused = session.BuildFrame(1, stack);
  CHECK(HasFill(focused.list, Role(ColourRole::kWindowTitleFill)));
}

void TestTheHoveredCloseButtonIsDrawnHovered() {
  FakeShaper shaper(1);
  Session session(kScreen, SampleTheme(), shaper);
  WindowStack stack(1280, 800);
  ShowingWindow(stack, 1, 1);
  const Frame idle = session.BuildFrame(1, stack);
  CHECK(!HasFill(idle.list, Role(ColourRole::kWindowCloseFillHover)));
  const Frame hovered = session.BuildFrame(1, stack, WindowKey{1, 1});
  CHECK(HasFill(hovered.list, Role(ColourRole::kWindowCloseFillHover)));
  const Frame other = session.BuildFrame(1, stack, WindowKey{1, 2});
  CHECK(!HasFill(other.list, Role(ColourRole::kWindowCloseFillHover)));
}

// A session at scale 2 over a stack of 640 by 400 units, with both its buffers
// shown.
class DoubledSession {
 public:
  DoubledSession() {
    session_.FrameShown(1);
    session_.FrameShown(0);
  }

  Session &Get() { return session_; }
  [[nodiscard]] const WindowStack &Stack() const { return stack_; }

 private:
  FakeShaper shaper_{2};
  Session session_{ScreenGeometry{1280, 800, 2}, SampleTheme(), shaper_};
  const WindowStack stack_{640, 400};
};

void TestDamageInUnitsIsDamageInDevicePixels() {
  DoubledSession doubled;
  Session &session = doubled.Get();
  const WindowStack &stack = doubled.Stack();
  CHECK(!session.WantsFrame());
  session.DamageUnits({10, 20, 30, 40});
  CHECK(session.WantsFrame());
  const Frame frame = session.BuildFrame(1, stack);
  CHECK(frame.clip.Rects().size() == 1);
  CHECK(frame.clip.Covers({20, 40, 60, 80}));
  CHECK(frame.kernel.Covers({20, 40, 60, 80}));
  CHECK(frame.clip.Area() == 4800);
}

void TestDamageInUnitsIsCutToTheScreen() {
  DoubledSession doubled;
  Session &session = doubled.Get();
  const WindowStack &stack = doubled.Stack();
  session.DamageUnits({600, 380, 100, 100});
  const Frame edge = session.BuildFrame(1, stack);
  CHECK(edge.clip.Covers({1200, 760, 80, 40}));
  CHECK(edge.clip.Area() == 3200);
}

void TestAMoveGivesTheNewPositionAndDamagesLikeHandle() {
  Fixture f;
  const auto after = f.session.MovePointer(PointerMotion{100, 50});
  CHECK(IsPoint(after, 740, 450));
  CHECK(f.session.WantsFrame());
  const auto absolute = f.session.MovePointer(PointerAbsolute{0.5, 0.25});
  CHECK(IsPoint(absolute, 640, 200));
  CHECK(IsPoint(f.session.PointerPosition(), 640, 200));
}

void TestHandleSaysWhetherTheVariantChanged() {
  Fixture f;
  f.MoveToButton();
  CHECK(!f.session.Handle(PointerButton{Button::kLeft, true}));
  CHECK(f.session.Handle(PointerButton{Button::kLeft, false}));
  CHECK(f.session.State().variant == Variant::kDark);
  CHECK(!f.session.Handle(KeyPress{"a", 0}));
  CHECK(!f.session.Handle(KeyRelease{}));
  CHECK(!f.session.Handle(PointerMotion{1, 1}));
  CHECK(!f.session.Handle(PointerButton{Button::kRight, true}));
}

void TestTheCardUnderTheWindowsIsNotHoveredOrClicked() {
  Fixture f;
  f.MoveToButton();
  CHECK(f.session.State().button == ButtonState::kHovered);
  f.session.SetCardUnderPointer(false);
  CHECK(f.session.State().button == ButtonState::kIdle);
  CHECK(!f.session.Handle(PointerButton{Button::kLeft, true}));
  CHECK(!f.session.Handle(PointerButton{Button::kLeft, false}));
  CHECK(f.session.State().variant == Variant::kLight);
  f.session.SetCardUnderPointer(true);
  CHECK(f.session.State().button == ButtonState::kHovered);
}

void TestTheButtonsChangeFromTheCardsHoverIsDamaged() {
  Fixture f;
  f.MoveToButton();
  f.Show(1);
  f.Show(0);
  f.session.SetCardUnderPointer(false);
  const Frame frame = f.session.BuildFrame(1, kNoWindows);
  CHECK(frame.clip.Covers(kButton));
  f.session.SetCardUnderPointer(false);
  f.Show(1);
  f.Show(0);
  CHECK(!f.session.WantsFrame());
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
  const Frame frame = fresh.BuildFrame(1, kNoWindows);
  CHECK(frame.list.size() == 11);
  CHECK(frame.full);
}

void TestTheSessionWorksAtAnotherScale() {
  FakeShaper shaper(2);
  Session session(ScreenGeometry{1280, 800, 2}, SampleTheme(), shaper);
  session.Handle(PointerMotion{10, 10});
  const Frame frame = session.BuildFrame(1, kNoWindows);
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
  TestAChangeOfCursorShapeDamagesTheOldAndNewBoundsAndDrawsTheNewShape();
  TestMotionDamagesTheBoundsOfTheShapeTheCursorHas();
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
  TestAWindowIsDrawnOverTheCardAndUnderItsDecorationsAndTheCursor();
  TestADesktopWindowIsDrawnWithNoDecorations();
  TestAWindowsImageIsItsLastFramesPixelsInItsContentBox();
  TestAWindowIsDrawnInDevicePixelsAtTheScale();
  TestAFrameSmallerThanTheContentBoxIsDrawnAtItsTopLeftOverTheBackground();
  TestAFrameLargerThanTheContentBoxIsCutToItNotScaled();
  TestAFrameIsKeptAtItsDevicePixelSizeAtTheScale();
  TestAWindowWithNoFrameYetShowsItsBackground();
  TestWindowsAreDrawnBottomToTop();
  TestOnlyTheFocusedWindowHasTheFocusedTitleBar();
  TestTheHoveredCloseButtonIsDrawnHovered();
  TestDamageInUnitsIsDamageInDevicePixels();
  TestDamageInUnitsIsCutToTheScreen();
  TestAMoveGivesTheNewPositionAndDamagesLikeHandle();
  TestHandleSaysWhetherTheVariantChanged();
  TestTheCardUnderTheWindowsIsNotHoveredOrClicked();
  TestTheButtonsChangeFromTheCardsHoverIsDamaged();
  return check_status();
}
