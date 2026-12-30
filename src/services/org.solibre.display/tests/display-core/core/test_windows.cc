// Covers: scene-workers R34, R39, R40; toolkit-demo R47, R50;
// toolkit-parts R10, R11, R12, R13, R25, R26
//
// The window stack: Placement's order, stacking and focus, the part of a
// window a point is over, a move that keeps the title bar on the screen, and
// the lease a window holds; owned windows that stay directly above their
// owner through raises, presses and closes; panel windows that float above the
// normal windows and hide while their app is not the focused app; title-bar
// buttons that decide the close button; and a pop-up menu placed above
// everything, for the focused window only.
#include "core/windows.h"

#include <algorithm>
#include <cstdint>
#include <iterator>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "../../../../../../tests/support/check.h"
#include "../../../../../../tests/support/cxx/expect.h"
#include "../pixel_leases.h"
#include "core/pixels.h"
#include "drawing/draw_list.h"
#include "drawing/geometry.h"
#include "window_geometry_checks.h"

// The screen, the boxes and the points are the cases' own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::FrameOf;
using solibre::display::FrameOfWindow;
using solibre::display::Hit;
using solibre::display::kDockBand;
using solibre::display::kLeastContentTop;
using solibre::display::MenuClosed;
using solibre::display::Part;
using solibre::display::PixelRect;
using solibre::display::PointF;
using solibre::display::ResizeEdge;
using solibre::display::Window;
using solibre::display::WindowKey;
using solibre::display::WindowKind;
using solibre::display::WindowStack;
using solibre::display::testing::CountedLease;
using solibre::testing::Expect;

// The window the point is over, or a key of no window.
WindowKey OwnerAt(const WindowStack &stack, double x, double y) {
  const std::optional<Hit> hit = stack.At(PointF{.x = x, .y = y});
  return hit ? hit->window : WindowKey{};
}

constexpr WindowKey kA{.app = 1, .id = 1};
constexpr WindowKey kB{.app = 1, .id = 2};
constexpr WindowKey kC{.app = 2, .id = 1};

void TestTheFirstWindowIsAt40And72AndEachNextOne32RightAndDown() {
  WindowStack stack(800, 600);
  const Window *first = stack.Place(kA, "a", 100, 80);
  Expect(first != nullptr &&
         first->content ==
             PixelRect{.x = 40, .y = 72, .width = 100, .height = 80});
  const Window *second = stack.Place(kB, "b", 50, 50);
  Expect(second != nullptr &&
         second->content ==
             PixelRect{.x = 72, .y = 104, .width = 50, .height = 50});
  const Window *third = stack.Place(kC, "c", 60, 60);
  Expect(third != nullptr &&
         third->content ==
             PixelRect{.x = 104, .y = 136, .width = 60, .height = 60});
}

void TestAWindowWhoseFrameWouldLeaveTheScreenStartsAgainAt40And72() {
  WindowStack stack(200, 400);
  Expect(stack.Place(kA, "a", 100, 80)->content ==
         PixelRect{.x = 40, .y = 72, .width = 100, .height = 80});
  // 72 + 32 + 80 would put the frame's bottom past 200 only when taller.
  Expect(stack.Place(kB, "b", 100, 80)->content ==
         PixelRect{.x = 72, .y = 104, .width = 100, .height = 80});
  Expect(stack.Place(kC, "c", 100, 80)->content ==
         PixelRect{.x = 40, .y = 72, .width = 100, .height = 80});
}

void TestAWindowGivenItsPlaceKeepsItAndLeavesTheOrderAlone() {
  WindowStack stack(800, 600);
  Expect(stack.Place(kA, "a", 100, 80)->content ==
         PixelRect{.x = 40, .y = 72, .width = 100, .height = 80});
  const Window *kept = stack.Place(
      kB, "b", 30, 30, PixelRect{.x = 300, .y = 200, .width = 0, .height = 0});
  Expect(kept != nullptr &&
         kept->content ==
             PixelRect{.x = 300, .y = 200, .width = 30, .height = 30});
  Expect(stack.Place(kC, "c", 60, 60)->content ==
         PixelRect{.x = 72, .y = 104, .width = 60, .height = 60});
}

void TestAWindowThatIsThereAlreadyIsNotPlacedAgain() {
  WindowStack stack(800, 600);
  Expect(stack.Place(kA, "a", 100, 80) != nullptr);
  Expect(stack.Place(kA, "again", 10, 10) == nullptr);
  Expect(stack.BottomToTop().size() == 1);
  Expect(stack.Find(kA)->title == "a");
}

void TestANewWindowIsOnTopAndFocused() {
  WindowStack stack(800, 600);
  stack.Place(kA, "a", 100, 80);
  stack.Place(kB, "b", 100, 80);
  Expect(stack.BottomToTop().size() == 2);
  Expect(stack.BottomToTop().back().key == kB);
  Expect(stack.Focused() == kB);
}

void TestRaisingMovesAWindowToTheTopAndKeepsTheOrderOfTheRest() {
  WindowStack stack(800, 600);
  stack.Place(kA, "a", 10, 10);
  stack.Place(kB, "b", 10, 10);
  stack.Place(kC, "c", 10, 10);
  stack.Raise(kA);
  const auto &order = stack.BottomToTop();
  Expect(order.at(0).key == kB && order.at(1).key == kC &&
         order.at(2).key == kA);
  stack.Raise(WindowKey{.app = 9, .id = 9});
  Expect(stack.BottomToTop().back().key == kA);
}

void TestFocusReportsWhatItTookTheFocusFromOnlyWhenItChanged() {
  WindowStack stack(800, 600);
  stack.Place(kA, "a", 10, 10);
  stack.Place(kB, "b", 10, 10);
  Expect(!stack.Focus(kB).has_value());
  Expect(stack.Focus(kA) == kB);
  Expect(stack.Focused() == kA);
  Expect(stack.Focus(std::nullopt) == kA);
  Expect(!stack.Focused().has_value());
  Expect(!stack.Focus(std::nullopt).has_value());
}

void TestRemovingTheFocusedWindowLeavesNoneFocused() {
  WindowStack stack(800, 600);
  stack.Place(kA, "a", 10, 10);
  stack.Place(kB, "b", 10, 10);
  stack.Remove(kA);
  Expect(stack.Focused() == kB);
  stack.Remove(kB);
  Expect(!stack.Focused().has_value());
  Expect(stack.BottomToTop().empty());
  stack.Remove(kB);
}

// A window at (100, 100), 200 by 100: its frame is (99, 71) 202 by 130, its
// title bar (100, 72) 200 by 28, its close square (106, 76) 20 by 20.
WindowStack OneWindow() {
  WindowStack stack(800, 600);
  stack.Place(kA, "a", 200, 100,
              PixelRect{.x = 100, .y = 100, .width = 0, .height = 0});
  return stack;
}

void TestAPointIsOverTheContentTheCloseButtonTheTitleBarOrTheBorder() {
  const WindowStack stack = OneWindow();
  const auto part = [&stack](double x, double y) {
    const std::optional<Hit> hit = stack.At(PointF{.x = x, .y = y});
    return hit ? std::optional<Part>(hit->part) : std::nullopt;
  };
  Expect(part(150, 150) == Part::kContent);
  Expect(part(100, 100) == Part::kContent);
  Expect(part(110, 80) == Part::kCloseButton);
  Expect(part(106, 76) == Part::kCloseButton);
  Expect(part(126, 96) == Part::kTitleBar);
  Expect(part(250, 80) == Part::kTitleBar);
  Expect(part(99, 150) == Part::kBorder);
  Expect(part(300, 150) == Part::kBorder);
  Expect(part(150, 200) == Part::kBorder);
  Expect(part(150, 71) == Part::kBorder);
  Expect(part(98, 150) == std::nullopt);
  Expect(part(150, 201) == std::nullopt);
  Expect(OwnerAt(stack, 150, 150) == kA);
}

void TestTheTopmostWindowThePointIsInWins() {
  WindowStack stack(800, 600);
  stack.Place(kA, "a", 200, 100,
              PixelRect{.x = 100, .y = 100, .width = 0, .height = 0});
  stack.Place(kB, "b", 200, 100,
              PixelRect{.x = 150, .y = 120, .width = 0, .height = 0});
  Expect(OwnerAt(stack, 160, 130) == kB);
  Expect(OwnerAt(stack, 110, 110) == kA);
  stack.Raise(kA);
  Expect(OwnerAt(stack, 160, 130) == kA);
}

void TestAMoveKeeps32UnitsOfTheTitleBarOnTheScreen() {
  WindowStack stack(800, 600);
  stack.Place(kA, "a", 200, 100,
              PixelRect{.x = 100, .y = 100, .width = 0, .height = 0});
  stack.MoveBy(kA, 10, -5);
  Expect(stack.Find(kA)->content ==
         PixelRect{.x = 110, .y = 95, .width = 200, .height = 100});
  stack.MoveBy(kA, -1000, -1000);
  Expect(stack.Find(kA)->content ==
         PixelRect{.x = -168, .y = 57, .width = 200, .height = 100});
  stack.MoveBy(kA, 5000, 5000);
  Expect(stack.Find(kA)->content ==
         PixelRect{.x = 768, .y = 600, .width = 200, .height = 100});
  stack.MoveBy(WindowKey{.app = 9, .id = 9}, 1, 1);
}

void TestANarrowWindowKeepsItsWholeTitleBarHorizontally() {
  WindowStack stack(800, 600);
  stack.Place(kA, "a", 20, 20,
              PixelRect{.x = 100, .y = 100, .width = 0, .height = 0});
  stack.MoveBy(kA, -1000, 0);
  Expect(stack.Find(kA)->content.x == 0);
}

void TestAWindowHoldsItsLeaseUntilItIsRemoved() {
  int alive = 0;
  WindowStack stack(800, 600);
  Window *window = stack.Place(kA, "a", 10, 10);
  window->shown = std::make_unique<CountedLease>(&alive);
  window->worker = 7;
  window->buffer = 3;
  Expect(alive == 1);
  Expect(window->shown->View().width == 0);
  window->shown = std::make_unique<CountedLease>(&alive);
  Expect(alive == 1);
  Expect(stack.Find(kA)->worker == 7 && stack.Find(kA)->buffer == 3);
  stack.Remove(kA);
  Expect(alive == 0);
}

void TestAFrameIsTheContentWithItsTitleBarAndBorder() {
  const PixelRect frame =
      FrameOf(PixelRect{.x = 100, .y = 100, .width = 200, .height = 100});
  Expect(frame == PixelRect{.x = 99, .y = 71, .width = 202, .height = 130});
}

// A resizable window at (100, 100), 200 by 100, minimum 64 by 64: its frame is
// (99, 71) to (301, 201), so its resize band is 5 units outside that.
WindowStack ResizableWindow() {
  WindowStack stack(800, 600);
  stack
      .Place(kA, "a", 200, 100,
             PixelRect{.x = 100, .y = 100, .width = 0, .height = 0})
      ->resizable = true;
  return stack;
}

std::optional<ResizeEdge> EdgeAt(const WindowStack &stack, double x, double y) {
  const std::optional<Hit> hit = stack.At(PointF{.x = x, .y = y});
  if (!hit || hit->part != Part::kResize) {
    return std::nullopt;
  }
  return hit->edge;
}

// Covers: toolkit-demo R47, Decorations: a resizable window's band is 5 units
// outside its border, and takes the edge's side.
void TestAResizableWindowsBandOutsideItsBorderGivesItsEdge() {
  const WindowStack stack = ResizableWindow();
  Expect(EdgeAt(stack, 303, 150) == ResizeEdge::kRight);
  Expect(EdgeAt(stack, 97, 150) == ResizeEdge::kLeft);
  Expect(EdgeAt(stack, 200, 68) == ResizeEdge::kTop);
  Expect(EdgeAt(stack, 200, 203) == ResizeEdge::kBottom);
  // The band is 5 units wide: 301 to 306 on the right, 94 to 99 on the left.
  Expect(EdgeAt(stack, 301, 150) == ResizeEdge::kRight);
  Expect(EdgeAt(stack, 305.5, 150) == ResizeEdge::kRight);
  Expect(!EdgeAt(stack, 306, 150).has_value());
  Expect(EdgeAt(stack, 94, 150) == ResizeEdge::kLeft);
  Expect(!EdgeAt(stack, 93.5, 150).has_value());
  Expect(EdgeAt(stack, 200, 66) == ResizeEdge::kTop);
  Expect(!EdgeAt(stack, 200, 65.5).has_value());
  Expect(EdgeAt(stack, 200, 205.5) == ResizeEdge::kBottom);
  Expect(!EdgeAt(stack, 200, 206).has_value());
}

// Covers: toolkit-demo R47, Decorations: within 12 units of a corner along an
// edge, and in the square outside both, the area is that corner's.
void TestTheBandWithin12UnitsOfACornerGivesTheCorner() {
  const WindowStack stack = ResizableWindow();
  Expect(EdgeAt(stack, 303, 203) == ResizeEdge::kBottomRight);
  Expect(EdgeAt(stack, 303, 189) == ResizeEdge::kBottomRight);
  Expect(EdgeAt(stack, 303, 188.5) == ResizeEdge::kRight);
  Expect(EdgeAt(stack, 289, 203) == ResizeEdge::kBottomRight);
  Expect(EdgeAt(stack, 288.5, 203) == ResizeEdge::kBottom);
  Expect(EdgeAt(stack, 97, 68) == ResizeEdge::kTopLeft);
  Expect(EdgeAt(stack, 97, 82.5) == ResizeEdge::kTopLeft);
  Expect(EdgeAt(stack, 97, 83) == ResizeEdge::kLeft);
  Expect(EdgeAt(stack, 110.5, 68) == ResizeEdge::kTopLeft);
  Expect(EdgeAt(stack, 111, 68) == ResizeEdge::kTop);
  Expect(EdgeAt(stack, 303, 68) == ResizeEdge::kTopRight);
  Expect(EdgeAt(stack, 97, 203) == ResizeEdge::kBottomLeft);
  Expect(EdgeAt(stack, 97, 190) == ResizeEdge::kBottomLeft);
  Expect(EdgeAt(stack, 110, 203) == ResizeEdge::kBottomLeft);
}

// Covers: toolkit-demo R47, Decorations: only a resizable window has a band,
// and the frame itself is never in it.
void TestOnlyAResizableWindowHasABandAndTheFrameIsNotInIt() {
  WindowStack fixed(800, 600);
  fixed.Place(kA, "a", 200, 100,
              PixelRect{.x = 100, .y = 100, .width = 0, .height = 0});
  Expect(!fixed.At(PointF{.x = 303, .y = 150}).has_value());
  const WindowStack stack = ResizableWindow();
  const std::optional<Hit> border = stack.At(PointF{.x = 300.5, .y = 150});
  Expect(border && border->part == Part::kBorder);
  const std::optional<Hit> edge = stack.At(PointF{.x = 303, .y = 150});
  Expect(edge && edge->window == kA && edge->part == Part::kResize);
}

// Covers: toolkit-demo R47, Decorations: a window's band takes the pointer
// before a window below it and after a window above it.
void TestABandTakesThePointerAfterWindowsAboveAndBeforeThoseBelow() {
  WindowStack stack(800, 600);
  stack.Place(kB, "b", 200, 100,
              PixelRect{.x = 250, .y = 100, .width = 0, .height = 0});
  stack
      .Place(kA, "a", 200, 100,
             PixelRect{.x = 100, .y = 100, .width = 0, .height = 0})
      ->resizable = true;
  // A's right band is over B's content, and A is above B.
  Expect(EdgeAt(stack, 303, 150) == ResizeEdge::kRight);
  stack.Raise(kB);
  const std::optional<Hit> over = stack.At(PointF{.x = 303, .y = 150});
  Expect(over && over->window == kB && over->part == Part::kContent);
}

void TestResizingFromTheRightEdgeChangesOnlyTheWidth() {
  WindowStack stack = ResizableWindow();
  const PixelRect start = stack.Find(kA)->content;
  const PixelRect grown = stack.Resize(kA, ResizeEdge::kRight, start, 30, 999);
  Expect(grown == PixelRect{.x = 100, .y = 100, .width = 230, .height = 100});
  Expect(stack.Find(kA)->content == grown);
  Expect(stack.Resize(kA, ResizeEdge::kBottom, start, 999, -20) ==
         PixelRect{.x = 100, .y = 100, .width = 200, .height = 80});
}

void TestResizingFromTheLeftOrTopEdgeMovesTheOppositeEdgeNever() {
  WindowStack stack = ResizableWindow();
  const PixelRect start = stack.Find(kA)->content;
  Expect(stack.Resize(kA, ResizeEdge::kLeft, start, -20, 0) ==
         PixelRect{.x = 80, .y = 100, .width = 220, .height = 100});
  Expect(stack.Resize(kA, ResizeEdge::kLeft, start, 30, 0) ==
         PixelRect{.x = 130, .y = 100, .width = 170, .height = 100});
  Expect(stack.Resize(kA, ResizeEdge::kTop, start, 0, -30) ==
         PixelRect{.x = 100, .y = 70, .width = 200, .height = 130});
  Expect(stack.Resize(kA, ResizeEdge::kTopLeft, start, 10, 10) ==
         PixelRect{.x = 110, .y = 110, .width = 190, .height = 90});
  Expect(stack.Resize(kA, ResizeEdge::kBottomRight, start, 10, 10) ==
         PixelRect{.x = 100, .y = 100, .width = 210, .height = 110});
  Expect(stack.Resize(kA, ResizeEdge::kTopRight, start, 10, 10) ==
         PixelRect{.x = 100, .y = 110, .width = 210, .height = 90});
  Expect(stack.Resize(kA, ResizeEdge::kBottomLeft, start, 10, 10) ==
         PixelRect{.x = 110, .y = 100, .width = 190, .height = 110});
}

// Covers: toolkit-demo R47: the size stays between the window's minimum and
// 4,096 units, and the opposite edge stays where it was.
void TestAResizeKeepsTheMinimumAndTheMostOf4096Units() {
  WindowStack stack = ResizableWindow();
  stack.Find(kA)->min_width = 120;
  stack.Find(kA)->min_height = 90;
  const PixelRect start = stack.Find(kA)->content;
  Expect(stack.Resize(kA, ResizeEdge::kRight, start, -500, 0) ==
         PixelRect{.x = 100, .y = 100, .width = 120, .height = 100});
  Expect(stack.Resize(kA, ResizeEdge::kLeft, start, 500, 0) ==
         PixelRect{.x = 180, .y = 100, .width = 120, .height = 100});
  Expect(stack.Resize(kA, ResizeEdge::kTop, start, 0, 500) ==
         PixelRect{.x = 100, .y = 110, .width = 200, .height = 90});
  Expect(stack.Resize(kA, ResizeEdge::kBottomRight, start, 9000, 9000) ==
         PixelRect{.x = 100, .y = 100, .width = 4096, .height = 4096});
  Expect(stack.Resize(kA, ResizeEdge::kLeft, start, -9000, 0) ==
         PixelRect{.x = -3796, .y = 100, .width = 4096, .height = 100});
}

// Covers: toolkit-demo R47: at least 32 units of the title bar stay on screen.
void TestAResizeKeepsTheTitleBarOnTheScreen() {
  WindowStack stack = ResizableWindow();
  const PixelRect start = stack.Find(kA)->content;
  // The top edge goes no higher than the frame's top at the menu bar's bottom
  // edge (R40), and the bottom edge stays where it was.
  Expect(stack.Resize(kA, ResizeEdge::kTop, start, 0, -500) ==
         PixelRect{.x = 100, .y = 57, .width = 200, .height = 143});
  // A left edge dragged right keeps 32 units of the title bar on the screen,
  // as far as the right edge allows.
  WindowStack right(800, 600);
  right
      .Place(kA, "a", 200, 100,
             PixelRect{.x = 700, .y = 100, .width = 0, .height = 0})
      ->resizable = true;
  const PixelRect far = right.Find(kA)->content;
  Expect(right.Resize(kA, ResizeEdge::kLeft, far, 1000, 0) ==
         PixelRect{.x = 768, .y = 100, .width = 132, .height = 100});
}

// Covers: toolkit-demo R47: a window's device pixels stay within 8,192 along
// an edge.
void TestAResizeKeepsEachEdgeWithin8192DevicePixels() {
  WindowStack stack(800, 600, 3);
  stack
      .Place(kA, "a", 200, 100,
             PixelRect{.x = 100, .y = 100, .width = 0, .height = 0})
      ->resizable = true;
  const PixelRect start = stack.Find(kA)->content;
  // 2,730 units are 8,190 device pixels; 2,731 are 8,193.
  Expect(stack.Resize(kA, ResizeEdge::kBottomRight, start, 9000, 9000) ==
         PixelRect{.x = 100, .y = 100, .width = 2730, .height = 2730});
}

// Covers: toolkit-demo R47: the windows of an app connection together have at
// most 64 Mi device pixels.
void TestAResizeKeepsTheAppsWindowsWithin64MiDevicePixels() {
  WindowStack stack = ResizableWindow();
  for (std::uint32_t id = 2; id <= 4; ++id) {
    stack.Place(WindowKey{.app = 1, .id = id}, "big", 4096, 4096,
                PixelRect{.x = 0, .y = 100, .width = 0, .height = 0});
  }
  stack.Place(WindowKey{.app = 1, .id = 5}, "half", 4096, 2048,
              PixelRect{.x = 0, .y = 100, .width = 0, .height = 0});
  // Another app's windows are not counted.
  stack.Place(kC, "other", 4096, 4096,
              PixelRect{.x = 0, .y = 100, .width = 0, .height = 0});
  const PixelRect start = stack.Find(kA)->content;
  // 64 Mi less 3 x 16 Mi and 8 Mi leaves 8 Mi: 4,096 wide has 2,048 high.
  Expect(stack.Resize(kA, ResizeEdge::kBottomRight, start, 9000, 9000) ==
         PixelRect{.x = 100, .y = 100, .width = 4096, .height = 2048});
  Expect(stack.Resize(kA, ResizeEdge::kBottom, start, 0, 9000) ==
         PixelRect{.x = 100, .y = 100, .width = 200, .height = 4096});
}

void TestResizingAWindowThatIsNotResizableOrNotThereChangesNothing() {
  WindowStack stack(800, 600);
  stack.Place(kA, "a", 200, 100,
              PixelRect{.x = 100, .y = 100, .width = 0, .height = 0});
  const PixelRect start = stack.Find(kA)->content;
  Expect(stack.Resize(kA, ResizeEdge::kRight, start, 30, 0) == start);
  Expect(stack.Find(kA)->content == start);
  Expect(stack.Resize(kB, ResizeEdge::kRight, start, 30, 0) == start);
}

void TestAWindowStartsWithTheSmallestMinimumAndIsNotResizable() {
  WindowStack stack(800, 600);
  const Window *window = stack.Place(kA, "a", 200, 100);
  Expect(window->min_width == 64 && window->min_height == 64);
  Expect(!window->resizable);
}

// Covers: desktop Placement: a window whose frame would reach into the
// screen's bottom 68 units starts again at (40, 72), and one that ends on the
// band's edge does not.
void TestAWindowWhoseFrameReachesIntoTheBottom68UnitsStartsAgain() {
  Expect(kDockBand == 68);
  WindowStack stack(800, 400);
  stack.Place(kA, "a", 100, 163);
  stack.Place(kB, "b", 100, 163);
  stack.Place(kC, "c", 100, 163);
  // 168 + 163 + 1 is 332, the top of the band.
  Expect(stack.Place(WindowKey{.app = 3, .id = 1}, "d", 100, 163)->content ==
         PixelRect{.x = 136, .y = 168, .width = 100, .height = 163});
  WindowStack over(800, 400);
  over.Place(kA, "a", 100, 164);
  over.Place(kB, "b", 100, 164);
  over.Place(kC, "c", 100, 164);
  Expect(over.Place(WindowKey{.app = 3, .id = 1}, "d", 100, 164)->content ==
         PixelRect{.x = 40, .y = 72, .width = 100, .height = 164});
}

constexpr WindowKey kBar{.app = 9, .id = 1};
constexpr WindowKey kDock{.app = 9, .id = 2};
constexpr WindowKey kMenu{.app = 9, .id = 3};
constexpr WindowKey kOtherMenu{.app = 9, .id = 4};

// The bar `kBar` along the top of an 800 by 600 screen, 28 high.
void PlaceBar(WindowStack &stack) {
  stack.PlaceDesktop(kBar, WindowKind::kBar, "",
                     PixelRect{.x = 0, .y = 0, .width = 800, .height = 28});
}

// The menu `kMenu`, 100 by 100, just below the bar at its left end.
void PlaceMenu(WindowStack &stack) {
  stack.PlaceDesktop(kMenu, WindowKind::kMenu, "",
                     PixelRect{.x = 0, .y = 28, .width = 100, .height = 100});
}

// The dock `kDock`, 100 by 68, at the bottom left of an 800 by 600 screen.
void PlaceDock(WindowStack &stack) {
  stack.PlaceDesktop(kDock, WindowKind::kDock, "",
                     PixelRect{.x = 0, .y = 532, .width = 100, .height = 68});
}

void TestAWindowIsNormalUntilTheDesktopPlacesAnother() {
  WindowStack stack(800, 600);
  Expect(stack.Place(kA, "a", 10, 10)->kind == WindowKind::kNormal);
  const Window *bar =
      stack.PlaceDesktop(kBar, WindowKind::kBar, "",
                         PixelRect{.x = 0, .y = 0, .width = 800, .height = 28});
  Expect(bar != nullptr && bar->kind == WindowKind::kBar);
  Expect(stack.PlaceDesktop(kBar, WindowKind::kBar, "", PixelRect{}) ==
         nullptr);
  Expect(stack.PlaceDesktop(kA, WindowKind::kDock, "", PixelRect{}) == nullptr);
}

void TestADesktopWindowIsKeptOnTheScreenMovedLeftAndUp() {
  WindowStack stack(800, 600);
  const Window *menu = stack.PlaceDesktop(
      kMenu, WindowKind::kMenu, "",
      PixelRect{.x = 780, .y = 500, .width = 100, .height = 200});
  Expect(menu->content ==
         PixelRect{.x = 700, .y = 400, .width = 100, .height = 200});
  const Window *dock = stack.PlaceDesktop(
      kDock, WindowKind::kDock, "",
      PixelRect{.x = -30, .y = -5, .width = 300, .height = 68});
  Expect(dock->content ==
         PixelRect{.x = 0, .y = 0, .width = 300, .height = 68});
  const Window *tall = stack.PlaceDesktop(
      kBar, WindowKind::kBar, "",
      PixelRect{.x = 50, .y = 50, .width = 900, .height = 700});
  Expect(tall->content ==
         PixelRect{.x = 0, .y = 0, .width = 900, .height = 700});
}

void TestThreeLayersNormalWindowsThenTheBarAndDockThenMenus() {
  WindowStack stack(800, 600);
  stack.Place(kA, "a", 10, 10);
  PlaceBar(stack);
  stack.Place(kB, "b", 10, 10);
  PlaceMenu(stack);
  stack.PlaceDesktop(kDock, WindowKind::kDock, "",
                     PixelRect{.x = 100, .y = 532, .width = 200, .height = 68});
  stack.Place(kC, "c", 10, 10);
  const auto &order = stack.BottomToTop();
  Expect(order.size() == 6);
  Expect(order.at(0).key == kA && order.at(1).key == kB &&
         order.at(2).key == kC);
  Expect(order.at(3).key == kBar && order.at(4).key == kDock &&
         order.at(5).key == kMenu);
}

void TestADesktopWindowHasNoFrameAndAMenuIsAboveTheRest() {
  WindowStack stack(800, 600);
  stack.Place(kA, "a", 200, 100,
              PixelRect{.x = 100, .y = 100, .width = 0, .height = 0});
  stack.PlaceDesktop(kDock, WindowKind::kDock, "",
                     PixelRect{.x = 100, .y = 300, .width = 200, .height = 68});
  Expect(FrameOfWindow(*stack.Find(kDock)) ==
         PixelRect{.x = 100, .y = 300, .width = 200, .height = 68});
  Expect(FrameOfWindow(*stack.Find(kA)) ==
         FrameOf(PixelRect{.x = 100, .y = 100, .width = 200, .height = 100}));
  // No border, title bar or resize area round it.
  Expect(!stack.At(PointF{.x = 99, .y = 310}).has_value());
  Expect(!stack.At(PointF{.x = 150, .y = 299}).has_value());
  const std::optional<Hit> top_left = stack.At(PointF{.x = 100, .y = 300});
  Expect(top_left.has_value() && top_left->part == Part::kContent);
  const std::optional<Hit> bottom_right = stack.At(PointF{.x = 299, .y = 367});
  Expect(bottom_right.has_value() && bottom_right->part == Part::kContent);
  stack.Find(kDock)->resizable = true;
  Expect(!stack.At(PointF{.x = 97, .y = 330}).has_value());
  // A normal window under a menu is hidden by it.
  stack.PlaceDesktop(kMenu, WindowKind::kMenu, "",
                     PixelRect{.x = 110, .y = 110, .width = 50, .height = 50});
  Expect(OwnerAt(stack, 120, 120) == kMenu);
}

void TestADesktopWindowDoesNotTakeTheFocusButAMenuDoes() {
  WindowStack stack(800, 600);
  stack.Place(kA, "a", 10, 10);
  PlaceBar(stack);
  PlaceDock(stack);
  Expect(stack.Focused() == kA);
  Expect(!stack.MenuShown());
  PlaceMenu(stack);
  Expect(stack.MenuShown());
  Expect(stack.Focused() == kMenu);
}

void TestARaiseNeverMovesAWindowAboveTheDesktopsOrADesktopWindow() {
  WindowStack stack(800, 600);
  stack.Place(kA, "a", 10, 10);
  stack.Place(kB, "b", 10, 10);
  PlaceBar(stack);
  PlaceDock(stack);
  stack.Raise(kA);
  Expect(stack.BottomToTop().at(1).key == kA);
  Expect(stack.BottomToTop().at(2).key == kBar);
  stack.Raise(kBar);
  Expect(stack.BottomToTop().at(2).key == kBar);
  Expect(stack.BottomToTop().at(3).key == kDock);
}

void TestRaiseAllLiftsTheKeysAboveTheOtherNormalWindowsInTheirOrder() {
  WindowStack stack(800, 600);
  const WindowKey d{.app = 2, .id = 2};
  stack.Place(kA, "a", 10, 10);
  stack.Place(kB, "b", 10, 10);
  stack.Place(kC, "c", 10, 10);
  stack.Place(d, "d", 10, 10);
  PlaceBar(stack);
  stack.RaiseAll({kC, kA, kBar, WindowKey{.app = 7, .id = 7}});
  const auto &order = stack.BottomToTop();
  Expect(order.size() == 5);
  Expect(order.at(0).key == kB && order.at(1).key == d &&
         order.at(2).key == kA && order.at(3).key == kC &&
         order.at(4).key == kBar);
}

// Covers: desktop R40: no frame is placed or moved above the menu bar's
// bottom edge.
void TestNoFrameIsPlacedOrMovedAboveTheMenuBarsBottomEdge() {
  Expect(kLeastContentTop == 57);
  WindowStack stack(800, 600);
  const Window *kept = stack.Place(
      kA, "a", 100, 100, PixelRect{.x = 300, .y = 10, .width = 0, .height = 0});
  Expect(kept->content ==
         PixelRect{.x = 300, .y = 57, .width = 100, .height = 100});
  Expect(FrameOf(kept->content).y == 28);
  stack.Place(kB, "b", 100, 100,
              PixelRect{.x = 300, .y = 200, .width = 0, .height = 0});
  stack.MoveBy(kB, 0, -1000);
  Expect(stack.Find(kB)->content.y == 57);
}

// The stack with the window `kA` focused and then a menu shown over it.
WindowStack MenuOverA() {
  WindowStack stack(800, 600);
  stack.Place(kB, "b", 10, 10);
  stack.Place(kA, "a", 10, 10);
  PlaceMenu(stack);
  return stack;
}

// Covers: desktop R26: the window that had keyboard focus when a menu opened
// is the one focus returns to.
void TestAMenuShownKeepsTheFocusedWindowAsTheReturnWindow() {
  const WindowStack stack = MenuOverA();
  Expect(stack.Focused() == kMenu);
  Expect(stack.ReturnWindow() == kA);
}

void TestAFocusWithAMenuShownBecomesTheReturnWindowAndReportsTheOldOne() {
  WindowStack stack = MenuOverA();
  Expect(stack.Focus(kB) == kA);
  Expect(stack.ReturnWindow() == kB);
  Expect(stack.Focused() == kMenu);
  Expect(!stack.Focus(kB).has_value());
  Expect(stack.Focus(std::nullopt) == kB);
  Expect(!stack.ReturnWindow().has_value());
  Expect(stack.Focused() == kMenu);
}

void TestANormalWindowShownWithAMenuShownIsTheReturnWindow() {
  WindowStack stack = MenuOverA();
  stack.Place(kC, "c", 10, 10);
  Expect(stack.ReturnWindow() == kC);
  Expect(stack.Focused() == kMenu);
}

void TestTheMenusRemovalClearsAndReportsTheReturnWindow() {
  WindowStack stack = MenuOverA();
  const auto closed = stack.Remove(kMenu);
  Expect(closed.has_value() && closed->returned == kA);
  Expect(!stack.ReturnWindow().has_value());
  Expect(!stack.MenuShown());
  // Focus goes nowhere by itself: the model gives it back at the event's end.
  Expect(!stack.Focused().has_value());
}

void TestARemovedReturnWindowLeavesTheMenusReportNoWindow() {
  WindowStack stack = MenuOverA();
  Expect(!stack.Remove(kA).has_value());
  Expect(!stack.ReturnWindow().has_value());
  const auto closed = stack.Remove(kMenu);
  Expect(closed.has_value() && !closed->returned.has_value());
}

void TestAMenuShownWithNothingFocusedClosesReportingNoWindow() {
  WindowStack stack(800, 600);
  PlaceMenu(stack);
  Expect(!stack.ReturnWindow().has_value());
  const auto closed = stack.Remove(kMenu);
  Expect(closed.has_value() && !closed->returned.has_value());
}

void TestTheReturnWindowIsClearedWhetherOrNotTheMenuHadTheFocus() {
  WindowStack stack = MenuOverA();
  stack.Place(kC, "c", 10, 10);
  Expect(stack.Focus(std::nullopt) == kC);
  Expect(stack.Focus(kB) == std::nullopt);
  const auto closed = stack.Remove(kMenu);
  Expect(closed.has_value() && closed->returned == kB);
  Expect(!stack.ReturnWindow().has_value());
}

void TestRemovingAWindowThatIsNotAMenuReportsNothing() {
  WindowStack stack = MenuOverA();
  Expect(!stack.Remove(kB).has_value());
  Expect(stack.ReturnWindow() == kA);
  Expect(!stack.Remove(WindowKey{.app = 8, .id = 8}).has_value());
}

// Covers: desktop R26: a menu shown in the sync that removes the shown one
// takes over its return window, with no focus given back between.
void TestAMenuShownBeforeTheShownOneGoesKeepsTheReturnWindow() {
  WindowStack stack = MenuOverA();
  stack.PlaceDesktop(kOtherMenu, WindowKind::kMenu, "",
                     PixelRect{.x = 100, .y = 28, .width = 100, .height = 100});
  Expect(stack.ReturnWindow() == kA);
  Expect(stack.Focused() == kOtherMenu);
  Expect(!stack.Remove(kMenu).has_value());
  Expect(stack.MenuShown());
  Expect(stack.ReturnWindow() == kA);
  Expect(stack.Focused() == kOtherMenu);
}

void TestAMenuShownAfterTheShownOneWentTakesOverTheReportedReturnWindow() {
  WindowStack stack = MenuOverA();
  const auto closed = stack.Remove(kMenu);
  Expect(closed.has_value() && closed->returned == kA);
  stack.PlaceDesktop(kOtherMenu, WindowKind::kMenu, "",
                     PixelRect{.x = 100, .y = 28, .width = 100, .height = 100},
                     closed.value_or(MenuClosed{}).returned);
  Expect(stack.ReturnWindow() == kA);
  Expect(stack.Focused() == kOtherMenu);
  const auto last = stack.Remove(kOtherMenu);
  Expect(last.has_value() && last->returned == kA);
}

// Covers: desktop R54: a title set on a window the stack holds is kept, and
// one set on a window it doesn't hold is refused.
void TestSetTitleKeepsTheTitleOfAWindowItHoldsAndRefusesOneItDoesNot() {
  WindowStack stack(800, 600);
  stack.Place(kA, "old", 100, 80);
  Expect(stack.SetTitle(kA, "new"));
  Expect(stack.Find(kA)->title == "new");
  Expect(!stack.SetTitle(kB, "other"));
  Expect(stack.Find(kB) == nullptr);
  stack.Remove(kA);
  Expect(!stack.SetTitle(kA, "gone"));
}

namespace owned {

using solibre::display::FrameOf;
using solibre::display::FrameOfWindow;
using solibre::display::HasFrame;
using solibre::display::Hit;
using solibre::display::IsDesktopLayer;
using solibre::display::MenuClosed;
using solibre::display::Part;
using solibre::display::PixelRect;
using solibre::display::PointF;
using solibre::display::PopUpPlace;
using solibre::display::TitleBarButtons;
using solibre::display::Window;
using solibre::display::WindowKey;
using solibre::display::WindowKind;
using solibre::display::WindowStack;
using solibre::testing::Expect;

constexpr WindowKey kOwner{.app = 1, .id = 1};
constexpr WindowKey kOther{.app = 1, .id = 2};
constexpr WindowKey kDialog{.app = 1, .id = 3};
constexpr WindowKey kNested{.app = 1, .id = 4};
constexpr WindowKey kOtherApp{.app = 2, .id = 1};
constexpr WindowKey kPanel{.app = 1, .id = 5};
constexpr WindowKey kPanelTwo{.app = 1, .id = 8};
constexpr WindowKey kOtherPanel{.app = 2, .id = 2};
constexpr WindowKey kBar{.app = 9, .id = 1};
constexpr WindowKey kPopUp{.app = 1, .id = 6};
constexpr WindowKey kPopUpTwo{.app = 1, .id = 7};
constexpr WindowKey kPopUpOfAnother{.app = 2, .id = 9};
constexpr WindowKey kMenu{.app = 9, .id = 2};

using Keys = std::vector<WindowKey>;

// The keys from the bottom, hidden windows too.
Keys Order(const WindowStack &stack) {
  Keys keys;
  for (const Window &window : stack.BottomToTop()) {
    keys.push_back(window.key);
  }
  return keys;
}

// The keys from the bottom, drawn and pressable windows only.
// The window a point is over, if one is.
std::optional<WindowKey> WindowAt(const WindowStack &stack, double x,
                                  double y) {
  const std::optional<Hit> hit = stack.At(PointF{.x = x, .y = y});
  return hit ? std::optional<WindowKey>(hit->window) : std::nullopt;
}

Keys Shown(const WindowStack &stack) {
  Keys keys;
  for (const Window &window : stack.Visible()) {
    keys.push_back(window.key);
  }
  return keys;
}

Window *PlaceOwned(WindowStack &stack, const WindowKey &key,
                   const WindowKey &owner, int size = 50) {
  return stack.Place(key, "w", size, size, std::nullopt, WindowKind::kNormal,
                     owner);
}

Window *PlacePanel(WindowStack &stack, const WindowKey &key,
                   std::optional<PixelRect> at = std::nullopt) {
  return stack.Place(key, "p", 50, 50, at, WindowKind::kPanel);
}

// ----- R12: a dialog is directly above its owner

void TestADialogIsDirectlyAboveItsOwnerWhateverIsAboveTheOwner() {
  WindowStack stack(800, 600);
  stack.Place(kOwner, "o", 100, 80);
  stack.Place(kOther, "x", 100, 80);
  Expect(PlaceOwned(stack, kDialog, kOwner) != nullptr);
  // The new dialog's group is the newest, the dialog above its owner.
  Expect(Order(stack) == (Keys{kOther, kOwner, kDialog}));
}

void TestPressingTheOwnerRaisesItsDialogsWithItNewestTopmost() {
  WindowStack stack(800, 600);
  stack.Place(kOwner, "o", 100, 80);
  PlaceOwned(stack, kDialog, kOwner);
  PlaceOwned(stack, kNested, kOwner);
  stack.Place(kOther, "x", 100, 80);
  Expect(Order(stack) == (Keys{kOwner, kDialog, kNested, kOther}));
  stack.Raise(kOwner);
  Expect(Order(stack) == (Keys{kOther, kOwner, kDialog, kNested}));
}

void TestRaisingTheDialogRaisesItsOwnerJustBelowIt() {
  WindowStack stack(800, 600);
  stack.Place(kOwner, "o", 100, 80);
  PlaceOwned(stack, kDialog, kOwner);
  stack.Place(kOther, "x", 100, 80);
  stack.Raise(kDialog);
  Expect(Order(stack) == (Keys{kOther, kOwner, kDialog}));
}

void TestAnOwnerOfAnOwnerKeepsTheWholeChainTogether() {
  WindowStack stack(800, 600);
  stack.Place(kOwner, "o", 100, 80);
  PlaceOwned(stack, kDialog, kOwner);
  PlaceOwned(stack, kNested, kDialog);
  stack.Place(kOther, "x", 100, 80);
  stack.Raise(kNested);
  Expect(Order(stack) == (Keys{kOther, kOwner, kDialog, kNested}));
  stack.Raise(kOther);
  Expect(Order(stack) == (Keys{kOwner, kDialog, kNested, kOther}));
}

void TestClosingTheDialogLeavesItsOwnerWhereItWas() {
  WindowStack stack(800, 600);
  stack.Place(kOwner, "o", 100, 80);
  stack.Place(kOther, "x", 100, 80);
  PlaceOwned(stack, kDialog, kOwner);
  stack.Remove(kDialog);
  Expect(Order(stack) == (Keys{kOther, kOwner}));
}

void TestRemovingAnOwnerLeavesItsDialogInPlaceAsARoot() {
  WindowStack stack(800, 600);
  stack.Place(kOwner, "o", 100, 80);
  PlaceOwned(stack, kDialog, kOwner);
  stack.Place(kOther, "x", 100, 80);
  stack.Remove(kOwner);
  Expect(Order(stack) == (Keys{kDialog, kOther}));
  Expect(!stack.Find(kDialog)->owner.has_value());
  stack.Raise(kDialog);
  Expect(Order(stack) == (Keys{kOther, kDialog}));
}

// An id its app reuses after the owner went is a new window, which owns
// nothing: the removal cleared the dialog's owner.
void TestAnIdReusedAfterItsOwnerWentOwnsNothing() {
  WindowStack stack(800, 600);
  stack.Place(kOwner, "o", 100, 80);
  PlaceOwned(stack, kDialog, kOwner);
  stack.Remove(kOwner);
  stack.Place(kOwner, "again", 100, 80);
  stack.Place(kOther, "x", 100, 80);
  Expect(Order(stack) == (Keys{kDialog, kOwner, kOther}));
  stack.Raise(kOwner);
  Expect(Order(stack) == (Keys{kDialog, kOther, kOwner}));
}

// A stack never loses a window: an owner cycle, which no call makes but a
// caller holding a `Window *` could, is still every window in the order.
void TestAnOwnerCycleLosesNoWindow() {
  WindowStack stack(800, 600);
  stack.Place(kOwner, "o", 100, 80);
  PlaceOwned(stack, kDialog, kOwner);
  stack.Place(kOther, "x", 100, 80);
  stack.Find(kOwner)->owner = kDialog;
  stack.Raise(kOwner);
  Keys order = Order(stack);
  Expect(order.size() == 3);
  std::ranges::sort(order);
  Expect((order == Keys{kOwner, kOther, kDialog}));
  stack.Raise(kOther);
  stack.Remove(kOther);
  Expect(Order(stack).size() == 2);
}

void TestAWindowOwnedByItselfLosesNoWindowEither() {
  WindowStack stack(800, 600);
  stack.Place(kOwner, "o", 100, 80);
  stack.Place(kOther, "x", 100, 80);
  stack.Find(kOwner)->owner = kOwner;
  stack.Raise(kOwner);
  Expect(Order(stack) == (Keys{kOther, kOwner}));
}

void TestAnOwnerIsAnExistingShownNormalWindowOfTheSameApp() {
  WindowStack stack(800, 600);
  stack.Place(kOwner, "o", 100, 80);
  stack.Place(kOtherApp, "y", 100, 80);
  stack.SetFocusedApp(1);
  PlacePanel(stack, kPanel);
  // No such window; another app's window; a panel window.
  Expect(PlaceOwned(stack, kDialog, WindowKey{.app = 1, .id = 99}) == nullptr);
  Expect(PlaceOwned(stack, kDialog, kOtherApp) == nullptr);
  Expect(PlaceOwned(stack, kDialog, kPanel) == nullptr);
  Expect(!stack.CanOwn(kOtherApp, kDialog));
  Expect(!stack.CanOwn(kPanel, kDialog));
  Expect(stack.CanOwn(kOwner, kDialog));
  // A window cannot own itself.
  Expect(!stack.CanOwn(kOwner, kOwner));
  Expect(stack.Find(kDialog) == nullptr);
  Expect(PlaceOwned(stack, kDialog, kOwner) != nullptr);
  // A desktop window is no owner.
  stack.PlaceDesktop(kBar, WindowKind::kBar, "bar",
                     PixelRect{.x = 0, .y = 0, .width = 800, .height = 28});
  Expect(!stack.CanOwn(kBar, kNested));
}

void TestARaiseAndAPlaceNeverChangeTheWindowCount() {
  WindowStack stack(800, 600);
  stack.Place(kOwner, "o", 100, 80);
  PlaceOwned(stack, kDialog, kOwner);
  PlaceOwned(stack, kNested, kDialog);
  stack.SetFocusedApp(1);
  PlacePanel(stack, kPanel);
  stack.Place(kOther, "x", 100, 80);
  for (const WindowKey &key : {kOwner, kNested, kPanel, kOther, kDialog}) {
    stack.Raise(key);
    Expect(Order(stack).size() == 5);
  }
  stack.RaiseAll({kOwner, kOther});
  Expect(Order(stack).size() == 5);
}

void TestAPressOverTheOwnerBelowTheDialogHitsTheOwner() {
  WindowStack stack(800, 600);
  stack.Place(kOwner, "o", 300, 300,
              PixelRect{.x = 100, .y = 100, .width = 0, .height = 0});
  stack.Place(kDialog, "d", 50, 50,
              PixelRect{.x = 120, .y = 120, .width = 0, .height = 0},
              WindowKind::kNormal, kOwner);
  const std::optional<Hit> over_dialog = stack.At(PointF{.x = 130, .y = 130});
  Expect(over_dialog && over_dialog->window == kDialog);
  const std::optional<Hit> over_owner = stack.At(PointF{.x = 300, .y = 300});
  Expect(over_owner && over_owner->window == kOwner);
}

// ----- BottomToTop keeps every window; Visible is what is drawn and pressed

void TestBottomToTopKeepsHiddenWindowsAndVisibleDoesNot() {
  WindowStack stack(800, 600);
  stack.Place(kOwner, "o", 100, 80);
  stack.Place(kOtherApp, "y", 100, 80);
  PlacePanel(stack, kPanel);
  PlacePanel(stack, kOtherPanel);
  stack.SetFocusedApp(1);
  Expect(Order(stack).size() == 4);
  Expect(stack.Find(kOtherPanel)->hidden && !stack.Find(kPanel)->hidden);
  Expect(Shown(stack) == (Keys{kOwner, kOtherApp, kPanel}));
  stack.SetFocusedApp(std::nullopt);
  Expect(Order(stack).size() == 4);
  Expect(std::ranges::distance(stack.Visible()) == 2);
}

// ----- R11: panel windows

void TestAPanelWindowIsAboveEveryNormalWindowOfAnyApp() {
  WindowStack stack(800, 600);
  stack.Place(kOwner, "o", 100, 80);
  stack.SetFocusedApp(1);
  PlacePanel(stack, kPanel);
  stack.Place(kOther, "x", 100, 80);
  stack.Place(kOtherApp, "y", 100, 80);
  Expect(Order(stack) == (Keys{kOwner, kOther, kOtherApp, kPanel}));
  stack.Raise(kOwner);
  Expect(Order(stack) == (Keys{kOther, kOtherApp, kOwner, kPanel}));
}

void TestPanelWindowsOfAnAppThatIsNotFocusedAreHiddenAndComeBackInPlace() {
  WindowStack stack(800, 600);
  stack.Place(kOwner, "o", 100, 80,
              PixelRect{.x = 100, .y = 100, .width = 0, .height = 0});
  stack.Place(kOtherApp, "y", 100, 80,
              PixelRect{.x = 400, .y = 100, .width = 0, .height = 0});
  PlacePanel(stack, kPanel,
             PixelRect{.x = 110, .y = 110, .width = 0, .height = 0});
  PlacePanel(stack, kOtherPanel,
             PixelRect{.x = 410, .y = 110, .width = 0, .height = 0});
  stack.SetFocusedApp(1);
  Expect(!stack.Find(kPanel)->hidden);
  Expect(stack.Find(kOtherPanel)->hidden);
  Expect(WindowAt(stack, 415, 115) == kOtherApp);
  Expect(WindowAt(stack, 115, 115) == kPanel);
  stack.SetFocusedApp(2);
  Expect(stack.Find(kPanel)->hidden && !stack.Find(kOtherPanel)->hidden);
  // The hidden panel window takes no press: the window below it does.
  Expect(WindowAt(stack, 115, 115) == kOwner);
  const PixelRect before = stack.Find(kPanel)->content;
  stack.SetFocusedApp(1);
  Expect(stack.Find(kPanel)->content == before && !stack.Find(kPanel)->hidden);
}

// The focused app is stored, so a panel window placed afterward, or raised,
// takes it into account.
void TestAPanelWindowPlacedForAnAppThatIsNotFocusedIsHidden() {
  WindowStack stack(800, 600);
  stack.Place(kOtherApp, "y", 100, 80);
  stack.SetFocusedApp(2);
  stack.Place(kOwner, "o", 100, 80);
  const Window *panel = PlacePanel(stack, kPanel);
  Expect(panel != nullptr && panel->hidden);
  stack.Raise(kPanel);
  Expect(stack.Find(kPanel)->hidden);
  stack.SetFocusedApp(1);
  Expect(!stack.Find(kPanel)->hidden);
  // With no focused app, every panel window is hidden.
  stack.SetFocusedApp(std::nullopt);
  Expect(stack.Find(kPanel)->hidden);
}

// An app 2 window, an app 1 window, and a panel window of app 1, shown.
void PlaceTwoAppsAndAPanel(WindowStack &stack) {
  stack.Place(kOtherApp, "y", 100, 80);
  stack.Place(kOwner, "o", 100, 80);
  stack.SetFocusedApp(1);
  PlacePanel(stack, kPanel);
}

void TestHidingTheFocusedWindowMovesTheFocusToTheFocusedAppsTopmostWindow() {
  WindowStack stack(800, 600);
  PlaceTwoAppsAndAPanel(stack);
  Expect(stack.Focused() == kPanel);
  stack.SetFocusedApp(2);
  Expect(stack.Find(kPanel)->hidden);
  Expect(stack.Focused() == kOtherApp);
  // With no focused app there is no window to move the focus to.
  stack.SetFocusedApp(1);
  stack.Focus(kPanel);
  stack.SetFocusedApp(std::nullopt);
  Expect(!stack.Focused().has_value());
}

void TestAPanelWindowPlacedHiddenDoesNotKeepTheFocus() {
  WindowStack stack(800, 600);
  stack.Place(kOtherApp, "y", 100, 80);
  stack.Place(kOwner, "o", 100, 80);
  stack.SetFocusedApp(2);
  stack.Focus(kOtherApp);
  PlacePanel(stack, kPanel);
  Expect(stack.Find(kPanel)->hidden);
  Expect(stack.Focused() == kOtherApp);
}

void TestHidingTheReturnWindowMovesItToo() {
  WindowStack stack(800, 600);
  PlaceTwoAppsAndAPanel(stack);
  stack.PlaceDesktop(kMenu, WindowKind::kMenu, "menu",
                     PixelRect{.x = 0, .y = 0, .width = 50, .height = 50});
  Expect(stack.ReturnWindow() == kPanel);
  stack.SetFocusedApp(2);
  Expect(stack.ReturnWindow() == kOtherApp);
  // Closing the menu gives the keyboard back to the window it moved to.
  const auto closed = stack.Remove(kMenu);
  Expect(closed && closed->returned == kOtherApp);
}

void TestARaisedPanelWindowIsAtItsLayersTopAndAPressRaisesIt() {
  WindowStack stack(800, 600);
  stack.Place(kOwner, "o", 100, 80);
  stack.SetFocusedApp(1);
  PlacePanel(stack, kPanel);
  PlacePanel(stack, kPanelTwo);
  Expect(Order(stack) == (Keys{kOwner, kPanel, kPanelTwo}));
  stack.Raise(kPanel);
  Expect(Order(stack) == (Keys{kOwner, kPanelTwo, kPanel}));
  // Raising a normal window moves no panel window.
  stack.Raise(kOwner);
  Expect(Order(stack) == (Keys{kOwner, kPanelTwo, kPanel}));
  stack.Raise(kPanelTwo);
  Expect(Order(stack) == (Keys{kOwner, kPanel, kPanelTwo}));
}

void TestRemovingAWindowAppliesTheFocusedAppToThePanelWindows() {
  WindowStack stack(800, 600);
  stack.Place(kOwner, "o", 100, 80);
  PlacePanel(stack, kPanel);
  Expect(stack.Find(kPanel)->hidden);
  stack.SetFocusedApp(1);
  stack.Remove(kOwner);
  Expect(!stack.Find(kPanel)->hidden && Order(stack) == Keys{kPanel});
}

// ----- R13: the layers

void TestPanelWindowsAreBelowTheBarAndDockAndPopUpsAboveAll() {
  WindowStack stack(800, 600);
  stack.Place(kOwner, "o", 100, 80);
  stack.PlaceDesktop(kBar, WindowKind::kBar, "bar",
                     PixelRect{.x = 0, .y = 0, .width = 800, .height = 28});
  stack.SetFocusedApp(1);
  PlacePanel(stack, kPanel);
  Expect(Order(stack) == (Keys{kOwner, kPanel, kBar}));
  stack.Focus(kOwner);
  Expect(
      stack
          .PlacePopUp(kPopUp, kOwner,
                      PixelRect{.x = 10, .y = 40, .width = 100, .height = 100})
          .outcome == PopUpPlace::kPlaced);
  Expect(Order(stack) == (Keys{kOwner, kPanel, kBar, kPopUp}));
  Expect(stack.MenuShown());
}

// ----- R10: frames and title-bar buttons

void TestOnlyANormalAndAPanelWindowHaveAFrame() {
  Expect(HasFrame(WindowKind::kNormal) && HasFrame(WindowKind::kPanel));
  for (const WindowKind kind : {WindowKind::kBar, WindowKind::kDock,
                                WindowKind::kMenu, WindowKind::kPopUp}) {
    Expect(!HasFrame(kind));
    Expect(IsDesktopLayer(kind));
  }
  Expect(!IsDesktopLayer(WindowKind::kNormal));
  Expect(!IsDesktopLayer(WindowKind::kPanel));
}

void TestAPanelWindowHasAFrameLikeANormalOne() {
  WindowStack stack(800, 600);
  stack.SetFocusedApp(1);
  const Window *panel = PlacePanel(
      stack, kPanel, PixelRect{.x = 100, .y = 100, .width = 0, .height = 0});
  Expect(panel != nullptr &&
         FrameOfWindow(*panel) ==
             FrameOf(PixelRect{.x = 100, .y = 100, .width = 50, .height = 50}));
  const std::optional<Hit> title = stack.At(PointF{.x = 135, .y = 86});
  Expect(title && title->window == kPanel && title->part == Part::kTitleBar);
}

void TestTheTitleBarButtonsAreCloseAloneByDefault() {
  const TitleBarButtons none;
  Expect(none.HasClose() && !none.HasMinimize() && !none.HasZoom());
  const TitleBarButtons all = TitleBarButtons::FromBits(7);
  Expect(all.HasClose() && all.HasMinimize() && all.HasZoom());
  const TitleBarButtons zoom = TitleBarButtons::FromBits(4);
  Expect(!zoom.HasClose() && !zoom.HasMinimize() && zoom.HasZoom());
  // The bits past zoom are not buttons.
  Expect(!TitleBarButtons::FromBits(0xF8).HasClose());
  Expect(TitleBarButtons::FromBits(2).HasMinimize());
}

void TestWithoutTheCloseButtonThePointIsInTheTitleBar() {
  WindowStack stack(800, 600);
  stack.Place(kOwner, "o", 300, 300,
              PixelRect{.x = 100, .y = 100, .width = 0, .height = 0});
  // The close square sits at (106..126, 76..96).
  const std::optional<Hit> with = stack.At(PointF{.x = 116, .y = 86});
  Expect(with && with->part == Part::kCloseButton);
  stack.Find(kOwner)->buttons = TitleBarButtons::FromBits(2);
  const std::optional<Hit> without = stack.At(PointF{.x = 116, .y = 86});
  Expect(without && without->part == Part::kTitleBar);
}

// ----- R26: a pop-up is placed for the focused window only

PopUpPlace PlacePop(WindowStack &stack, const WindowKey &key,
                    const WindowKey &owner,
                    PixelRect place = PixelRect{
                        .x = 10, .y = 40, .width = 100, .height = 100}) {
  return stack.PlacePopUp(key, owner, place).outcome;
}

void TestAPopUpIsOwnedByTheWindowItNamesWhenThatHasTheFocus() {
  WindowStack stack(800, 600);
  stack.Place(kOwner, "o", 100, 80);
  stack.Place(kOther, "x", 100, 80);
  const auto placed = stack.PlacePopUp(
      kPopUp, kOther, PixelRect{.x = 10, .y = 40, .width = 100, .height = 100});
  Expect(placed.outcome == PopUpPlace::kPlaced && placed.window != nullptr);
  Expect(stack.Find(kPopUp)->owner == kOther);
  Expect(stack.MenuShown() && stack.Focused() == kPopUp);
  Expect(stack.ReturnWindow() == kOther);
  const auto closed = stack.Remove(kPopUp);
  Expect(closed && closed->returned == kOther);
  Expect(!stack.MenuShown());
}

void TestAPopUpOfAWindowWithoutTheKeyboardFocusIsClosedAtOnce() {
  WindowStack stack(800, 600);
  stack.Place(kOwner, "o", 100, 80);
  stack.Place(kOther, "x", 100, 80);
  // `kOwner` is shown but is not the focused window.
  Expect(PlacePop(stack, kPopUp, kOwner) == PopUpPlace::kClosed);
  Expect(stack.Find(kPopUp) == nullptr && !stack.MenuShown());
  Expect(stack.Focused() == kOther);
  // A desktop menu holds the focus, so no pop-up is placed.
  stack.PlaceDesktop(kMenu, WindowKind::kMenu, "menu",
                     PixelRect{.x = 0, .y = 0, .width = 50, .height = 50});
  Expect(PlacePop(stack, kPopUp, kOther) == PopUpPlace::kClosed);
}

void TestAPopUpOfAnotherAppsWindowOrOfNoWindowIsAFault() {
  WindowStack stack(800, 600);
  stack.Place(kOwner, "o", 100, 80);
  stack.Place(kOtherApp, "y", 100, 80);
  Expect(PlacePop(stack, kPopUp, kOtherApp) == PopUpPlace::kProtocolError);
  Expect(PlacePop(stack, kPopUp, WindowKey{.app = 1, .id = 99}) ==
         PopUpPlace::kProtocolError);
  stack.SetFocusedApp(1);
  PlacePanel(stack, kPanel);
  Expect(PlacePop(stack, kPopUp, kPanel) == PopUpPlace::kProtocolError);
}

void TestASecondPopUpOfAnAppIsAFaultUntilTheFirstIsClosed() {
  WindowStack stack(800, 600);
  stack.Place(kOwner, "o", 100, 80);
  Expect(PlacePop(stack, kPopUp, kOwner) == PopUpPlace::kPlaced);
  Expect(PlacePop(stack, kPopUpTwo, kOwner) == PopUpPlace::kProtocolError);
  const auto closed = stack.Remove(kPopUp);
  Expect(closed.has_value());
  stack.Focus(closed.value_or(MenuClosed{}).returned);
  Expect(stack.Focused() == kOwner);
  Expect(PlacePop(stack, kPopUpTwo, kOwner) == PopUpPlace::kPlaced);
  // The core removing it, the worker's close then reaching a window that is
  // gone, is nothing: no fault and no focus change.
  const auto closed_again = stack.Remove(kPopUpTwo);
  stack.Focus(closed_again.value_or(MenuClosed{}).returned);
  Expect(!stack.Remove(kPopUpTwo).has_value());
  Expect(stack.Focused() == kOwner);
}

void TestAPopUpOfNoSizeOrTooBigOrOfAWindowThatIsThereIsAFault() {
  WindowStack stack(800, 600);
  stack.Place(kOwner, "o", 100, 80);
  // The screen bounds a pop-up, not a count of items (file-tracking R43).
  constexpr int kScreenWidth = 800;
  constexpr int kScreenHeight = 600;
  Expect(PlacePop(stack, kPopUp, kOwner,
                  PixelRect{.x = 0, .y = 0, .width = 0, .height = 10}) ==
         PopUpPlace::kProtocolError);
  Expect(PlacePop(stack, kPopUp, kOwner,
                  PixelRect{.x = 0, .y = 0, .width = 10, .height = 0}) ==
         PopUpPlace::kProtocolError);
  Expect(PlacePop(
             stack, kPopUp, kOwner,
             PixelRect{
                 .x = 0, .y = 0, .width = 100, .height = kScreenHeight + 1}) ==
         PopUpPlace::kProtocolError);
  Expect(
      PlacePop(stack, kPopUp, kOwner,
               PixelRect{
                   .x = 0, .y = 0, .width = kScreenWidth + 1, .height = 100}) ==
      PopUpPlace::kProtocolError);
  Expect(PlacePop(stack, kOwner, kOwner) == PopUpPlace::kProtocolError);
  Expect(PlacePop(stack, kPopUp, kOwner,
                  PixelRect{.x = 0,
                            .y = 0,
                            .width = kScreenWidth,
                            .height = kScreenHeight}) == PopUpPlace::kPlaced);
  Expect(stack.Find(kPopUp)->content.height == kScreenHeight);
}

void TestAPopUpIsAboveEveryWindowAndTheStackNamesIt() {
  WindowStack stack(800, 600);
  stack.Place(kOwner, "o", 300, 300,
              PixelRect{.x = 100, .y = 100, .width = 0, .height = 0});
  stack.PlaceDesktop(kBar, WindowKind::kBar, "bar",
                     PixelRect{.x = 0, .y = 0, .width = 800, .height = 28});
  Expect(!stack.PopUp().has_value());
  Expect(PlacePop(stack, kPopUp, kOwner,
                  PixelRect{.x = 110, .y = 110, .width = 100, .height = 100}) ==
         PopUpPlace::kPlaced);
  const std::optional<Hit> hit = stack.At(PointF{.x = 120, .y = 120});
  Expect(hit && hit->window == kPopUp && hit->part == Part::kContent);
  Expect(stack.PopUp() == kPopUp);
  stack.Remove(kPopUp);
  Expect(!stack.PopUp().has_value());
  stack.Place(kOtherApp, "y", 100, 80);
  Expect(PlacePop(stack, kPopUpOfAnother, kOtherApp) == PopUpPlace::kPlaced);
  Expect(stack.PopUp() == kPopUpOfAnother);
}

}  // namespace owned

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  solibre::display::testing::CheckEveryPointOverEachKindOfWindow();
  TestSetTitleKeepsTheTitleOfAWindowItHoldsAndRefusesOneItDoesNot();
  TestAWindowWhoseFrameReachesIntoTheBottom68UnitsStartsAgain();
  TestAWindowIsNormalUntilTheDesktopPlacesAnother();
  TestADesktopWindowIsKeptOnTheScreenMovedLeftAndUp();
  TestThreeLayersNormalWindowsThenTheBarAndDockThenMenus();
  TestADesktopWindowHasNoFrameAndAMenuIsAboveTheRest();
  TestADesktopWindowDoesNotTakeTheFocusButAMenuDoes();
  TestARaiseNeverMovesAWindowAboveTheDesktopsOrADesktopWindow();
  TestRaiseAllLiftsTheKeysAboveTheOtherNormalWindowsInTheirOrder();
  TestNoFrameIsPlacedOrMovedAboveTheMenuBarsBottomEdge();
  TestAMenuShownKeepsTheFocusedWindowAsTheReturnWindow();
  TestAFocusWithAMenuShownBecomesTheReturnWindowAndReportsTheOldOne();
  TestANormalWindowShownWithAMenuShownIsTheReturnWindow();
  TestTheMenusRemovalClearsAndReportsTheReturnWindow();
  TestARemovedReturnWindowLeavesTheMenusReportNoWindow();
  TestAMenuShownWithNothingFocusedClosesReportingNoWindow();
  TestTheReturnWindowIsClearedWhetherOrNotTheMenuHadTheFocus();
  TestRemovingAWindowThatIsNotAMenuReportsNothing();
  TestAMenuShownBeforeTheShownOneGoesKeepsTheReturnWindow();
  TestAMenuShownAfterTheShownOneWentTakesOverTheReportedReturnWindow();
  TestTheFirstWindowIsAt40And72AndEachNextOne32RightAndDown();
  TestAWindowWhoseFrameWouldLeaveTheScreenStartsAgainAt40And72();
  TestAWindowGivenItsPlaceKeepsItAndLeavesTheOrderAlone();
  TestAWindowThatIsThereAlreadyIsNotPlacedAgain();
  TestANewWindowIsOnTopAndFocused();
  TestRaisingMovesAWindowToTheTopAndKeepsTheOrderOfTheRest();
  TestFocusReportsWhatItTookTheFocusFromOnlyWhenItChanged();
  TestRemovingTheFocusedWindowLeavesNoneFocused();
  TestAPointIsOverTheContentTheCloseButtonTheTitleBarOrTheBorder();
  TestTheTopmostWindowThePointIsInWins();
  TestAMoveKeeps32UnitsOfTheTitleBarOnTheScreen();
  TestANarrowWindowKeepsItsWholeTitleBarHorizontally();
  TestAWindowHoldsItsLeaseUntilItIsRemoved();
  TestAFrameIsTheContentWithItsTitleBarAndBorder();
  TestAResizableWindowsBandOutsideItsBorderGivesItsEdge();
  TestTheBandWithin12UnitsOfACornerGivesTheCorner();
  TestOnlyAResizableWindowHasABandAndTheFrameIsNotInIt();
  TestABandTakesThePointerAfterWindowsAboveAndBeforeThoseBelow();
  TestResizingFromTheRightEdgeChangesOnlyTheWidth();
  TestResizingFromTheLeftOrTopEdgeMovesTheOppositeEdgeNever();
  TestAResizeKeepsTheMinimumAndTheMostOf4096Units();
  TestAResizeKeepsTheTitleBarOnTheScreen();
  TestAResizeKeepsEachEdgeWithin8192DevicePixels();
  TestAResizeKeepsTheAppsWindowsWithin64MiDevicePixels();
  TestResizingAWindowThatIsNotResizableOrNotThereChangesNothing();
  TestAWindowStartsWithTheSmallestMinimumAndIsNotResizable();
  owned::TestADialogIsDirectlyAboveItsOwnerWhateverIsAboveTheOwner();
  owned::TestPressingTheOwnerRaisesItsDialogsWithItNewestTopmost();
  owned::TestRaisingTheDialogRaisesItsOwnerJustBelowIt();
  owned::TestAnOwnerOfAnOwnerKeepsTheWholeChainTogether();
  owned::TestClosingTheDialogLeavesItsOwnerWhereItWas();
  owned::TestRemovingAnOwnerLeavesItsDialogInPlaceAsARoot();
  owned::TestAnIdReusedAfterItsOwnerWentOwnsNothing();
  owned::TestAnOwnerCycleLosesNoWindow();
  owned::TestAWindowOwnedByItselfLosesNoWindowEither();
  owned::TestAnOwnerIsAnExistingShownNormalWindowOfTheSameApp();
  owned::TestARaiseAndAPlaceNeverChangeTheWindowCount();
  owned::TestAPressOverTheOwnerBelowTheDialogHitsTheOwner();
  owned::TestBottomToTopKeepsHiddenWindowsAndVisibleDoesNot();
  owned::TestAPanelWindowIsAboveEveryNormalWindowOfAnyApp();
  owned::TestPanelWindowsOfAnAppThatIsNotFocusedAreHiddenAndComeBackInPlace();
  owned::TestAPanelWindowPlacedForAnAppThatIsNotFocusedIsHidden();
  owned::TestHidingTheFocusedWindowMovesTheFocusToTheFocusedAppsTopmostWindow();
  owned::TestAPanelWindowPlacedHiddenDoesNotKeepTheFocus();
  owned::TestHidingTheReturnWindowMovesItToo();
  owned::TestARaisedPanelWindowIsAtItsLayersTopAndAPressRaisesIt();
  owned::TestRemovingAWindowAppliesTheFocusedAppToThePanelWindows();
  owned::TestPanelWindowsAreBelowTheBarAndDockAndPopUpsAboveAll();
  owned::TestOnlyANormalAndAPanelWindowHaveAFrame();
  owned::TestAPanelWindowHasAFrameLikeANormalOne();
  owned::TestTheTitleBarButtonsAreCloseAloneByDefault();
  owned::TestWithoutTheCloseButtonThePointIsInTheTitleBar();
  owned::TestAPopUpIsOwnedByTheWindowItNamesWhenThatHasTheFocus();
  owned::TestAPopUpOfAWindowWithoutTheKeyboardFocusIsClosedAtOnce();
  owned::TestAPopUpOfAnotherAppsWindowOrOfNoWindowIsAFault();
  owned::TestASecondPopUpOfAnAppIsAFaultUntilTheFirstIsClosed();
  owned::TestAPopUpOfNoSizeOrTooBigOrOfAWindowThatIsThereIsAFault();
  owned::TestAPopUpIsAboveEveryWindowAndTheStackNamesIt();
  return check_status();
}
