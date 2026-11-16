// Covers: scene-workers R34, R39, R40
//
// The window stack: Placement's order, stacking and focus, the part of a
// window a point is over, a move that keeps the title bar on the screen, and
// the lease a window holds.
#include "core/windows.h"

#include <memory>
#include <optional>
#include <string>

#include "../../../support/check.h"
#include "../../expect.h"
#include "core/pixels.h"
#include "drawing/draw_list.h"
#include "drawing/geometry.h"

// The screen, the boxes and the points are the cases' own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::FrameOf;
using solibre::display::Hit;
using solibre::display::Part;
using solibre::display::PixelLease;
using solibre::display::PixelRect;
using solibre::display::PixelView;
using solibre::display::PointF;
using solibre::display::Window;
using solibre::display::WindowKey;
using solibre::display::WindowStack;
using solibre::display::testing::Expect;

// A lease that says when it is let go.
class CountedLease final : public PixelLease {
 public:
  explicit CountedLease(int *alive) : alive_(alive) { ++*alive_; }
  ~CountedLease() override { --*alive_; }
  [[nodiscard]] PixelView View() const override { return {}; }

  CountedLease(const CountedLease &) = delete;
  CountedLease &operator=(const CountedLease &) = delete;
  CountedLease(CountedLease &&) = delete;
  CountedLease &operator=(CountedLease &&) = delete;

 private:
  int *alive_;
};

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
  WindowStack stack(200, 200);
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
  Expect(stack.Find(kA)->content == PixelRect{-168, 28, 200, 100});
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

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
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
  return check_status();
}
