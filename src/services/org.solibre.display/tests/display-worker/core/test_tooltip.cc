// Covers: toolkit-showcase R47
//
// The tooltip's rules, apart from the worker's loop: which node under the
// pointer has one, the 500 ms rest before it shows, each way it goes, and
// where its box goes in the window.
#include "core/tooltip.h"

#include <optional>

#include "../../../../../../tests/support/check.h"
#include "../../../../../../tests/support/cxx/expect.h"
#include "core/frame.h"
#include "core/scene_tree.h"
#include "drawing/geometry.h"
#include "protocol/app.h"

// The numbers are the cases' places and times.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::NodeId;
using solibre::display::PixelRect;
using solibre::display::PlaceTooltip;
using solibre::display::RectF;
using solibre::display::ResolvedFrame;
using solibre::display::ResolvedNode;
using solibre::display::Tooltip;
using solibre::display::TooltipUnder;
using solibre::display::protocol::app::NodeKind;
using solibre::testing::Expect;

ResolvedNode Node(NodeId id, PixelRect visible, bool tooltip,
                  bool enabled = true, bool hidden = false) {
  ResolvedNode node;
  node.id = id;
  node.kind = NodeKind::kButton;
  node.visible = visible;
  node.has_tooltip = tooltip;
  node.enabled = enabled;
  node.hidden = hidden;
  return node;
}

// A frame of a box 1 (no tooltip) holding a button 2 at (10, 10) of 50 by 30
// with a tooltip that holds a text 3 with one at (20, 15) of 10 by 10, a
// disabled button 4 with one at (100, 10) of 30 by 30, a hidden one 5 at
// (150, 10) and a button 6 with none at (200, 10).
ResolvedFrame Frame() {
  ResolvedFrame frame;
  frame.has_tooltips = true;
  frame.nodes = {
      Node(1, {.x = 0, .y = 0, .width = 300, .height = 100}, false),
      Node(2, {.x = 10, .y = 10, .width = 50, .height = 30}, true),
      Node(3, {.x = 20, .y = 15, .width = 10, .height = 10}, true),
      Node(4, {.x = 100, .y = 10, .width = 30, .height = 30}, true, false),
      Node(5, {.x = 150, .y = 10, .width = 30, .height = 30}, true, true, true),
      Node(6, {.x = 200, .y = 10, .width = 30, .height = 30}, false)};
  return frame;
}

// Covers: toolkit-showcase R47: the node that has a tooltip is the innermost
// under the pointer, and a node with none under it gives nothing.
void TestTheInnermostNodeWithATooltipUnderThePointerIsTheOne() {
  const ResolvedFrame frame = Frame();
  Expect(TooltipUnder(frame, 12, 12) == 2U);
  Expect(TooltipUnder(frame, 25, 20) == 3U);
  Expect(TooltipUnder(frame, 220, 20) == std::nullopt);
  Expect(TooltipUnder(frame, 5, 5) == std::nullopt);
  Expect(TooltipUnder(frame, 60, 20) == std::nullopt);
}

// Covers: toolkit-showcase R47: a disabled node shows its tooltip too, and a
// hidden one never does.
void TestADisabledNodeHasItsTooltipAndAHiddenOneDoesNot() {
  const ResolvedFrame frame = Frame();
  Expect(TooltipUnder(frame, 110, 20) == 4U);
  Expect(TooltipUnder(frame, 160, 20) == std::nullopt);
}

// Covers: toolkit-showcase R47: a frame that says no node has a tooltip is not
// scanned.
void TestAFrameWithNoTooltipIsNotScanned() {
  ResolvedFrame frame = Frame();
  frame.has_tooltips = false;
  Expect(TooltipUnder(frame, 12, 12) == std::nullopt);
}

// Covers: toolkit-showcase R47: the tooltip shows once the pointer has rested
// 500 ms on the node, and not before.
void TestTheTooltipShowsAfterFiveHundredMilliseconds() {
  Tooltip tooltip;
  tooltip.Over(2, 1000);
  Expect(tooltip.Deadline() == 1500);
  Expect(!tooltip.Shown());
  Expect(!tooltip.Tick(1499));
  Expect(!tooltip.Shown());
  Expect(tooltip.Tick(1500));
  Expect(tooltip.Shown() == 2U);
  Expect(!tooltip.Deadline());
  Expect(!tooltip.Tick(1600));
}

// Covers: toolkit-showcase R47: the pointer staying on the node goes on with
// the rest it began, and the tooltip goes when the pointer leaves.
void TestTheTooltipGoesWhenThePointerLeavesTheNode() {
  Tooltip tooltip;
  tooltip.Over(2, 0);
  tooltip.Over(2, 300);
  Expect(tooltip.Deadline() == 500);
  (void)tooltip.Tick(500);
  tooltip.Over(2, 600);
  Expect(tooltip.Shown() == 2U);
  tooltip.Over(std::nullopt, 700);
  Expect(!tooltip.Shown());
  Expect(!tooltip.Deadline());
}

// Covers: toolkit-showcase R47: the pointer leaving before the rest ends shows
// nothing.
void TestLeavingBeforeTheRestEndsShowsNothing() {
  Tooltip tooltip;
  tooltip.Over(2, 0);
  tooltip.Over(std::nullopt, 400);
  Expect(!tooltip.Deadline());
  Expect(!tooltip.Tick(900));
  Expect(!tooltip.Shown());
}

// Covers: toolkit-showcase R47: a press or a key hides it, and it stays hidden
// while the pointer stays on the node, shown again after the pointer has gone
// and come back and rested.
void TestAPressOrAKeyHidesItUntilThePointerHasLeftAndComeBack() {
  Tooltip tooltip;
  tooltip.Over(2, 0);
  (void)tooltip.Tick(500);
  tooltip.Dismiss();
  Expect(!tooltip.Shown());
  tooltip.Over(2, 600);
  Expect(!tooltip.Shown() && !tooltip.Deadline());
  Expect(!tooltip.Tick(2000));
  tooltip.Over(std::nullopt, 2100);
  tooltip.Over(2, 2200);
  Expect(tooltip.Deadline() == 2700);
  Expect(tooltip.Tick(2700));
}

// Covers: toolkit-showcase R47: a press before the rest ends shows nothing.
void TestAPressBeforeTheRestEndsShowsNothing() {
  Tooltip tooltip;
  tooltip.Over(2, 0);
  tooltip.Dismiss();
  Expect(!tooltip.Deadline());
  Expect(!tooltip.Tick(600));
}

// Covers: toolkit-showcase R47: moving to another node with a tooltip while
// one shows shows the new one at once.
void TestMovingToAnotherNodeWhileOneShowsShowsTheNewOneAtOnce() {
  Tooltip tooltip;
  tooltip.Over(2, 0);
  (void)tooltip.Tick(500);
  tooltip.Over(4, 800);
  Expect(tooltip.Shown() == 4U);
  Expect(!tooltip.Deadline());
}

// Covers: toolkit-showcase R47: after a tooltip goes by a press, the hidden
// mark is of that node alone: another node's tooltip comes after its own rest,
// and the first's again after a rest once the pointer is back.
void TestTheHiddenMarkIsClearedWhenTheHoveredNodeChanges() {
  Tooltip tooltip;
  tooltip.Over(2, 0);
  (void)tooltip.Tick(500);
  tooltip.Dismiss();
  tooltip.Over(4, 600);
  Expect(!tooltip.Shown());
  Expect(tooltip.Deadline() == 1100);
  tooltip.Over(2, 700);
  Expect(tooltip.Deadline() == 1200);
  Expect(tooltip.Tick(1200));
  Expect(tooltip.Shown() == 2U);
}

// Covers: toolkit-showcase R47: below the node, 4 units under it, its leading
// edge at the node's.
void TestTheTooltipGoesBelowTheNodeFourUnitsUnderItAtItsLeadingEdge() {
  const RectF box = PlaceTooltip({.width = 200, .height = 100},
                                 {.x = 10, .y = 10, .width = 50, .height = 30},
                                 std::nullopt, {.width = 80, .height = 24});
  Expect(box.x == 10 && box.y == 44);
  Expect(box.width == 80 && box.height == 24);
}

// Covers: toolkit-showcase R47: moved left to stay inside the window.
void TestTheTooltipIsMovedLeftToStayInsideTheWindow() {
  const RectF box = PlaceTooltip({.width = 200, .height = 100},
                                 {.x = 150, .y = 10, .width = 40, .height = 20},
                                 std::nullopt, {.width = 80, .height = 24});
  Expect(box.x == 120 && box.y == 34);
  const RectF wide =
      PlaceTooltip({.width = 200, .height = 100},
                   {.x = 150, .y = 10, .width = 40, .height = 20}, std::nullopt,
                   {.width = 300, .height = 24});
  Expect(wide.x == 0 && wide.width == 200);
}

// Covers: toolkit-showcase R47: above the node when there is no room below.
void TestTheTooltipGoesAboveTheNodeWhenThereIsNoRoomBelow() {
  const RectF box = PlaceTooltip({.width = 200, .height = 100},
                                 {.x = 10, .y = 70, .width = 50, .height = 24},
                                 std::nullopt, {.width = 80, .height = 24});
  Expect(box.x == 10 && box.y == 42);
  const RectF room = PlaceTooltip({.width = 200, .height = 100},
                                  {.x = 10, .y = 50, .width = 50, .height = 20},
                                  std::nullopt, {.width = 80, .height = 24});
  Expect(room.y == 74);
}

// Covers: toolkit-showcase R47: with no room above either, it is held inside
// the window at the top.
void TestTheTooltipIsHeldInsideTheWindowWhenThereIsNoRoomEitherSide() {
  const RectF box = PlaceTooltip({.width = 200, .height = 40},
                                 {.x = 10, .y = 4, .width = 50, .height = 30},
                                 std::nullopt, {.width = 80, .height = 24});
  Expect(box.y == 0);
}

// Covers: toolkit-showcase R47: beside a node, its leading edge 4 units after
// the other's trailing edge and centered on the node's height.
void TestTheTooltipGoesBesideWithItsLeadingEdgeFourUnitsAfterTheStrip() {
  const RectF box =
      PlaceTooltip({.width = 200, .height = 100},
                   {.x = 4, .y = 30, .width = 40, .height = 20},
                   RectF{.x = 0, .y = 0, .width = 48, .height = 100},
                   {.width = 80, .height = 24});
  Expect(box.x == 52 && box.y == 28);
}

// Covers: toolkit-showcase R47: beside is kept inside the window, with the
// base's clamp to 0.
void TestTheBesideTooltipIsKeptInsideTheWindow() {
  const RectF top =
      PlaceTooltip({.width = 200, .height = 100},
                   {.x = 4, .y = 0, .width = 40, .height = 10},
                   RectF{.x = 0, .y = 0, .width = 48, .height = 100},
                   {.width = 80, .height = 24});
  Expect(top.y == 0);
  const RectF bottom =
      PlaceTooltip({.width = 200, .height = 100},
                   {.x = 4, .y = 90, .width = 40, .height = 10},
                   RectF{.x = 0, .y = 0, .width = 48, .height = 100},
                   {.width = 80, .height = 24});
  Expect(bottom.y == 76);
  const RectF right =
      PlaceTooltip({.width = 100, .height = 100},
                   {.x = 4, .y = 30, .width = 40, .height = 20},
                   RectF{.x = 0, .y = 0, .width = 48, .height = 100},
                   {.width = 80, .height = 24});
  Expect(right.x == 20);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestTheInnermostNodeWithATooltipUnderThePointerIsTheOne();
  TestADisabledNodeHasItsTooltipAndAHiddenOneDoesNot();
  TestAFrameWithNoTooltipIsNotScanned();
  TestTheTooltipShowsAfterFiveHundredMilliseconds();
  TestTheTooltipGoesWhenThePointerLeavesTheNode();
  TestLeavingBeforeTheRestEndsShowsNothing();
  TestAPressOrAKeyHidesItUntilThePointerHasLeftAndComeBack();
  TestAPressBeforeTheRestEndsShowsNothing();
  TestMovingToAnotherNodeWhileOneShowsShowsTheNewOneAtOnce();
  TestTheHiddenMarkIsClearedWhenTheHoveredNodeChanges();
  TestTheTooltipGoesBelowTheNodeFourUnitsUnderItAtItsLeadingEdge();
  TestTheTooltipIsMovedLeftToStayInsideTheWindow();
  TestTheTooltipGoesAboveTheNodeWhenThereIsNoRoomBelow();
  TestTheTooltipIsHeldInsideTheWindowWhenThereIsNoRoomEitherSide();
  TestTheTooltipGoesBesideWithItsLeadingEdgeFourUnitsAfterTheStrip();
  TestTheBesideTooltipIsKeptInsideTheWindow();
  return check_status();
}
