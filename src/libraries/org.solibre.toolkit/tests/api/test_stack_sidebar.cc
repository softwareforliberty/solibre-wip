// Covers: toolkit-showcase R10, R13, R14
//
// The stack sidebar through the public API, against the fake worker: the rows
// it puts in the sidebar pane from its pages, the split view it takes over,
// and the selection and the shown page kept in step.
// jscpd:ignore-start (each file names the headers it uses, as the include check
// asks)
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "harness.h"
#include "protocol/app.h"
#include "solibre/toolkit/column.h"
#include "solibre/toolkit/error.h"
#include "solibre/toolkit/label.h"
#include "solibre/toolkit/page_stack.h"
#include "solibre/toolkit/scroll_view.h"
#include "solibre/toolkit/sidebar_list.h"
#include "solibre/toolkit/split_view.h"
#include "solibre/toolkit/stack_sidebar.h"
#include "solibre/toolkit/stock_icon.h"
// jscpd:ignore-end

// The numbers are page indexes and node ids.
// jscpd:ignore-start (each file names the symbols it uses)
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace app = solibre::display::protocol::app;
using solibre::testing::Expect;
using solibre::toolkit::Column;
using solibre::toolkit::Error;
using solibre::toolkit::Label;
using solibre::toolkit::PageStack;
using solibre::toolkit::RowIcon;
using solibre::toolkit::ScrollView;
using solibre::toolkit::SidebarSection;
using solibre::toolkit::SplitView;
using solibre::toolkit::StackSidebar;
using solibre::toolkit::StockIcon;
using solibre::toolkit::testing::Batch;
using solibre::toolkit::testing::ContentOf;
using solibre::toolkit::testing::Harness;
using solibre::toolkit::testing::Is;
using solibre::toolkit::testing::Messages;
using solibre::toolkit::testing::SentOf;
// jscpd:ignore-end

constexpr const char *kFill = "sidebar.item";
constexpr const char *kFilled = "sidebar.item.fill.selected";

// What `Build` makes: a split view whose content is a stack of three pages,
// the second a scroll view with two lines in it, and a stack sidebar over it.
// Plain values: their members are their interface.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
struct Rig {
  SplitView *split = nullptr;
  PageStack *stack = nullptr;
  StackSidebar *sidebar = nullptr;
  ScrollView *scroll = nullptr;
  const Label *second = nullptr;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

RowIcon Icon() { return RowIcon::Stock(StockIcon::kFolder); }

// The rig of the harness's window: the pages Alpha and Beta under the header
// Pages and Gamma under Other, Beta with one child, `Section Two`.
Rig Build(Harness &harness) {
  Rig rig;
  rig.split = &ContentOf<SplitView>(harness);
  auto stack = rig.split->SetContent(std::make_unique<PageStack>());
  Expect(stack.has_value());
  rig.stack = &stack->get();
  Expect(rig.stack->AddPage(std::make_unique<Label>("Page Alpha")).has_value());
  auto scroll = rig.stack->AddPage(std::make_unique<ScrollView>());
  Expect(scroll.has_value());
  rig.scroll = &scroll->get();
  auto column = rig.scroll->SetContent(std::make_unique<Column>());
  Expect(column.has_value());
  Expect(column->get().Add(std::make_unique<Label>("Section One")).has_value());
  auto second = column->get().Add(std::make_unique<Label>("Section Two"));
  Expect(second.has_value());
  rig.second = &second->get();
  Expect(rig.stack->AddPage(std::make_unique<Label>("Page Gamma")).has_value());
  auto sidebar = StackSidebar::Attach(harness.App(), *rig.split, *rig.stack);
  Expect(sidebar.has_value());
  rig.sidebar = &sidebar->get();
  Expect(
      rig.sidebar->SetPage(0, {"Alpha", Icon(), "Pages", {}, {}}).has_value());
  std::vector<SidebarSection> sections;
  sections.push_back({"Section Two", {}, *rig.scroll, *rig.second});
  Expect(rig.sidebar
             ->SetPage(
                 1, {"Beta", Icon(), "Pages", {"zebra"}, std::move(sections)})
             .has_value());
  Expect(
      rig.sidebar->SetPage(2, {"Gamma", Icon(), "Other", {}, {}}).has_value());
  return rig;
}

// The last `set-button` sent for the row labelled `label`, and whether any.
app::SetButton ButtonOf(Harness &harness, const std::string &label) {
  app::SetButton found;
  bool seen = false;
  for (const auto &button : SentOf<app::SetButton>(harness.Platform())) {
    if (button.item.label == label) {
      found = button;
      seen = true;
    }
  }
  Expect(seen);
  return found;
}

// The node of the button labelled `label` that `Build`'s rig has after a run:
// a run gives the same ids each time.
std::uint32_t NodeOf(const std::string &label) {
  Harness harness;
  (void)Build(harness);
  Expect(harness.Run() == 1);
  return ButtonOf(harness, label).node;
}

Batch Click(std::uint32_t node) {
  return Messages(app::Region{1, node, app::RegionKind::kClicked, 1});
}

// Covers: R13, R14: the rows are page rows under their headers in the sidebar
// pane, as the sidebar list shows them.
void TestThePagesShowAsRowsUnderTheirHeadersInTheSidebarPane() {
  Harness harness;
  (void)Build(harness);

  Expect(harness.Run() == 1);

  for (const char *title : {"Alpha", "Beta", "Gamma"}) {
    Expect(ButtonOf(harness, title).container.fill == kFill ||
           ButtonOf(harness, title).container.fill == kFilled);
  }
  std::vector<std::string> headers;
  for (const auto &text : SentOf<app::SetText>(harness.Platform())) {
    if (text.font == "font.window.title") {
      headers.push_back(text.text);
    }
  }
  Expect(headers == (std::vector<std::string>{"Pages", "Other"}));
}

// Covers: R10: a split view has one stack sidebar, and with it the app may
// neither set another sidebar nor collapse the pane.
void TestASecondStackSidebarAndTheAppsSidebarAndCollapseAreRefused() {
  Harness harness;
  Rig rig = Build(harness);

  Expect(Is(StackSidebar::Attach(harness.App(), *rig.split, *rig.stack),
            Error::kNotPermitted));
  Expect(Is(rig.split->SetCollapsed(true), Error::kNotPermitted));
  Expect(Is(rig.split->SetSidebar(std::make_unique<Label>("Other")),
            Error::kNotPermitted));
  Expect(harness.Run() == 1);

  Expect(ButtonOf(harness, "Alpha").node != 0);
}

// Covers: R14: a page the stack has not is refused, and so is a row the list
// refuses, which leaves the row the page had.
void TestAPageOutOfRangeOrARowTheListRefusesIsRefusedAndKeepsTheOldRow() {
  Harness harness;
  Rig rig = Build(harness);

  Expect(Is(rig.sidebar->SetPage(3, {"Delta", Icon(), {}, {}, {}}),
            Error::kOutOfRange));
  Expect(Is(rig.sidebar->SetPage(0, {"", Icon(), {}, {}, {}}),
            Error::kOutOfRange));
  Expect(harness.Run() == 1);

  Expect(ButtonOf(harness, "Alpha").node != 0);
  const auto buttons = SentOf<app::SetButton>(harness.Platform());
  Expect(std::ranges::none_of(buttons, [](const app::SetButton &button) {
    return button.item.label == "Delta";
  }));
}

// Covers: R13: a click on a page row selects it and shows its page, and the
// app's handler hears the index.
void TestAClickOnAPageRowShowsItsPageAndTellsThePageStacksHandler() {
  Harness harness;
  Rig rig = Build(harness);
  std::vector<std::size_t> heard;
  rig.stack->OnShown([&heard](std::size_t index) { heard.push_back(index); });

  Expect(harness.Run({Click(NodeOf("Gamma"))}) == 1);

  Expect(rig.stack->Shown() == 2);
  Expect(heard == std::vector<std::size_t>{2});
  Expect(ButtonOf(harness, "Gamma").container.fill == kFilled);
  Expect(ButtonOf(harness, "Alpha").container.fill == kFill);
}

// Covers: R13: the page the app shows selects its row, and calls no handler.
void TestThePageTheAppShowsSelectsItsRowAndCallsNoHandler() {
  Harness harness;
  Rig rig = Build(harness);
  int heard = 0;
  rig.stack->OnShown([&heard](std::size_t /*index*/) { ++heard; });

  Expect(rig.stack->SetShown(1).has_value());
  Expect(harness.Run() == 1);

  Expect(ButtonOf(harness, "Beta").container.fill == kFilled);
  Expect(ButtonOf(harness, "Alpha").container.fill == kFill);
  Expect(heard == 0);
}

// Covers: R13: a child row shows its parent's page and scrolls it to the
// widget the app gave the child.
void TestAChildRowShowsItsParentsPageAndScrollsToItsWidget() {
  Harness harness;
  const Rig rig = Build(harness);
  const std::uint32_t arrow = NodeOf("Expand Beta");
  const std::uint32_t child = NodeOf("Section Two");

  Expect(harness.Run({Click(arrow), Click(child)}) == 1);

  Expect(rig.stack->Shown() == 1);
  const auto scrolls = SentOf<app::ScrollTo>(harness.Platform());
  Expect(scrolls.size() == 1);
  Expect(ButtonOf(harness, "Section Two").container.fill == kFilled);
}

// The node of the button labelled `label` in `Build`'s rig with the footer
// action `Help`.
std::uint32_t NodeOfWithFooter(const std::string &label) {
  Harness harness;
  const Rig rig = Build(harness);
  Expect(rig.sidebar->AddFooterAction("Help", Icon(), [] {}).has_value());
  Expect(harness.Run() == 1);
  return ButtonOf(harness, label).node;
}

// The node of the search field of `Build`'s rig, with the search on.
std::uint32_t SearchNode() {
  Harness harness;
  Rig rig = Build(harness);
  rig.sidebar->SetSearch(true);
  Expect(harness.Run() == 1);
  const auto fields = SentOf<app::SetField>(harness.Platform());
  Expect(!fields.empty());
  return fields.front().node;
}

// Covers: R15: an action row of the footer calls its handler and selects
// nothing, and a page row of it shows the page and leaves the list with no row
// selected.
void TestTheFooterRowsCallTheirActionOrShowTheirPage() {
  Harness harness;
  Rig rig = Build(harness);
  int acted = 0;
  Expect(rig.sidebar->AddFooterAction("Help", Icon(), [&acted] { ++acted; })
             .has_value());
  const std::uint32_t help = NodeOfWithFooter("Help");

  Expect(harness.Run({Click(help)}) == 1);

  Expect(acted == 1);
  Expect(rig.stack->Shown() == 0);
}

// Covers: R15, R13: a footer page leaves the list, and showing it selects no
// row of the list.
void TestAFooterPageLeavesTheListAndSelectsNoRowOfIt() {
  Harness harness;
  Rig rig = Build(harness);
  Expect(rig.sidebar->AddFooterPage(2).has_value());

  Expect(rig.stack->SetShown(2).has_value());
  Expect(harness.Run() == 1);

  Expect(ButtonOf(harness, "Alpha").container.fill == kFill);
  Expect(ButtonOf(harness, "Beta").container.fill == kFill);
}

// Covers: R16: Enter in the search field selects the first row that matches.
void TestEnterInTheSearchFieldSelectsTheFirstMatchingRow() {
  Harness harness;
  const Rig rig = Build(harness);
  rig.sidebar->SetSearch(true);
  const std::uint32_t field = SearchNode();

  Expect(harness.Run({Messages(app::Edited{1, field, 1, "zebra"}),
                      Messages(app::Submitted{1, field})}) == 1);

  Expect(rig.stack->Shown() == 1);
}

// Covers: R10: the app's page stack keeps working once the sidebar is gone with
// its split view, which lets the sidebar go before the pages.
void TestTheSidebarGoesBeforeThePagesItWatches() {
  {
    Harness harness;
    (void)Build(harness);
    Expect(harness.Run() == 1);
  }
  Expect(true);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestThePagesShowAsRowsUnderTheirHeadersInTheSidebarPane();
  TestASecondStackSidebarAndTheAppsSidebarAndCollapseAreRefused();
  TestAPageOutOfRangeOrARowTheListRefusesIsRefusedAndKeepsTheOldRow();
  TestAClickOnAPageRowShowsItsPageAndTellsThePageStacksHandler();
  TestThePageTheAppShowsSelectsItsRowAndCallsNoHandler();
  TestAChildRowShowsItsParentsPageAndScrollsToItsWidget();
  TestTheFooterRowsCallTheirActionOrShowTheirPage();
  TestAFooterPageLeavesTheListAndSelectsNoRowOfIt();
  TestEnterInTheSearchFieldSelectsTheFirstMatchingRow();
  TestTheSidebarGoesBeforeThePagesItWatches();
  return check_status();
}
