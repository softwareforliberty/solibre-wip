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
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "edit_field.h"
#include "harness.h"
#include "in_turns.h"
#include "key_down.h"
#include "protocol/app.h"
#include "solibre/toolkit/error.h"
#include "solibre/toolkit/label.h"
#include "solibre/toolkit/split_view.h"
#include "solibre/toolkit/stack_sidebar.h"
#include "stack_sidebar_rig.h"
// jscpd:ignore-end

// The numbers are page indexes and node ids.
// jscpd:ignore-start (each file names the symbols it uses)
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace app = solibre::display::protocol::app;
using solibre::testing::Expect;
using solibre::toolkit::Error;
using solibre::toolkit::Label;
using solibre::toolkit::StackSidebar;
using solibre::toolkit::testing::Build;
using solibre::toolkit::testing::ButtonOf;
using solibre::toolkit::testing::Click;
using solibre::toolkit::testing::EditField;
using solibre::toolkit::testing::Harness;
using solibre::toolkit::testing::Icon;
using solibre::toolkit::testing::InTurns;
using solibre::toolkit::testing::Is;
using solibre::toolkit::testing::KeyDownOn;
using solibre::toolkit::testing::LastFor;
using solibre::toolkit::testing::Messages;
using solibre::toolkit::testing::NodeOf;
using solibre::toolkit::testing::Rig;
using solibre::toolkit::testing::SentOf;
using solibre::toolkit::testing::SubmitField;
// jscpd:ignore-end

constexpr const char *kFill = solibre::toolkit::testing::kRowFill;
constexpr const char *kFilled = solibre::toolkit::testing::kRowFilled;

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

  Expect(Is(rig.sidebar->SetPage(3, {.title = "Delta",
                                     .icon = Icon(),
                                     .header = {},
                                     .keywords = {},
                                     .children = {}}),
            Error::kOutOfRange));
  Expect(Is(rig.sidebar->SetPage(0, {.title = "",
                                     .icon = Icon(),
                                     .header = {},
                                     .keywords = {},
                                     .children = {}}),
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
// nothing; the page row of the footer is in the next test.
void TestAFooterActionRowCallsItsHandler() {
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

// The turns that edit the empty search field `field` to `text`, then Enter.
std::vector<std::function<void()>> EditedThenSubmitted(
    Harness &harness, std::uint32_t field, const std::string &text) {
  return {[] {},
          [&harness, field, text] { EditField(harness, 1, field, "", text); },
          [&harness, field] { SubmitField(harness, 1, field); }, [] {}};
}

// Covers: R16: Enter in the search field selects the first row that matches.
void TestEnterInTheSearchFieldSelectsTheFirstMatchingRow() {
  Harness harness;
  const Rig rig = Build(harness);
  rig.sidebar->SetSearch(true);
  const std::uint32_t field = SearchNode();

  InTurns(harness, EditedThenSubmitted(harness, field, "zebra"));

  Expect(rig.stack->Shown() == 1);
}

// What a test sets up on `Build`'s rig before the run.
using Prepare = std::function<void(const Rig &)>;

// The node of the button labelled `label` in `Build`'s rig after `prepare`: a
// run gives the same ids each time.
std::uint32_t NodeIn(const Prepare &prepare, const std::string &label) {
  Harness harness;
  const Rig rig = Build(harness);
  prepare(rig);
  Expect(harness.Run() == 1);
  return ButtonOf(harness, label).node;
}

// The node of the search field in `Build`'s rig after `prepare`.
std::uint32_t FieldIn(const Prepare &prepare) {
  Harness harness;
  const Rig rig = Build(harness);
  prepare(rig);
  Expect(harness.Run() == 1);
  const auto fields = SentOf<app::SetField>(harness.Platform());
  Expect(!fields.empty());
  return fields.empty() ? 0 : fields.front().node;
}

// Whether `node`, or a node above it, was last sent hidden.
bool IsHidden(Harness &harness, std::uint32_t node) {
  std::map<std::uint32_t, std::uint32_t> parents;
  for (const auto &add : SentOf<app::NodeAdd>(harness.Platform())) {
    parents[add.node] = add.parent;
  }
  for (std::uint32_t at = node; at != 0 && parents.contains(at);
       at = parents.at(at)) {
    if (LastFor<app::SetBox>(harness.Platform(), at).hidden) {
      return true;
    }
  }
  return false;
}

// A rig after `prepare`, in a harness of its own.
// A plain fixture: its members are what the tests use.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
struct Prepared {
  Harness harness;
  Rig rig;

  explicit Prepared(const Prepare &prepare) : rig(Build(harness)) {
    prepare(rig);
  }
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

// The search on, and the page Gamma shown.
void SearchWithGammaShown(const Rig &rig) {
  rig.sidebar->SetSearch(true);
  Expect(rig.stack->SetShown(2).has_value());
}

// Covers: R16: with no row matching, Enter changes nothing and the handler
// hears nothing.
void TestEnterWithNoMatchingRowChangesNothing() {
  Prepared prepared(SearchWithGammaShown);
  int heard = 0;
  prepared.rig.stack->OnShown([&heard](std::size_t /*index*/) { ++heard; });

  InTurns(prepared.harness,
          EditedThenSubmitted(prepared.harness, FieldIn(SearchWithGammaShown),
                              "qqq"));

  Expect(prepared.rig.stack->Shown() == 2 && heard == 0);
  Expect(IsHidden(prepared.harness, ButtonOf(prepared.harness, "Alpha").node));
}

// Covers: R16: with rows matching in two pages, Enter shows the first.
void TestEnterShowsTheFirstPageWhenTwoMatch() {
  Prepared prepared(SearchWithGammaShown);

  InTurns(prepared.harness,
          EditedThenSubmitted(prepared.harness, FieldIn(SearchWithGammaShown),
                              "a"));

  Expect(prepared.rig.stack->Shown() == 0);
}

// The nodes of the footer's three action rows of `Build`'s rig, by title.
Rig BuildWithFooter(Harness &harness) {
  const Rig rig = Build(harness);
  for (const char *title : {"Help", "About", "Quit"}) {
    Expect(rig.sidebar->AddFooterAction(title, Icon(), [] {}).has_value());
  }
  return rig;
}

std::map<std::string, std::uint32_t> FooterNodes() {
  Harness harness;
  const Rig rig = BuildWithFooter(harness);
  Expect(rig.sidebar != nullptr);
  Expect(harness.Run() == 1);
  std::map<std::string, std::uint32_t> nodes;
  for (const char *title : {"Help", "About", "Quit"}) {
    nodes[title] = ButtonOf(harness, title).node;
  }
  return nodes;
}

constexpr std::uint32_t kKeyHome = 0xff50;
constexpr std::uint32_t kKeyUp = 0xff52;
constexpr std::uint32_t kKeyDown = 0xff54;
constexpr std::uint32_t kKeyEnd = 0xff57;

// Covers: R15: Up, Down, Home and End move the focus among the footer rows,
// which stop at their ends, and the row the focus is on is the footer's Tab
// stop.
void TestTheFooterKeysMoveTheFocusAmongItsRowsAndTheTabStopFollows() {
  const auto nodes = FooterNodes();
  Harness harness;
  const Rig rig = BuildWithFooter(harness);
  Expect(rig.sidebar != nullptr);

  Expect(harness.Run({KeyDownOn(kKeyEnd, nodes.at("Help")),
                      KeyDownOn(kKeyUp, nodes.at("Quit")),
                      KeyDownOn(kKeyHome, nodes.at("About")),
                      KeyDownOn(kKeyUp, nodes.at("Help")),
                      KeyDownOn(kKeyDown, nodes.at("Help"))}) == 1);

  std::vector<std::uint32_t> focused;
  for (const auto &each : SentOf<app::FocusField>(harness.Platform())) {
    focused.push_back(each.node);
  }
  Expect(focused ==
         (std::vector<std::uint32_t>{nodes.at("Quit"), nodes.at("About"),
                                     nodes.at("Help"), nodes.at("About")}));
  const std::uint32_t column = [&] {
    for (const auto &add : SentOf<app::NodeAdd>(harness.Platform())) {
      if (add.node == nodes.at("Help")) {
        return add.parent;
      }
    }
    return std::uint32_t{0};
  }();
  Expect(std::cmp_equal(
      LastFor<app::SetBox>(harness.Platform(), column).focus_stop,
      nodes.at("About")));
}

// Covers: R10: the app's page stack keeps working once the sidebar is gone with
// its split view, which lets the sidebar go before the pages. The check is
// AddressSanitizer's, which reports a stack that still holds the sidebar's
// watcher.
void TestTheSidebarGoesBeforeThePagesItWatches() {
  Harness harness;
  const Rig rig = Build(harness);
  Expect(harness.Run() == 1);

  Expect(rig.stack->SetShown(1).has_value());
  Expect(rig.stack->Shown() == 1);
}

// Covers: R7, R13: turning the search off while the field holds text shows
// every row again.
void TestTurningTheSearchOffShowsEveryRowAgain() {
  const Prepare search_on = [](const Rig &rig) {
    rig.sidebar->SetSearch(true);
  };
  const std::uint32_t field = FieldIn(search_on);
  const std::uint32_t gamma = NodeIn(search_on, "Gamma");
  Harness harness;
  const Rig rig = Build(harness);
  search_on(rig);
  rig.stack->OnShown(
      [&rig](std::size_t /*index*/) { rig.sidebar->SetSearch(false); });

  InTurns(
      harness,
      {[] {}, [&harness, field] { EditField(harness, 1, field, "", "gamma"); },
       [] {}},
      {Messages(), Messages(), Click(gamma)});

  Expect(!IsHidden(harness, ButtonOf(harness, "Alpha").node));
  Expect(!IsHidden(harness, ButtonOf(harness, "Beta").node));
}

// Covers: R10: once a stack sidebar is attached, the content of its split view
// cannot be replaced, which would destroy the page stack it watches.
void TestTheContentOfASplitViewWithAStackSidebarCannotBeReplaced() {
  Harness harness;
  const Rig rig = Build(harness);

  Expect(Is(rig.split->SetContent(std::make_unique<Label>("Other")),
            Error::kNotPermitted));
  Expect(harness.Run({Click(NodeOf("Gamma"))}) == 1);

  Expect(rig.stack->Shown() == 2);
}

// The page Gamma moved to the footer.
void GammaInTheFooter(const Rig &rig) {
  Expect(rig.sidebar->AddFooterPage(2).has_value());
}

// Covers: R15, R13: a click on a footer page row shows its page and fills that
// row, with no row of the list filled.
void TestAClickOnAFooterPageRowShowsItsPageAndFillsItAlone() {
  Prepared prepared(GammaInTheFooter);

  Expect(prepared.harness.Run({Click(NodeIn(GammaInTheFooter, "Gamma"))}) == 1);

  Expect(prepared.rig.stack->Shown() == 2);
  Expect(ButtonOf(prepared.harness, "Gamma").container.fill == kFilled);
  Expect(ButtonOf(prepared.harness, "Alpha").container.fill == kFill);
  Expect(ButtonOf(prepared.harness, "Beta").container.fill == kFill);
}

// Covers: R15: a click on a list row after a footer page row clears the
// footer's fill.
void TestAClickOnAListRowClearsTheFooterRowsFill() {
  Prepared prepared(GammaInTheFooter);

  Expect(prepared.harness.Run({Click(NodeIn(GammaInTheFooter, "Gamma")),
                               Click(NodeIn(GammaInTheFooter, "Alpha"))}) == 1);

  Expect(prepared.rig.stack->Shown() == 0);
  Expect(ButtonOf(prepared.harness, "Gamma").container.fill == kFill);
  Expect(ButtonOf(prepared.harness, "Alpha").container.fill == kFilled);
}

// The search on, and the footer action `Help`.
void SearchWithHelpInTheFooter(const Rig &rig) {
  rig.sidebar->SetSearch(true);
  Expect(rig.sidebar->AddFooterAction("Help", Icon(), [] {}).has_value());
}

// Covers: R15: a search that matches no row leaves the footer rows shown.
void TestASearchThatMatchesNothingLeavesTheFooterRowsShown() {
  Prepared prepared(SearchWithHelpInTheFooter);
  const std::uint32_t field = FieldIn(SearchWithHelpInTheFooter);

  InTurns(prepared.harness, {[] {},
                             [&prepared, field] {
                               EditField(prepared.harness, 1, field, "", "qqq");
                             },
                             [] {}});

  Expect(IsHidden(prepared.harness, ButtonOf(prepared.harness, "Alpha").node));
  Expect(!IsHidden(prepared.harness, ButtonOf(prepared.harness, "Help").node));
}

// Covers: toolkit-polish R25: the search field fills the width between the
// sidebar's padding: its row stretches across the sidebar and the field grows
// in the row.
void TestTheSearchFieldFillsTheWidthOfTheSidebar() {
  Harness harness;
  const Rig rig = Build(harness);
  rig.sidebar->SetSearch(true);
  Expect(harness.Run() == 1);
  const std::uint32_t outer =
      ParentOf(harness, SentOf<app::SetField>(harness.Platform()).at(0).node);
  const std::uint32_t bar = ParentOf(harness, outer);
  const auto field_box = LastFor<app::SetBox>(harness.Platform(), outer);
  Expect(field_box.item.grow == 1);
  const auto row = LastFor<app::SetBox>(harness.Platform(), bar);
  Expect(row.item.align_self == app::AlignSelf::kStretch);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestTheSearchFieldFillsTheWidthOfTheSidebar();
  TestThePagesShowAsRowsUnderTheirHeadersInTheSidebarPane();
  TestASecondStackSidebarAndTheAppsSidebarAndCollapseAreRefused();
  TestAPageOutOfRangeOrARowTheListRefusesIsRefusedAndKeepsTheOldRow();
  TestAClickOnAPageRowShowsItsPageAndTellsThePageStacksHandler();
  TestThePageTheAppShowsSelectsItsRowAndCallsNoHandler();
  TestAChildRowShowsItsParentsPageAndScrollsToItsWidget();
  TestAFooterActionRowCallsItsHandler();
  TestAFooterPageLeavesTheListAndSelectsNoRowOfIt();
  TestEnterInTheSearchFieldSelectsTheFirstMatchingRow();
  TestEnterWithNoMatchingRowChangesNothing();
  TestEnterShowsTheFirstPageWhenTwoMatch();
  TestTurningTheSearchOffShowsEveryRowAgain();
  TestTheContentOfASplitViewWithAStackSidebarCannotBeReplaced();
  TestAClickOnAFooterPageRowShowsItsPageAndFillsItAlone();
  TestAClickOnAListRowClearsTheFooterRowsFill();
  TestASearchThatMatchesNothingLeavesTheFooterRowsShown();
  TestTheFooterKeysMoveTheFocusAmongItsRowsAndTheTabStopFollows();
  TestTheSidebarGoesBeforeThePagesItWatches();
  return check_status();
}
