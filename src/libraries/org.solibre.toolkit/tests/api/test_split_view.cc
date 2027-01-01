// Covers: toolkit-showcase R9, R10
//
// The split view through the public API, against the fake worker: the divider
// it sends beside the sidebar pane, the pane's width and limits and each
// refusal, the width the worker reports after a drag, the collapsed pane, and
// what the stack sidebar reaches through the view's access: the content bar,
// the divider's enabled state, the overlay and the watchers, each apart from
// the app's handlers.
// jscpd:ignore-start (each file names the headers it uses, as the include check
// asks)
#include <algorithm>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../fake_platform.h"
#include "api/split_view_access.h"
#include "harness.h"
#include "in_turns.h"
#include "protocol/app.h"
#include "solibre/toolkit/button.h"
#include "solibre/toolkit/column.h"
#include "solibre/toolkit/error.h"
#include "solibre/toolkit/label.h"
#include "solibre/toolkit/split_view.h"
#include "solibre/toolkit/types.h"
// jscpd:ignore-end

// The numbers are widths and limits, in units.
// jscpd:ignore-start (each file names the symbols it uses)
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace app = solibre::display::protocol::app;
using solibre::testing::Expect;
using solibre::toolkit::Button;
using solibre::toolkit::Column;
using solibre::toolkit::Environment;
using solibre::toolkit::Error;
using solibre::toolkit::Label;
using solibre::toolkit::SplitView;
using solibre::toolkit::detail::SplitViewAccess;
using solibre::toolkit::testing::ContentOf;
using solibre::toolkit::testing::EnvironmentWithTheme;
using solibre::toolkit::testing::Harness;
using solibre::toolkit::testing::InTurns;
using solibre::toolkit::testing::Is;
using solibre::toolkit::testing::LastFor;
using solibre::toolkit::testing::Messages;
using solibre::toolkit::testing::SentOf;
// jscpd:ignore-end

// The node ids: the view is node 1, its row 2, the sidebar pane 3 and the
// divider 4.
constexpr std::uint32_t kView = 1;
constexpr std::uint32_t kDivider = 4;
// The scrim of the overlay layer, the view's one button, last of its nodes.
constexpr std::uint32_t kScrim = 11;

// The divider the view sent last.
app::SetDivider TheDivider(Harness &harness) {
  const auto dividers = SentOf<app::SetDivider>(harness.Platform());
  Expect(!dividers.empty());
  return dividers.empty() ? app::SetDivider{} : dividers.back();
}

// The worker's event of the divider, node `node`, at `x` units across from
// where its left edge was at the press.
app::BoxPointer OnDivider(app::BoxPointerKind kind, std::int32_t x,
                          std::uint32_t node = kDivider) {
  return {.window = 1,
          .node = node,
          .kind = kind,
          .button = app::BoxButton::kLeft,
          .x = x * 256};
}

// The press at 2 across, then a drag `right` units from it.
app::BoxPointer Press() { return OnDivider(app::BoxPointerKind::kPress, 2); }
app::BoxPointer DragBy(std::int32_t right) {
  return OnDivider(app::BoxPointerKind::kDrag, 2 + right);
}
app::BoxPointer ReleaseBy(std::int32_t right) {
  return OnDivider(app::BoxPointerKind::kRelease, 2 + right);
}

// The width of the sidebar pane as the worker was last sent it.
std::int32_t PaneWidth(Harness &harness) {
  return LastFor<app::SetBox>(harness.Platform(), TheDivider(harness).pane)
      .item.width;
}

// Covers: controls-state-in-app-part-1 R14, R15
void TestAPressAndADragResizeThePaneAndTheReleaseMovesItOnceMore() {
  Harness harness;
  const auto &split = ContentOf<SplitView>(harness);

  Expect(harness.Run({Messages(Press()), Messages(DragBy(50))}) == 1);

  Expect(split.SidebarWidth() == 250);
  Expect(TheDivider(harness).width == 250 && PaneWidth(harness) == 250);

  Harness released;
  const auto &other = ContentOf<SplitView>(released);
  Expect(released.Run({Messages(Press()), Messages(DragBy(50)),
                       Messages(ReleaseBy(70)), Messages(DragBy(90))}) == 1);

  Expect(other.SidebarWidth() == 270);
  Expect(TheDivider(released).width == 270 && PaneWidth(released) == 270);
}

// Covers: controls-state-in-app-part-1 R16
void TestEachChangeOfADragRunsTheWatcherThenTheHandlerOnce() {
  Harness harness;
  auto &split = ContentOf<SplitView>(harness);
  std::vector<int> heard;
  SplitViewAccess::WatchSidebarWidth(split, [&split, &heard](int width) {
    Expect(split.SidebarWidth() == width);
    heard.push_back(width);
  });
  split.OnSidebarWidth([&heard](int width) { heard.push_back(-width); });

  // Held at 320 by the limit, the third move changes nothing.
  Expect(harness.Run({Messages(Press()), Messages(DragBy(0)),
                      Messages(DragBy(50)), Messages(DragBy(500)),
                      Messages(DragBy(600)), Messages(ReleaseBy(500))}) == 1);

  Expect(heard == std::vector<int>{250, -250, 320, -320});
}

// A view pressed and dragged 50 right, then changed by `change` in a turn of
// its own, then moved 70 right: the width it is left with.
int WidthAfterAChangeInADrag(const std::function<void(SplitView &)> &change) {
  Harness harness;
  auto &split = ContentOf<SplitView>(harness);

  InTurns(harness, {[] {}, [&] { change(split); }},
          {Messages(Press(), DragBy(50)), Messages(DragBy(70), ReleaseBy(70))});

  return split.SidebarWidth();
}

// Covers: controls-state-in-app-part-1 R15: each is undone in the same turn,
// so the divider still hears the later moves.
void TestAViewThatCannotBeDraggedForAMomentEndsTheDrag() {
  Expect(WidthAfterAChangeInADrag([](SplitView &split) {
           Expect(split.SetCollapsed(true).has_value());
           Expect(split.SetCollapsed(false).has_value());
         }) == 250);
  Expect(WidthAfterAChangeInADrag([](SplitView &split) {
           SplitViewAccess::FixPaneWidth(split, 48);
           SplitViewAccess::FixPaneWidth(split, std::nullopt);
         }) == 250);
  Expect(WidthAfterAChangeInADrag([](SplitView &split) {
           SplitViewAccess::SetDividerEnabled(split, false);
           SplitViewAccess::SetDividerEnabled(split, true);
         }) == 250);
}

// Covers: controls-state-in-app-part-1 R14: with a minimum of 0, a drag to 0
// hides the pane and goes on, and limits set then end it (the spec's A5).
void TestADragToNothingGoesOnUntilTheLimitsAreSetThen() {
  Harness harness;
  auto &split = ContentOf<SplitView>(harness);
  Expect(split.SetSidebarLimits(0, 320).has_value());
  std::vector<int> heard;
  split.OnSidebarWidth([&heard](int width) { heard.push_back(width); });

  Expect(harness.Run({Messages(Press()), Messages(DragBy(-200)),
                      Messages(DragBy(-50))}) == 1);

  Expect(heard == std::vector<int>{0, 150});

  Harness limited;
  auto &limited_split = ContentOf<SplitView>(limited);
  Expect(limited_split.SetSidebarLimits(0, 320).has_value());

  InTurns(
      limited,
      {[] {},
       [&limited_split] {
         Expect(limited_split.SetSidebarLimits(0, 320).has_value());
       }},
      {Messages(Press(), DragBy(-200)), Messages(DragBy(-50), ReleaseBy(-50))});

  Expect(limited_split.SidebarWidth() == 0);
}

// Covers: controls-state-in-app-part-1 R15
void TestACancelKeepsTheWidthAndEndsTheDrag() {
  Harness harness;
  const auto &split = ContentOf<SplitView>(harness);

  Expect(harness.Run({Messages(Press()), Messages(DragBy(50)),
                      Messages(OnDivider(app::BoxPointerKind::kCancel, 2 + 90)),
                      Messages(DragBy(100))}) == 1);

  Expect(split.SidebarWidth() == 250);
}

// A split view added to `column`, which, as the window's content, is node 1:
// the view is then node 2 and its divider 5.
SplitView &AddedTo(Column &column) {
  auto added = column.Add(std::make_unique<SplitView>());
  Expect(added.has_value());
  return added->get();
}

// Covers: controls-state-in-app-part-1 R15
void TestAViewTakenOutOfItsWindowInADragAndPutBackHasNoDrag() {
  Harness harness;
  auto &column = ContentOf<Column>(harness);
  SplitView &split = AddedTo(column);
  app::BoxPointer press = Press();
  app::BoxPointer drag = DragBy(50);
  app::BoxPointer later = DragBy(70);
  press.node = drag.node = later.node = 5;

  InTurns(harness,
          {[] {},
           [&] {
             auto removed = column.Remove(split);
             Expect(removed.has_value() &&
                    column.Add(std::move(*removed)).has_value());
           }},
          {Messages(press, drag), Messages(later)});

  Expect(split.SidebarWidth() == 250);
}

// Covers: controls-state-in-app-part-1 R14: the divider takes presses, so a
// split view is under no button.
void TestASplitViewAddedToABoxUnderAButtonIsRefused() {
  Harness harness;
  auto &button = ContentOf<Button>(harness, std::string("Tile"));
  auto content = button.SetContent(std::make_unique<Column>());
  Expect(content.has_value());
  auto &column = static_cast<Column &>(content->get());

  Expect(Is(column.Add(std::make_unique<SplitView>()),
            Error::kControlUnderButton));

  Expect(harness.Run() == 1);
}

// Covers: controls-state-in-app-part-1 R15: the drag ends with the worker, and
// the new worker is sent the width dragged to.
void TestAReplacedWorkerEndsTheDragAndIsSentTheWidth() {
  Harness harness;
  const auto &split = ContentOf<SplitView>(harness);

  Expect(harness.Run({Messages(Press()), Messages(DragBy(50)),
                      Messages(app::Session{2}), Messages(DragBy(100))}) == 1);

  Expect(split.SidebarWidth() == 250);
  Expect(TheDivider(harness).width == 250 && PaneWidth(harness) == 250);
}

// Covers: controls-state-in-app-part-1 R14: the app's width and limits apply
// at once, and the next move sets the width from the press again.
void TestTheAppsWidthAndLimitsInADragHoldUntilTheNextMove() {
  Harness harness;
  auto &split = ContentOf<SplitView>(harness);
  std::vector<int> seen;

  InTurns(harness,
          {[] {},
           [&] {
             Expect(split.SetSidebarWidth(180).has_value());
             seen.push_back(split.SidebarWidth());
           },
           [&] {
             seen.push_back(split.SidebarWidth());
             Expect(split.SetSidebarLimits(160, 230).has_value());
             seen.push_back(split.SidebarWidth());
           }},
          {Messages(Press(), DragBy(50)), Messages(DragBy(60)),
           Messages(DragBy(70))});

  Expect(seen == std::vector<int>{180, 260, 230});
  Expect(split.SidebarWidth() == 230);
}

// Covers: controls-state-in-app-part-1 R7
void TestAPressOnADividerThatCannotBeDraggedStartsNoDrag() {
  Harness harness;
  auto &split = ContentOf<SplitView>(harness);

  InTurns(harness,
          {[&] { SplitViewAccess::SetDividerEnabled(split, false); },
           [&] { SplitViewAccess::SetDividerEnabled(split, true); },
           [&] { Expect(split.SetCollapsed(true).has_value()); },
           [&] { Expect(split.SetCollapsed(false).has_value()); }},
          {Messages(Press()), Messages(DragBy(50)), Messages(Press()),
           Messages(DragBy(50))});

  Expect(split.SidebarWidth() == 200);
}

// Covers: controls-state-in-app-part-1 R16: on a release too, nothing of the
// view is read once a handler may have destroyed it.
void TestAHandlerMayDestroyTheViewOnADragAndOnARelease() {
  for (const app::BoxPointer &move : {DragBy(50), ReleaseBy(50)}) {
    Harness harness;
    auto &column = ContentOf<Column>(harness);
    SplitView &split = AddedTo(column);
    int calls = 0;
    SplitViewAccess::WatchSidebarWidth(split, [&](int) {
      ++calls;
      Expect(column.Remove(split).has_value());
    });
    split.OnSidebarWidth([&calls](int) { ++calls; });
    app::BoxPointer press = Press();
    app::BoxPointer moved = move;
    press.node = moved.node = 5;

    Expect(harness.Run({Messages(press), Messages(moved)}) == 1);

    Expect(calls == 2);
  }
}

// Covers: controls-state-in-app-part-1 R14: a drag is never refused for want
// of room in the turn's changes.
void TestADragStillResizesThePaneInAFullTurn() {
  Harness harness;
  const auto &split = ContentOf<SplitView>(harness);
  harness.App().OnEnvironment([&harness](const Environment &) {
    while (harness.App().OpenDocument("/home/user/a.txt").has_value()) {
    }
  });

  Expect(harness.Run({Messages(EnvironmentWithTheme(), Press(), DragBy(50))}) ==
         1);

  Expect(split.SidebarWidth() == 250);
}

// The parent of the label with `text`.
std::uint32_t ParentOfLabel(Harness &harness, const std::string &text) {
  for (const auto &set : SentOf<app::SetText>(harness.Platform())) {
    if (set.text == text) {
      for (const auto &add : SentOf<app::NodeAdd>(harness.Platform())) {
        if (add.node == set.node) {
          return add.parent;
        }
      }
    }
  }
  Expect(false);
  return 0;
}

void TestTheDividerNamesThePaneThatHoldsTheSidebarAtItsDefaultWidth() {
  Harness harness;
  auto &split = ContentOf<SplitView>(harness);
  Expect(split.SetSidebar(std::make_unique<Label>("Side")).has_value());
  Expect(split.SetContent(std::make_unique<Label>("Main")).has_value());

  Expect(harness.Run() == 1);

  const auto divider = TheDivider(harness);
  Expect(divider.width == 200 && divider.min == 160 && divider.max == 320);
  Expect(divider.item.enabled);
  Expect(divider.pane != 0 && divider.pane == ParentOfLabel(harness, "Side"));
  Expect(divider.pane != ParentOfLabel(harness, "Main"));
  Expect(split.SidebarWidth() == 200);
}

void TestASidebarWidthWithinTheLimitsIsSentAndOneOutsideIsRefused() {
  Harness harness;
  auto &split = ContentOf<SplitView>(harness);

  Expect(split.SetSidebarWidth(250).has_value());
  Expect(Is(split.SetSidebarWidth(321), Error::kOutOfRange));
  Expect(Is(split.SetSidebarWidth(159), Error::kOutOfRange));
  Expect(harness.Run() == 1);

  Expect(split.SidebarWidth() == 250);
  Expect(TheDivider(harness).width == 250);
}

void TestLimitsAreSentAndMoveTheWidthIntoThem() {
  Harness harness;
  auto &split = ContentOf<SplitView>(harness);

  Expect(split.SetSidebarLimits(250, 320).has_value());
  Expect(split.SidebarWidth() == 250);
  Expect(split.SetSidebarLimits(100, 150).has_value());
  Expect(split.SidebarWidth() == 150);
  Expect(harness.Run() == 1);

  const auto divider = TheDivider(harness);
  Expect(divider.min == 100 && divider.max == 150 && divider.width == 150);
}

void TestLimitsOutOfRangeOrTheWrongWayRoundAreRefusedAndChangeNothing() {
  Harness harness;
  auto &split = ContentOf<SplitView>(harness);

  Expect(Is(split.SetSidebarLimits(300, 200), Error::kOutOfRange));
  Expect(Is(split.SetSidebarLimits(-1, 200), Error::kOutOfRange));
  Expect(Is(split.SetSidebarLimits(0, 4097), Error::kOutOfRange));
  Expect(split.SetSidebarLimits(0, 4096).has_value());
  Expect(harness.Run() == 1);

  const auto divider = TheDivider(harness);
  Expect(divider.min == 0 && divider.max == 4096 && divider.width == 200);
}

// Covers: controls-state-in-app-part-1 R16: a width the handler sets during a
// drag is the one drawn.
void TestAWidthTheHandlerSetsDuringADragIsTheOneSent() {
  Harness harness;
  auto &split = ContentOf<SplitView>(harness);
  split.OnSidebarWidth([&split](int width) {
    Expect(split.SetSidebarWidth(width + 10).has_value());
  });

  Expect(harness.Run({Messages(Press()), Messages(DragBy(40))}) == 1);

  Expect(split.SidebarWidth() == 250);
  Expect(TheDivider(harness).width == 250 && PaneWidth(harness) == 250);
}

void TestACollapsedPaneTakesNoWidthAndItsDividerCannotBeDragged() {
  Harness harness;
  auto &split = ContentOf<SplitView>(harness);

  Expect(split.SetCollapsed(true).has_value());
  Expect(harness.Run() == 1);

  const auto divider = TheDivider(harness);
  Expect(divider.width == 0 && divider.min == 0 && divider.max == 0);
  Expect(!divider.item.enabled && divider.item.width == 0);
  const auto pane = LastFor<app::SetBox>(harness.Platform(), divider.pane);
  Expect(pane.hidden && pane.item.width == 0);
  Expect(split.SidebarWidth() == 200);
}

void TestExpandingThePaneRestoresItsLastWidth() {
  Harness harness;
  auto &split = ContentOf<SplitView>(harness);

  Expect(split.SetCollapsed(true).has_value());
  Expect(split.SetSidebarWidth(250).has_value());
  Expect(split.SetCollapsed(false).has_value());
  Expect(harness.Run() == 1);

  const auto divider = TheDivider(harness);
  Expect(divider.width == 250 && divider.min == 160 && divider.max == 320);
  Expect(divider.item.enabled && divider.item.width == 1);
  const auto pane = LastFor<app::SetBox>(harness.Platform(), divider.pane);
  Expect(!pane.hidden && pane.item.width == 250);
}

void TestTheViewAsksTheWorkerForItsSize() {
  Harness harness;
  [[maybe_unused]] const auto &split = ContentOf<SplitView>(harness);

  Expect(harness.Run() == 1);

  Expect(LastFor<app::SetBox>(harness.Platform(), kView).report_size);
}

void TestTheWidthTheWorkerReportsReachesTheWidthWatcher() {
  Harness harness;
  auto &split = ContentOf<SplitView>(harness);
  std::vector<int> heard;
  SplitViewAccess::WatchWidth(split,
                              [&heard](int width) { heard.push_back(width); });

  Expect(harness.Run({Messages(app::BoxSized{
             .window = 1, .node = kView, .width = 700, .height = 500})}) == 1);

  Expect(heard == std::vector<int>{700});
}

void TestADividerThatIsNotEnabledIsFixedAtTheWidth() {
  Harness harness;
  auto &split = ContentOf<SplitView>(harness);

  SplitViewAccess::SetDividerEnabled(split, false);
  Expect(harness.Run() == 1);

  const auto divider = TheDivider(harness);
  Expect(!divider.item.enabled && divider.width == 200);
  Expect(divider.min == 200 && divider.max == 200 && divider.item.width == 1);
}

void TestAContentBarIsShownAboveTheContent() {
  Harness harness;
  auto &split = ContentOf<SplitView>(harness);
  Expect(SplitViewAccess::SetContentBar(split, std::make_unique<Label>("Bar"))
             .has_value());
  Expect(split.SetContent(std::make_unique<Label>("Main")).has_value());

  Expect(harness.Run() == 1);

  const auto bar = ParentOfLabel(harness, "Bar");
  Expect(!LastFor<app::SetBox>(harness.Platform(), bar).hidden);
  Expect(ParentOf(harness, bar) ==
         ParentOf(harness, ParentOfLabel(harness, "Main")));
}

// Whether the strip above the content, the one box 40 units high, is hidden.
bool StripIsHidden(Harness &harness) {
  const auto sets = SentOf<app::SetBox>(harness.Platform());
  const auto strip = std::ranges::find_if(
      sets, [](const app::SetBox &set) { return set.item.height == 40; });
  Expect(strip != sets.end());
  return strip != sets.end() && strip->hidden;
}

void TestTheStripAboveTheContentIsHiddenUntilABarIsSet() {
  Harness harness;
  auto &split = ContentOf<SplitView>(harness);
  Expect(split.SetContent(std::make_unique<Label>("Main")).has_value());

  Expect(harness.Run() == 1);

  Expect(StripIsHidden(harness));
}

void TestSettingNoContentBarHidesTheStripAgain() {
  Harness harness;
  auto &split = ContentOf<SplitView>(harness);
  Expect(SplitViewAccess::SetContentBar(split, std::make_unique<Label>("Bar"))
             .has_value());
  Expect(SplitViewAccess::SetContentBar(split, nullptr).has_value());

  Expect(harness.Run() == 1);

  Expect(StripIsHidden(harness));
}

// Sets a label as the sidebar of the harness's split view, and returns the
// view.
SplitView &WithASidebar(Harness &harness) {
  auto &split = ContentOf<SplitView>(harness);
  Expect(split.SetSidebar(std::make_unique<Label>("Side")).has_value());
  return split;
}

void TestAnOverlaidSidebarMovesIntoTheOverlayLayerAtThePanesWidth() {
  Harness harness;
  auto &split = WithASidebar(harness);

  SplitViewAccess::SetOverlaid(split, true);
  Expect(harness.Run() == 1);

  const auto holder = ParentOfLabel(harness, "Side");
  Expect(holder != TheDivider(harness).pane);
  Expect(LastFor<app::SetBox>(harness.Platform(), holder).item.width == 200);
  const auto layer = ParentOf(harness, holder);
  Expect(ParentOf(harness, layer) == kView);
  Expect(!LastFor<app::SetBox>(harness.Platform(), layer).hidden);
}

void TestAnOverlaidSidebarGoesBackIntoItsPane() {
  Harness harness;
  auto &split = WithASidebar(harness);

  SplitViewAccess::SetOverlaid(split, true);
  SplitViewAccess::SetOverlaid(split, false);
  Expect(harness.Run() == 1);

  Expect(ParentOfLabel(harness, "Side") == TheDivider(harness).pane);
}

void TestAClickOnTheScrimReachesTheDismissWatcher() {
  Harness harness;
  auto &split = ContentOf<SplitView>(harness);
  int dismissed = 0;
  SplitViewAccess::WatchOverlayDismissed(split, [&dismissed] { ++dismissed; });

  Expect(harness.Run({Messages(app::Region{.window = 1,
                                           .region = kScrim,
                                           .kind = app::RegionKind::kClicked,
                                           .count = 1})}) == 1);

  Expect(dismissed == 1);
}

// Covers: R10: once a stack sidebar is attached the app's collapse and its
// setting another sidebar are refused, changing nothing.
void TestOnceAttachedTheAppsSetCollapsedAndSetSidebarAreRefused() {
  Harness harness;
  auto &split = WithASidebar(harness);
  SplitViewAccess::MarkAttached(split);

  Expect(Is(split.SetCollapsed(true), Error::kNotPermitted));
  Expect(Is(split.SetSidebar(std::make_unique<Label>("Other")),
            Error::kNotPermitted));
  Expect(harness.Run() == 1);

  Expect(TheDivider(harness).width == 200);
  Expect(ParentOfLabel(harness, "Side") == TheDivider(harness).pane);
}

// Covers: R10, R19: the stack sidebar alone collapses and expands the pane
// through the access, while attached.
void TestTheAccessCollapsesAndExpandsAnAttachedPane() {
  Harness harness;
  auto &split = WithASidebar(harness);
  SplitViewAccess::MarkAttached(split);

  SplitViewAccess::Collapse(split, true);
  Expect(harness.Run() == 1);
  Expect(TheDivider(harness).width == 0 && !TheDivider(harness).item.enabled);

  Harness again;
  auto &expanded = WithASidebar(again);
  SplitViewAccess::MarkAttached(expanded);
  SplitViewAccess::Collapse(expanded, true);
  SplitViewAccess::Collapse(expanded, false);
  Expect(again.Run() == 1);
  Expect(TheDivider(again).width == 200 && TheDivider(again).item.enabled);
}

// Covers: R9, R17: a pane held at a width shows that width, with the divider
// held there, while the width the app set stays its own.
void TestAFixedPaneIsShownAtItsWidthWithTheDividerHeldAndTheFullWidthStays() {
  Harness harness;
  auto &split = WithASidebar(harness);

  SplitViewAccess::FixPaneWidth(split, 48);
  Expect(harness.Run() == 1);

  const auto divider = TheDivider(harness);
  Expect(divider.width == 48 && divider.min == 48 && divider.max == 48);
  Expect(!divider.item.enabled && divider.item.width == 1);
  Expect(LastFor<app::SetBox>(harness.Platform(), divider.pane).item.width ==
         48);
  Expect(split.SidebarWidth() == 200);

  Harness freed;
  auto &released = WithASidebar(freed);
  SplitViewAccess::FixPaneWidth(released, 48);
  SplitViewAccess::FixPaneWidth(released, std::nullopt);
  Expect(freed.Run() == 1);
  Expect(TheDivider(freed).width == 200 && TheDivider(freed).item.enabled);
}

// Covers: R19: the strip above the content is shown or hidden apart from what
// it holds.
void TestTheContentBarIsShownAndHiddenApartFromWhatItHolds() {
  Harness harness;
  auto &split = ContentOf<SplitView>(harness);
  Expect(SplitViewAccess::SetContentBar(split, std::make_unique<Label>("Bar"))
             .has_value());
  SplitViewAccess::ShowContentBar(split, false);
  Expect(harness.Run() == 1);
  Expect(StripIsHidden(harness));

  Harness again;
  auto &shown = ContentOf<SplitView>(again);
  Expect(SplitViewAccess::SetContentBar(shown, std::make_unique<Label>("Bar"))
             .has_value());
  SplitViewAccess::ShowContentBar(shown, false);
  SplitViewAccess::ShowContentBar(shown, true);
  Expect(again.Run() == 1);
  Expect(!StripIsHidden(again));
}

// Covers: R10: the access places a sidebar while attached, which the app's
// call may not.
void TestTheAccessPlacesASidebarWhileAttached() {
  Harness harness;
  auto &split = WithASidebar(harness);
  SplitViewAccess::MarkAttached(split);

  Expect(SplitViewAccess::PlaceSidebar(split, std::make_unique<Label>("Mine"))
             .has_value());
  Expect(harness.Run() == 1);

  Expect(ParentOfLabel(harness, "Mine") == TheDivider(harness).pane);
}

// Covers: toolkit-polish R55: the setting covers the divider, which takes the
// focus.
void TestTheFocusRingSettingIsSentOnTheDivider() {
  Harness harness;
  auto &split = WithASidebar(harness);
  Expect(split.HasFocusRing());
  Expect(split.SetFocusRing(false).has_value());
  Expect(!split.HasFocusRing());

  Expect(harness.Run() == 1);

  Expect(
      !LastFor<app::SetDivider>(harness.Platform(), kDivider).item.focus_ring);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestADragStillResizesThePaneInAFullTurn();
  TestAHandlerMayDestroyTheViewOnADragAndOnARelease();
  TestAPressOnADividerThatCannotBeDraggedStartsNoDrag();
  TestTheAppsWidthAndLimitsInADragHoldUntilTheNextMove();
  TestAReplacedWorkerEndsTheDragAndIsSentTheWidth();
  TestASplitViewAddedToABoxUnderAButtonIsRefused();
  TestAViewTakenOutOfItsWindowInADragAndPutBackHasNoDrag();
  TestADragToNothingGoesOnUntilTheLimitsAreSetThen();
  TestACancelKeepsTheWidthAndEndsTheDrag();
  TestAViewThatCannotBeDraggedForAMomentEndsTheDrag();
  TestEachChangeOfADragRunsTheWatcherThenTheHandlerOnce();
  TestAPressAndADragResizeThePaneAndTheReleaseMovesItOnceMore();
  TestTheFocusRingSettingIsSentOnTheDivider();
  TestTheDividerNamesThePaneThatHoldsTheSidebarAtItsDefaultWidth();
  TestASidebarWidthWithinTheLimitsIsSentAndOneOutsideIsRefused();
  TestLimitsAreSentAndMoveTheWidthIntoThem();
  TestLimitsOutOfRangeOrTheWrongWayRoundAreRefusedAndChangeNothing();
  TestAWidthTheHandlerSetsDuringADragIsTheOneSent();
  TestACollapsedPaneTakesNoWidthAndItsDividerCannotBeDragged();
  TestExpandingThePaneRestoresItsLastWidth();
  TestTheViewAsksTheWorkerForItsSize();
  TestTheWidthTheWorkerReportsReachesTheWidthWatcher();
  TestADividerThatIsNotEnabledIsFixedAtTheWidth();
  TestAContentBarIsShownAboveTheContent();
  TestTheStripAboveTheContentIsHiddenUntilABarIsSet();
  TestSettingNoContentBarHidesTheStripAgain();
  TestAnOverlaidSidebarMovesIntoTheOverlayLayerAtThePanesWidth();
  TestAnOverlaidSidebarGoesBackIntoItsPane();
  TestAClickOnTheScrimReachesTheDismissWatcher();
  TestOnceAttachedTheAppsSetCollapsedAndSetSidebarAreRefused();
  TestTheAccessCollapsesAndExpandsAnAttachedPane();
  TestAFixedPaneIsShownAtItsWidthWithTheDividerHeldAndTheFullWidthStays();
  TestTheContentBarIsShownAndHiddenApartFromWhatItHolds();
  TestTheAccessPlacesASidebarWhileAttached();
  return check_status();
}
