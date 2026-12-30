// Covers: display-core R15, R16, R18, R27, R29; system-settings R9
//
// The session over a fake text shaper: the damage each input makes and the
// frames built from it, with no card (system-settings R9).
#include "core/session.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <variant>
#include <vector>

#include "../../../../../../tests/support/check.h"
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

// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::ColourRole;
using solibre::display::DrawImage;
using solibre::display::FillPolygon;
using solibre::display::FillRect;
using solibre::display::FillRoundedRect;
using solibre::display::Frame;
using solibre::display::InputEvent;
using solibre::display::PixelRect;
using solibre::display::PointerAbsolute;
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

constexpr ScreenGeometry kScreen{.width = 1280, .height = 800, .scale = 1};
constexpr std::int64_t kPixels = std::int64_t{1280} * 800;
const WindowStack kNoWindows(1280, 800);
// A part of the screen that something changed, clear of the pointer.
constexpr PixelRect kChanged{.x = 424, .y = 346, .width = 432, .height = 36};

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

  void Move(double dx, double dy) {
    session.MovePointer(PointerMotion{.dx = dx, .dy = dy});
  }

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

void TestTheFirstFrameIsTheWholeScene() {
  FakeShaper shaper(1);
  Session session(kScreen, SampleTheme(), shaper);
  CHECK(session.WantsFrame());
  const Frame frame = session.BuildFrame(1, kNoWindows);
  CHECK(frame.list.size() == 1 + 2);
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
  CHECK(session.CurrentVariant() == Variant::kLight);
}

// Covers: system-settings R3: a session starts in the variant it is given.
void TestASessionStartsInTheVariantItIsGiven() {
  FakeShaper shaper(1);
  Session session(kScreen, SampleTheme(), shaper, Variant::kDark);
  CHECK(session.CurrentVariant() == Variant::kDark);
  const Frame frame = session.BuildFrame(1, kNoWindows);
  CHECK(std::get<FillRect>(frame.list.at(0)).colour ==
        SampleColour(ColourRole::kDesktopBackground, Variant::kDark));
}

// Covers: system-settings R4: switching to another variant damages the whole
// screen and draws it in that variant; to the current one changes nothing.
void TestSwitchingTheVariantDamagesTheWholeScreenOnce() {
  Fixture f;
  CHECK(f.session.SetVariant(Variant::kDark));
  CHECK(f.session.CurrentVariant() == Variant::kDark);
  const Frame frame = f.Show(1);
  CHECK(frame.full);
  CHECK(frame.clip.Covers({0, 0, 1280, 800}));
  CHECK(frame.kernel.Covers({0, 0, 1280, 800}));
  CHECK(std::get<FillRect>(frame.list.at(0)).colour ==
        SampleColour(ColourRole::kDesktopBackground, Variant::kDark));
  f.Show(0);
  CHECK(!f.session.SetVariant(Variant::kDark));
  CHECK(!f.session.WantsFrame());
}

void TestNothingIsWantedOnceTheFrameIsShown() {
  FakeShaper shaper(1);
  Session session(kScreen, SampleTheme(), shaper);
  const Frame frame = session.BuildFrame(1, kNoWindows);
  CHECK(!frame.list.empty());
  session.FrameShown(1);
  CHECK(!session.WantsFrame());
}

void TestMotionWithinOnePixelWantsNoFrame() {
  Fixture f;
  f.Move(0.4, 0.4);
  f.Move(0.4, 0.4);
  CHECK(!f.session.WantsFrame());
  f.Move(0.4, 0.4);
  CHECK(f.session.WantsFrame());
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

// Covers: toolkit-parts R74: the pointing hand's change damages the arrow's
// bounds and its own, and the frame draws it.
void TestAChangeToThePointingHandDamagesBothBoundsAndDrawsItsMarks() {
  Fixture f;
  f.session.SetCursorShape(solibre::display::CursorShape::kPointer);
  const Frame frame = f.session.BuildFrame(1, kNoWindows);
  CHECK(frame.clip.Covers({639, 399, 13, 20}));
  CHECK(frame.clip.Covers(solibre::display::CursorBounds(
      {640, 400}, 1, solibre::display::CursorShape::kPointer)));
  CHECK(!frame.full);
  // The outline's fill and stroke, then a fill for each of three marks.
  const auto &mark = std::get<FillPolygon>(frame.list[frame.list.size() - 1]);
  CHECK(!mark.points.empty());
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
  f.session.MovePointer(PointerMotion{.dx = 10, .dy = 0});
  const Frame frame = f.Show(1);
  CHECK(IsPoint(Hotspot(frame), 670, 400));
  CHECK(!f.session.WantsFrame());
}

void TestAbsoluteMotionMapsTheRangeOntoTheScreen() {
  Fixture f;
  f.session.MovePointer(PointerAbsolute{.x = 0, .y = 0});
  CHECK(f.session.PointerPosition().x == 0);
  f.session.MovePointer(PointerAbsolute{.x = 1, .y = 1});
  CHECK(f.session.PointerPosition().x == 1279);
  CHECK(f.session.PointerPosition().y == 799);
  CHECK(f.session.WantsFrame());
}

void TestACursorOnlyFrameKeepsTheSceneAndShapesNothing() {
  Fixture f;
  const Frame before = f.session.BuildFrame(1, kNoWindows);
  f.session.FrameShown(1);
  f.Move(30, 30);
  f.shaper.ForgetCalls();
  const Frame frame = f.Show(0);
  CHECK(f.shaper.Calls().empty());
  CHECK(frame.list.size() == before.list.size());
  CHECK(std::get<FillRect>(frame.list[0]).rect.width == 1280);
}

void TestABurstWithABoundingRectangleOverHalfTheScreenIsFull() {
  Fixture f;
  // Twenty steps along the screen's diagonal.
  for (int i = 0; i < 20; ++i) {
    f.session.MovePointer(PointerAbsolute{.x = i / 19.0, .y = i / 19.0});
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
  f.session.Damage(kChanged);
  const Frame first = f.Show(1);
  CHECK(first.clip.Covers(kChanged));
  CHECK(first.kernel.Covers(kChanged));
  CHECK(!f.session.WantsFrame());
  const Frame other = f.session.BuildFrame(0, kNoWindows);
  CHECK(other.clip.Covers(kChanged));
  f.session.FrameShown(0);
  CHECK(f.session.BuildFrame(0, kNoWindows).clip.Empty());
}

void TestTheKernelIsToldOnlyTheChangesSinceTheFrameOnScreen() {
  Fixture f;
  f.session.Damage(kChanged);
  f.Show(1);
  f.Move(0, 100);
  const Frame frame = f.session.BuildFrame(0, kNoWindows);
  CHECK(frame.kernel.Rects().size() == 2);
  CHECK(!frame.kernel.Covers(kChanged));
  CHECK(frame.clip.Covers(kChanged));
}

bool HasFill(const solibre::display::DrawList &list,
             const solibre::display::Colour &colour) {
  for (const auto &command : list) {
    if (const auto *fill = std::get_if<FillRect>(&command);
        fill && (fill->colour == colour)) {
      return true;
    }

    if (const auto *rounded = std::get_if<FillRoundedRect>(&command);
        rounded && (rounded->colour == colour)) {
      return true;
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
      stack.Place(WindowKey{.app = 1, .id = id}, "w", 200, 100);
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

void TestAWindowIsDrawnOverTheBackgroundAndUnderItsDecorationsAndTheCursor() {
  FakeShaper shaper(1);
  Session session(kScreen, SampleTheme(), shaper);
  WindowStack stack(1280, 800);
  ShowingWindow(stack, 1, 1);
  const Frame frame = session.BuildFrame(1, stack);
  CHECK(frame.list.size() > 1 + 1 + 2);
  CHECK(FirstImage(frame) == 1);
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
  solibre::display::Window *bar = stack.PlaceDesktop(
      WindowKey{.app = 2, .id = 1}, solibre::display::WindowKind::kMenu, "",
      PixelRect{.x = 0, .y = 28, .width = 40, .height = 28});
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
  const auto &image = std::get<DrawImage>(frame.list[1]);
  CHECK(image.dest.x == 40);
  CHECK(image.dest.y == 72);
  CHECK(image.dest.width == 200);
  CHECK(image.dest.height == 100);
  CHECK(image.source.pixels.data() == window->shown->View().pixels.data());
}

void TestAWindowIsDrawnInDevicePixelsAtTheScale() {
  FakeShaper shaper(2);
  Session session(ScreenGeometry{.width = 1280, .height = 800, .scale = 2},
                  SampleTheme(), shaper);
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
  const auto &fill = std::get<FillRect>(frame.list[1]);
  CHECK(fill.colour == Role(ColourRole::kWindowBackground));
  CHECK(IsBox(fill.rect, 40, 72, 260, 100));
  const auto &image = std::get<DrawImage>(frame.list[2]);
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
  Session session(ScreenGeometry{.width = 1280, .height = 800, .scale = 2},
                  SampleTheme(), shaper);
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
  stack.Place(WindowKey{.app = 1, .id = 1}, "w", 200, 100);
  const Frame frame = session.BuildFrame(1, stack);
  CHECK(FirstImage(frame) == frame.list.size());
  const auto &fill = std::get<FillRect>(frame.list[1]);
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
  stack.Raise(WindowKey{.app = 1, .id = 1});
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
  stack.Focus(WindowKey{.app = 1, .id = 1});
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
  const Frame hovered =
      session.BuildFrame(1, stack, WindowKey{.app = 1, .id = 1});
  CHECK(HasFill(hovered.list, Role(ColourRole::kWindowCloseFillHover)));
  const Frame other =
      session.BuildFrame(1, stack, WindowKey{.app = 1, .id = 2});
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
  Session session_{ScreenGeometry{.width = 1280, .height = 800, .scale = 2},
                   SampleTheme(), shaper_};
  const WindowStack stack_{640, 400};
};

void TestDamageInUnitsIsDamageInDevicePixels() {
  DoubledSession doubled;
  Session &session = doubled.Get();
  const WindowStack &stack = doubled.Stack();
  CHECK(!session.WantsFrame());
  session.DamageUnits({.x = 10, .y = 20, .width = 30, .height = 40});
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
  session.DamageUnits({.x = 600, .y = 380, .width = 100, .height = 100});
  const Frame edge = session.BuildFrame(1, stack);
  CHECK(edge.clip.Covers({1200, 760, 80, 40}));
  CHECK(edge.clip.Area() == 3200);
}

void TestAMoveGivesTheNewPositionAndDamagesTheCursor() {
  Fixture f;
  const auto after = f.session.MovePointer(PointerMotion{.dx = 100, .dy = 50});
  CHECK(IsPoint(after, 740, 450));
  CHECK(f.session.WantsFrame());
  const auto absolute =
      f.session.MovePointer(PointerAbsolute{.x = 0.5, .y = 0.25});
  CHECK(IsPoint(absolute, 640, 200));
  CHECK(IsPoint(f.session.PointerPosition(), 640, 200));
}

void TestARestartedSessionStartsAsTheFirst() {
  FakeShaper shaper(1);
  Session used(kScreen, SampleTheme(), shaper);
  used.MovePointer(PointerMotion{.dx = 156, .dy = 88});
  Session fresh(kScreen, SampleTheme(), shaper);
  CHECK(fresh.CurrentVariant() == Variant::kLight);
  CHECK(IsPoint(fresh.PointerPosition(), 640, 400));
  const Frame frame = fresh.BuildFrame(1, kNoWindows);
  CHECK(frame.list.size() == 3);
  CHECK(frame.full);
}

void TestTheSessionWorksAtAnotherScale() {
  FakeShaper shaper(2);
  Session session(ScreenGeometry{.width = 1280, .height = 800, .scale = 2},
                  SampleTheme(), shaper);
  session.MovePointer(PointerMotion{.dx = 10, .dy = 10});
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
  TestASessionStartsInTheVariantItIsGiven();
  TestSwitchingTheVariantDamagesTheWholeScreenOnce();
  TestNothingIsWantedOnceTheFrameIsShown();
  TestMotionWithinOnePixelWantsNoFrame();
  TestMotionAgainstAnEdgeWantsNoFrame();
  TestMotionDamagesTheCursorBeforeAndAfter();
  TestAChangeOfCursorShapeDamagesTheOldAndNewBoundsAndDrawsTheNewShape();
  TestAChangeToThePointingHandDamagesBothBoundsAndDrawsItsMarks();
  TestMotionDamagesTheBoundsOfTheShapeTheCursorHas();
  TestMotionBeforeTheNextFrameGivesOneFrameAtTheLatestPosition();
  TestAbsoluteMotionMapsTheRangeOntoTheScreen();
  TestACursorOnlyFrameKeepsTheSceneAndShapesNothing();
  TestABurstWithABoundingRectangleOverHalfTheScreenIsFull();
  TestASmallBurstIsPartial();
  TestALongBurstKeepsEveryRegionWithinSixteenRectangles();
  TestEachBufferRedrawsWhatItMissed();
  TestTheKernelIsToldOnlyTheChangesSinceTheFrameOnScreen();
  TestARestartedSessionStartsAsTheFirst();
  TestTheSessionWorksAtAnotherScale();
  TestAWindowIsDrawnOverTheBackgroundAndUnderItsDecorationsAndTheCursor();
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
  TestAMoveGivesTheNewPositionAndDamagesTheCursor();
  return check_status();
}
