// Covers: scene-workers R34, R39, R40; toolkit-demo R47, R50
//
// The window stack: Placement's order, stacking and focus, the part of a
// window a point is over, a move that keeps the title bar on the screen, and
// the lease a window holds.
#include "core/windows.h"

#include <cstdint>
#include <memory>
#include <optional>
#include <string>

#include "../../../../../../tests/support/check.h"
#include "../../../../../../tests/support/cxx/expect.h"
#include "../pixel_leases.h"
#include "core/pixels.h"
#include "drawing/draw_list.h"
#include "drawing/geometry.h"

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
  const std::optional<Hit> hit = stack.At(PointF{x, y});
  return hit ? hit->window : WindowKey{};
}

constexpr WindowKey kA{1, 1};
constexpr WindowKey kB{1, 2};
constexpr WindowKey kC{2, 1};

void TestTheFirstWindowIsAt40And72AndEachNextOne32RightAndDown() {
  WindowStack stack(800, 600);
  const Window *first = stack.Place(kA, "a", 100, 80);
  Expect(first != nullptr && first->content == PixelRect{40, 72, 100, 80});
  const Window *second = stack.Place(kB, "b", 50, 50);
  Expect(second != nullptr && second->content == PixelRect{72, 104, 50, 50});
  const Window *third = stack.Place(kC, "c", 60, 60);
  Expect(third != nullptr && third->content == PixelRect{104, 136, 60, 60});
}

void TestAWindowWhoseFrameWouldLeaveTheScreenStartsAgainAt40And72() {
  WindowStack stack(200, 400);
  Expect(stack.Place(kA, "a", 100, 80)->content == PixelRect{40, 72, 100, 80});
  // 72 + 32 + 80 would put the frame's bottom past 200 only when taller.
  Expect(stack.Place(kB, "b", 100, 80)->content == PixelRect{72, 104, 100, 80});
  Expect(stack.Place(kC, "c", 100, 80)->content == PixelRect{40, 72, 100, 80});
}

void TestAWindowGivenItsPlaceKeepsItAndLeavesTheOrderAlone() {
  WindowStack stack(800, 600);
  Expect(stack.Place(kA, "a", 100, 80)->content == PixelRect{40, 72, 100, 80});
  const Window *kept = stack.Place(kB, "b", 30, 30, PixelRect{300, 200, 0, 0});
  Expect(kept != nullptr && kept->content == PixelRect{300, 200, 30, 30});
  Expect(stack.Place(kC, "c", 60, 60)->content == PixelRect{72, 104, 60, 60});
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
  stack.Raise(WindowKey{9, 9});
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
  stack.Place(kA, "a", 200, 100, PixelRect{100, 100, 0, 0});
  return stack;
}

void TestAPointIsOverTheContentTheCloseButtonTheTitleBarOrTheBorder() {
  const WindowStack stack = OneWindow();
  const auto part = [&stack](double x, double y) {
    const std::optional<Hit> hit = stack.At(PointF{x, y});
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
  stack.Place(kA, "a", 200, 100, PixelRect{100, 100, 0, 0});
  stack.Place(kB, "b", 200, 100, PixelRect{150, 120, 0, 0});
  Expect(OwnerAt(stack, 160, 130) == kB);
  Expect(OwnerAt(stack, 110, 110) == kA);
  stack.Raise(kA);
  Expect(OwnerAt(stack, 160, 130) == kA);
}

void TestAMoveKeeps32UnitsOfTheTitleBarOnTheScreen() {
  WindowStack stack(800, 600);
  stack.Place(kA, "a", 200, 100, PixelRect{100, 100, 0, 0});
  stack.MoveBy(kA, 10, -5);
  Expect(stack.Find(kA)->content == PixelRect{110, 95, 200, 100});
  stack.MoveBy(kA, -1000, -1000);
  Expect(stack.Find(kA)->content == PixelRect{-168, 57, 200, 100});
  stack.MoveBy(kA, 5000, 5000);
  Expect(stack.Find(kA)->content == PixelRect{768, 600, 200, 100});
  stack.MoveBy(WindowKey{9, 9}, 1, 1);
}

void TestANarrowWindowKeepsItsWholeTitleBarHorizontally() {
  WindowStack stack(800, 600);
  stack.Place(kA, "a", 20, 20, PixelRect{100, 100, 0, 0});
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
  const PixelRect frame = FrameOf(PixelRect{100, 100, 200, 100});
  Expect(frame == PixelRect{99, 71, 202, 130});
}

// A resizable window at (100, 100), 200 by 100, minimum 64 by 64: its frame is
// (99, 71) to (301, 201), so its resize band is 5 units outside that.
WindowStack ResizableWindow() {
  WindowStack stack(800, 600);
  stack.Place(kA, "a", 200, 100, PixelRect{100, 100, 0, 0})->resizable = true;
  return stack;
}

std::optional<ResizeEdge> EdgeAt(const WindowStack &stack, double x, double y) {
  const std::optional<Hit> hit = stack.At(PointF{x, y});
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
  fixed.Place(kA, "a", 200, 100, PixelRect{100, 100, 0, 0});
  Expect(!fixed.At(PointF{303, 150}).has_value());
  const WindowStack stack = ResizableWindow();
  const std::optional<Hit> border = stack.At(PointF{300.5, 150});
  Expect(border && border->part == Part::kBorder);
  const std::optional<Hit> edge = stack.At(PointF{303, 150});
  Expect(edge && edge->window == kA && edge->part == Part::kResize);
}

// Covers: toolkit-demo R47, Decorations: a window's band takes the pointer
// before a window below it and after a window above it.
void TestABandTakesThePointerAfterWindowsAboveAndBeforeThoseBelow() {
  WindowStack stack(800, 600);
  stack.Place(kB, "b", 200, 100, PixelRect{250, 100, 0, 0});
  stack.Place(kA, "a", 200, 100, PixelRect{100, 100, 0, 0})->resizable = true;
  // A's right band is over B's content, and A is above B.
  Expect(EdgeAt(stack, 303, 150) == ResizeEdge::kRight);
  stack.Raise(kB);
  const std::optional<Hit> over = stack.At(PointF{303, 150});
  Expect(over && over->window == kB && over->part == Part::kContent);
}

void TestResizingFromTheRightEdgeChangesOnlyTheWidth() {
  WindowStack stack = ResizableWindow();
  const PixelRect start = stack.Find(kA)->content;
  const PixelRect grown = stack.Resize(kA, ResizeEdge::kRight, start, 30, 999);
  Expect(grown == PixelRect{100, 100, 230, 100});
  Expect(stack.Find(kA)->content == grown);
  Expect(stack.Resize(kA, ResizeEdge::kBottom, start, 999, -20) ==
         PixelRect{100, 100, 200, 80});
}

void TestResizingFromTheLeftOrTopEdgeMovesTheOppositeEdgeNever() {
  WindowStack stack = ResizableWindow();
  const PixelRect start = stack.Find(kA)->content;
  Expect(stack.Resize(kA, ResizeEdge::kLeft, start, -20, 0) ==
         PixelRect{80, 100, 220, 100});
  Expect(stack.Resize(kA, ResizeEdge::kLeft, start, 30, 0) ==
         PixelRect{130, 100, 170, 100});
  Expect(stack.Resize(kA, ResizeEdge::kTop, start, 0, -30) ==
         PixelRect{100, 70, 200, 130});
  Expect(stack.Resize(kA, ResizeEdge::kTopLeft, start, 10, 10) ==
         PixelRect{110, 110, 190, 90});
  Expect(stack.Resize(kA, ResizeEdge::kBottomRight, start, 10, 10) ==
         PixelRect{100, 100, 210, 110});
  Expect(stack.Resize(kA, ResizeEdge::kTopRight, start, 10, 10) ==
         PixelRect{100, 110, 210, 90});
  Expect(stack.Resize(kA, ResizeEdge::kBottomLeft, start, 10, 10) ==
         PixelRect{110, 100, 190, 110});
}

// Covers: toolkit-demo R47: the size stays between the window's minimum and
// 4,096 units, and the opposite edge stays where it was.
void TestAResizeKeepsTheMinimumAndTheMostOf4096Units() {
  WindowStack stack = ResizableWindow();
  stack.Find(kA)->min_width = 120;
  stack.Find(kA)->min_height = 90;
  const PixelRect start = stack.Find(kA)->content;
  Expect(stack.Resize(kA, ResizeEdge::kRight, start, -500, 0) ==
         PixelRect{100, 100, 120, 100});
  Expect(stack.Resize(kA, ResizeEdge::kLeft, start, 500, 0) ==
         PixelRect{180, 100, 120, 100});
  Expect(stack.Resize(kA, ResizeEdge::kTop, start, 0, 500) ==
         PixelRect{100, 110, 200, 90});
  Expect(stack.Resize(kA, ResizeEdge::kBottomRight, start, 9000, 9000) ==
         PixelRect{100, 100, 4096, 4096});
  Expect(stack.Resize(kA, ResizeEdge::kLeft, start, -9000, 0) ==
         PixelRect{-3796, 100, 4096, 100});
}

// Covers: toolkit-demo R47: at least 32 units of the title bar stay on screen.
void TestAResizeKeepsTheTitleBarOnTheScreen() {
  WindowStack stack = ResizableWindow();
  const PixelRect start = stack.Find(kA)->content;
  // The top edge goes no higher than the frame's top at the menu bar's bottom
  // edge (R40), and the bottom edge stays where it was.
  Expect(stack.Resize(kA, ResizeEdge::kTop, start, 0, -500) ==
         PixelRect{100, 57, 200, 143});
  // A left edge dragged right keeps 32 units of the title bar on the screen,
  // as far as the right edge allows.
  WindowStack right(800, 600);
  right.Place(kA, "a", 200, 100, PixelRect{700, 100, 0, 0})->resizable = true;
  const PixelRect far = right.Find(kA)->content;
  Expect(right.Resize(kA, ResizeEdge::kLeft, far, 1000, 0) ==
         PixelRect{768, 100, 132, 100});
}

// Covers: toolkit-demo R47: a window's device pixels stay within 8,192 along
// an edge.
void TestAResizeKeepsEachEdgeWithin8192DevicePixels() {
  WindowStack stack(800, 600, 3);
  stack.Place(kA, "a", 200, 100, PixelRect{100, 100, 0, 0})->resizable = true;
  const PixelRect start = stack.Find(kA)->content;
  // 2,730 units are 8,190 device pixels; 2,731 are 8,193.
  Expect(stack.Resize(kA, ResizeEdge::kBottomRight, start, 9000, 9000) ==
         PixelRect{100, 100, 2730, 2730});
}

// Covers: toolkit-demo R47: the windows of an app connection together have at
// most 64 Mi device pixels.
void TestAResizeKeepsTheAppsWindowsWithin64MiDevicePixels() {
  WindowStack stack(800, 600);
  stack.Place(kA, "a", 200, 100, PixelRect{100, 100, 0, 0})->resizable = true;
  for (std::uint32_t id = 2; id <= 4; ++id) {
    stack.Place(WindowKey{1, id}, "big", 4096, 4096, PixelRect{0, 100, 0, 0});
  }
  stack.Place(WindowKey{1, 5}, "half", 4096, 2048, PixelRect{0, 100, 0, 0});
  // Another app's windows are not counted.
  stack.Place(kC, "other", 4096, 4096, PixelRect{0, 100, 0, 0});
  const PixelRect start = stack.Find(kA)->content;
  // 64 Mi less 3 x 16 Mi and 8 Mi leaves 8 Mi: 4,096 wide has 2,048 high.
  Expect(stack.Resize(kA, ResizeEdge::kBottomRight, start, 9000, 9000) ==
         PixelRect{100, 100, 4096, 2048});
  Expect(stack.Resize(kA, ResizeEdge::kBottom, start, 0, 9000) ==
         PixelRect{100, 100, 200, 4096});
}

void TestResizingAWindowThatIsNotResizableOrNotThereChangesNothing() {
  WindowStack stack(800, 600);
  stack.Place(kA, "a", 200, 100, PixelRect{100, 100, 0, 0});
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
  Expect(stack.Place(WindowKey{3, 1}, "d", 100, 163)->content ==
         PixelRect{136, 168, 100, 163});
  WindowStack over(800, 400);
  over.Place(kA, "a", 100, 164);
  over.Place(kB, "b", 100, 164);
  over.Place(kC, "c", 100, 164);
  Expect(over.Place(WindowKey{3, 1}, "d", 100, 164)->content ==
         PixelRect{40, 72, 100, 164});
}

constexpr WindowKey kBar{9, 1};
constexpr WindowKey kDock{9, 2};
constexpr WindowKey kMenu{9, 3};
constexpr WindowKey kOtherMenu{9, 4};

void TestAWindowIsNormalUntilTheDesktopPlacesAnother() {
  WindowStack stack(800, 600);
  Expect(stack.Place(kA, "a", 10, 10)->kind == WindowKind::kNormal);
  const Window *bar =
      stack.PlaceDesktop(kBar, WindowKind::kBar, "", PixelRect{0, 0, 800, 28});
  Expect(bar != nullptr && bar->kind == WindowKind::kBar);
  Expect(stack.PlaceDesktop(kBar, WindowKind::kBar, "", PixelRect{}) ==
         nullptr);
  Expect(stack.PlaceDesktop(kA, WindowKind::kDock, "", PixelRect{}) == nullptr);
}

void TestADesktopWindowIsKeptOnTheScreenMovedLeftAndUp() {
  WindowStack stack(800, 600);
  const Window *menu = stack.PlaceDesktop(kMenu, WindowKind::kMenu, "",
                                          PixelRect{780, 500, 100, 200});
  Expect(menu->content == PixelRect{700, 400, 100, 200});
  const Window *dock = stack.PlaceDesktop(kDock, WindowKind::kDock, "",
                                          PixelRect{-30, -5, 300, 68});
  Expect(dock->content == PixelRect{0, 0, 300, 68});
  const Window *tall = stack.PlaceDesktop(kBar, WindowKind::kBar, "",
                                          PixelRect{50, 50, 900, 700});
  Expect(tall->content == PixelRect{0, 0, 900, 700});
}

void TestThreeLayersNormalWindowsThenTheBarAndDockThenMenus() {
  WindowStack stack(800, 600);
  stack.Place(kA, "a", 10, 10);
  stack.PlaceDesktop(kBar, WindowKind::kBar, "", PixelRect{0, 0, 800, 28});
  stack.Place(kB, "b", 10, 10);
  stack.PlaceDesktop(kMenu, WindowKind::kMenu, "", PixelRect{0, 28, 100, 100});
  stack.PlaceDesktop(kDock, WindowKind::kDock, "",
                     PixelRect{100, 532, 200, 68});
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
  stack.Place(kA, "a", 200, 100, PixelRect{100, 100, 0, 0});
  stack.PlaceDesktop(kDock, WindowKind::kDock, "",
                     PixelRect{100, 300, 200, 68});
  Expect(FrameOfWindow(*stack.Find(kDock)) == PixelRect{100, 300, 200, 68});
  Expect(FrameOfWindow(*stack.Find(kA)) ==
         FrameOf(PixelRect{100, 100, 200, 100}));
  // No border, title bar or resize area round it.
  Expect(!stack.At(PointF{99, 310}).has_value());
  Expect(!stack.At(PointF{150, 299}).has_value());
  const std::optional<Hit> top_left = stack.At(PointF{100, 300});
  Expect(top_left.has_value() && top_left->part == Part::kContent);
  const std::optional<Hit> bottom_right = stack.At(PointF{299, 367});
  Expect(bottom_right.has_value() && bottom_right->part == Part::kContent);
  stack.Find(kDock)->resizable = true;
  Expect(!stack.At(PointF{97, 330}).has_value());
  // A normal window under a menu is hidden by it.
  stack.PlaceDesktop(kMenu, WindowKind::kMenu, "", PixelRect{110, 110, 50, 50});
  Expect(OwnerAt(stack, 120, 120) == kMenu);
}

void TestADesktopWindowDoesNotTakeTheFocusButAMenuDoes() {
  WindowStack stack(800, 600);
  stack.Place(kA, "a", 10, 10);
  stack.PlaceDesktop(kBar, WindowKind::kBar, "", PixelRect{0, 0, 800, 28});
  stack.PlaceDesktop(kDock, WindowKind::kDock, "", PixelRect{0, 532, 100, 68});
  Expect(stack.Focused() == kA);
  Expect(!stack.MenuShown());
  stack.PlaceDesktop(kMenu, WindowKind::kMenu, "", PixelRect{0, 28, 100, 100});
  Expect(stack.MenuShown());
  Expect(stack.Focused() == kMenu);
}

void TestARaiseNeverMovesAWindowAboveTheDesktopsOrADesktopWindow() {
  WindowStack stack(800, 600);
  stack.Place(kA, "a", 10, 10);
  stack.Place(kB, "b", 10, 10);
  stack.PlaceDesktop(kBar, WindowKind::kBar, "", PixelRect{0, 0, 800, 28});
  stack.PlaceDesktop(kDock, WindowKind::kDock, "", PixelRect{0, 532, 100, 68});
  stack.Raise(kA);
  Expect(stack.BottomToTop().at(1).key == kA);
  Expect(stack.BottomToTop().at(2).key == kBar);
  stack.Raise(kBar);
  Expect(stack.BottomToTop().at(2).key == kBar);
  Expect(stack.BottomToTop().at(3).key == kDock);
}

void TestRaiseAllLiftsTheKeysAboveTheOtherNormalWindowsInTheirOrder() {
  WindowStack stack(800, 600);
  const WindowKey d{2, 2};
  stack.Place(kA, "a", 10, 10);
  stack.Place(kB, "b", 10, 10);
  stack.Place(kC, "c", 10, 10);
  stack.Place(d, "d", 10, 10);
  stack.PlaceDesktop(kBar, WindowKind::kBar, "", PixelRect{0, 0, 800, 28});
  stack.RaiseAll({kC, kA, kBar, WindowKey{7, 7}});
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
  const Window *kept = stack.Place(kA, "a", 100, 100, PixelRect{300, 10, 0, 0});
  Expect(kept->content == PixelRect{300, 57, 100, 100});
  Expect(FrameOf(kept->content).y == 28);
  stack.Place(kB, "b", 100, 100, PixelRect{300, 200, 0, 0});
  stack.MoveBy(kB, 0, -1000);
  Expect(stack.Find(kB)->content.y == 57);
}

// The stack with the window `kA` focused and then a menu shown over it.
WindowStack MenuOverA() {
  WindowStack stack(800, 600);
  stack.Place(kB, "b", 10, 10);
  stack.Place(kA, "a", 10, 10);
  stack.PlaceDesktop(kMenu, WindowKind::kMenu, "", PixelRect{0, 28, 100, 100});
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
  stack.PlaceDesktop(kMenu, WindowKind::kMenu, "", PixelRect{0, 28, 100, 100});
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
  Expect(!stack.Remove(WindowKey{8, 8}).has_value());
}

// Covers: desktop R26: a menu shown in the sync that removes the shown one
// takes over its return window, with no focus given back between.
void TestAMenuShownBeforeTheShownOneGoesKeepsTheReturnWindow() {
  WindowStack stack = MenuOverA();
  stack.PlaceDesktop(kOtherMenu, WindowKind::kMenu, "",
                     PixelRect{100, 28, 100, 100});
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
                     PixelRect{100, 28, 100, 100},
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

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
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
  return check_status();
}
