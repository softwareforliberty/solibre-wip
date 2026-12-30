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
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../fake_platform.h"
#include "api/split_view_access.h"
#include "harness.h"
#include "protocol/app.h"
#include "solibre/toolkit/error.h"
#include "solibre/toolkit/label.h"
#include "solibre/toolkit/split_view.h"
// jscpd:ignore-end

// The numbers are widths, limits and serials, in units.
// jscpd:ignore-start (each file names the symbols it uses)
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace app = solibre::display::protocol::app;
using solibre::testing::Expect;
using solibre::toolkit::Error;
using solibre::toolkit::Label;
using solibre::toolkit::SplitView;
using solibre::toolkit::detail::SplitViewAccess;
using solibre::toolkit::testing::ContentOf;
using solibre::toolkit::testing::Harness;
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

// The worker's report of a drag of the divider to 240, at serial 4.
app::Divided DraggedTo240() {
  return {.window = 1, .node = kDivider, .serial = 4, .width = 240};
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
  Expect(divider.item.enabled && divider.seen == 0);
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

void TestTheWidthTheWorkerDragsToReachesTheHandlerAndTheView() {
  Harness harness;
  auto &split = ContentOf<SplitView>(harness);
  std::vector<int> heard;
  split.OnSidebarWidth([&heard](int width) { heard.push_back(width); });

  Expect(harness.Run({Messages(DraggedTo240())}) == 1);

  Expect(heard == std::vector<int>{240});
  Expect(split.SidebarWidth() == 240);
}

void TestASetAfterADragCarriesTheSerialOfTheDragAsSeen() {
  Harness harness;
  auto &split = ContentOf<SplitView>(harness);
  split.OnSidebarWidth([&split](int width) {
    Expect(split.SetSidebarWidth(width + 10).has_value());
  });

  Expect(harness.Run({Messages(DraggedTo240())}) == 1);

  const auto divider = TheDivider(harness);
  Expect(divider.width == 250 && divider.seen == 4);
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

void TestTheWatcherAndTheAppsHandlerEachHearADrag() {
  Harness harness;
  auto &split = ContentOf<SplitView>(harness);
  std::vector<int> watched;
  std::vector<int> handled;
  SplitViewAccess::WatchSidebarWidth(
      split, [&watched](int width) { watched.push_back(width); });
  split.OnSidebarWidth([&handled](int width) { handled.push_back(width); });

  Expect(harness.Run({Messages(DraggedTo240())}) == 1);

  Expect(watched == std::vector<int>{240} && handled == std::vector<int>{240});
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
  TestTheFocusRingSettingIsSentOnTheDivider();
  TestTheDividerNamesThePaneThatHoldsTheSidebarAtItsDefaultWidth();
  TestASidebarWidthWithinTheLimitsIsSentAndOneOutsideIsRefused();
  TestLimitsAreSentAndMoveTheWidthIntoThem();
  TestLimitsOutOfRangeOrTheWrongWayRoundAreRefusedAndChangeNothing();
  TestTheWidthTheWorkerDragsToReachesTheHandlerAndTheView();
  TestASetAfterADragCarriesTheSerialOfTheDragAsSeen();
  TestACollapsedPaneTakesNoWidthAndItsDividerCannotBeDragged();
  TestExpandingThePaneRestoresItsLastWidth();
  TestTheViewAsksTheWorkerForItsSize();
  TestTheWidthTheWorkerReportsReachesTheWidthWatcher();
  TestTheWatcherAndTheAppsHandlerEachHearADrag();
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
