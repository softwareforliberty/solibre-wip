// Covers: toolkit-parts R70
//
// The tab view through the public API: a strip of buttons over one hidden box
// of content for each tab, the selected tab's box shown with its title in
// `text.title` over an accent line, a click selecting a tab and telling
// `OnSelected`, `SetSelected` selecting without telling it, and the ranges.
// jscpd:ignore-start (each file names the headers it uses, as the include check
// asks)
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "harness.h"
#include "protocol/app.h"
#include "solibre/toolkit/box.h"
#include "solibre/toolkit/button.h"
#include "solibre/toolkit/column.h"
#include "solibre/toolkit/error.h"
#include "solibre/toolkit/label.h"
#include "solibre/toolkit/tab_view.h"
// jscpd:ignore-end

// The numbers are sizes of the stock widgets and the ranges of R70.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,modernize-use-auto)
namespace {

// jscpd:ignore-start (each test file names the names it uses)
namespace app = solibre::display::protocol::app;
using solibre::testing::Expect;
using solibre::toolkit::Box;
using solibre::toolkit::Button;
using solibre::toolkit::Column;
using solibre::toolkit::Error;
using solibre::toolkit::Label;
using solibre::toolkit::TabView;
using solibre::toolkit::testing::ContentOf;
using solibre::toolkit::testing::Harness;
using solibre::toolkit::testing::Is;
using solibre::toolkit::testing::LastFor;
using solibre::toolkit::testing::Messages;
using solibre::toolkit::testing::SentOf;
// jscpd:ignore-end

// The node that shows `text`.
std::uint32_t NodeWithText(Harness &harness, const std::string &text) {
  for (const auto &shown : SentOf<app::SetText>(harness.Platform())) {
    if (shown.text == text) {
      return shown.node;
    }
  }
  Expect(false);
  return 0;
}

// The first child of `parent` that is a box: a tab's accent line.
std::uint32_t LineUnder(Harness &harness, std::uint32_t parent) {
  int seen = 0;
  for (const auto &added : SentOf<app::NodeAdd>(harness.Platform())) {
    if (added.parent == parent && added.kind == app::NodeKind::kBox &&
        ++seen == 1) {
      return added.node;
    }
  }
  Expect(false);
  return 0;
}

// The button of the tab titled `title`: the title's parent.
std::uint32_t TabButton(Harness &harness, const std::string &title) {
  return ParentOf(harness, NodeWithText(harness, title));
}

// Whether the box of the content shown as `text` is hidden.
bool PageHidden(Harness &harness, const std::string &text) {
  const std::uint32_t page = ParentOf(harness, NodeWithText(harness, text));
  return LastFor<app::SetBox>(harness.Platform(), page).hidden;
}

TabView &TwoTabs(Harness &harness) {
  TabView &tabs = ContentOf<TabView>(harness);
  Expect(
      tabs.AddTab("One", std::make_unique<Label>("Content one")).has_value());
  Expect(
      tabs.AddTab("Two", std::make_unique<Label>("Content two")).has_value());
  return tabs;
}

void TestTheFirstTabIsSelectedAndOnlyItsContentIsShown() {
  Harness harness;
  const TabView &tabs = TwoTabs(harness);
  Expect(tabs.Selected() == std::optional<std::size_t>(0));

  Expect(harness.Run() == 1);

  Expect(!PageHidden(harness, "Content one"));
  Expect(PageHidden(harness, "Content two"));
  const auto one =
      LastFor<app::SetText>(harness.Platform(), NodeWithText(harness, "One"));
  const auto two =
      LastFor<app::SetText>(harness.Platform(), NodeWithText(harness, "Two"));
  Expect(one.colour == "text.title" && two.colour == "text.secondary");
  Expect(one.font == "font.body");
}

void TestTheSelectedTabHasAnAccentLineUnderIt() {
  Harness harness;
  (void)TwoTabs(harness);

  Expect(harness.Run() == 1);

  const std::uint32_t first_cell = ParentOf(harness, TabButton(harness, "One"));
  const std::uint32_t second_cell =
      ParentOf(harness, TabButton(harness, "Two"));
  const auto first_line =
      LastFor<app::SetBox>(harness.Platform(), LineUnder(harness, first_cell));
  const auto second_line =
      LastFor<app::SetBox>(harness.Platform(), LineUnder(harness, second_cell));
  Expect(first_line.item.height == 2 && first_line.container.fill == "accent");
  Expect(second_line.container.fill.empty());
}

void TestTheStripIsThirtyTwoHighOverASeparator() {
  Harness harness;
  (void)TwoTabs(harness);

  Expect(harness.Run() == 1);

  const std::uint32_t cell = ParentOf(harness, TabButton(harness, "One"));
  const std::uint32_t strip = ParentOf(harness, cell);
  const auto row = LastFor<app::SetBox>(harness.Platform(), strip);
  Expect(row.item.height == 32 && row.direction == app::Direction::kRow);
  const auto button =
      LastFor<app::SetButton>(harness.Platform(), TabButton(harness, "One"));
  Expect(button.container.padding_left == "12" &&
         button.container.padding_right == "12");
  Expect(button.container.fill.empty());
}

void TestAClickOnATabSelectsItAndTellsOnSelectedOnce() {
  Harness harness;
  TabView &tabs = TwoTabs(harness);
  std::vector<std::size_t> heard;
  tabs.OnSelected([&heard](std::size_t index) { heard.push_back(index); });
  Harness probe;
  (void)TwoTabs(probe);
  Expect(probe.Run() == 1);
  const std::uint32_t second = TabButton(probe, "Two");

  Expect(harness.Run({Messages(app::Region{.window = 1,
                                           .region = second,
                                           .kind = app::RegionKind::kClicked,
                                           .count = 1},
                               app::Region{.window = 1,
                                           .region = second,
                                           .kind = app::RegionKind::kClicked,
                                           .count = 1})}) == 1);

  Expect(heard == std::vector<std::size_t>{1});
  Expect(tabs.Selected() == std::optional<std::size_t>(1));
  Expect(PageHidden(harness, "Content one"));
  Expect(!PageHidden(harness, "Content two"));
}

void TestSetSelectedSelectsFromCodeWithoutTellingOnSelected() {
  Harness harness;
  TabView &tabs = TwoTabs(harness);
  int heard = 0;
  tabs.OnSelected([&heard](std::size_t) { ++heard; });
  Expect(tabs.SetSelected(1).has_value());
  Expect(Is(tabs.SetSelected(2), Error::kOutOfRange));

  Expect(harness.Run() == 1);

  Expect(heard == 0);
  Expect(tabs.Selected() == std::optional<std::size_t>(1));
  Expect(PageHidden(harness, "Content one"));
  Expect(!PageHidden(harness, "Content two"));
}

void TestATabViewWithNoTabHasNoSelection() {
  Harness harness;
  TabView &tabs = ContentOf<TabView>(harness);
  Expect(!tabs.Selected().has_value());
  Expect(Is(tabs.SetSelected(0), Error::kOutOfRange));

  Expect(harness.Run() == 1);
}

void TestTheTitlesAndTheNumberOfTabsAreRanged() {
  Harness harness;
  TabView &tabs = ContentOf<TabView>(harness);
  Expect(Is(tabs.AddTab("", std::make_unique<Label>("x")), Error::kOutOfRange));
  Expect(Is(tabs.AddTab(std::string(33, 'a'), std::make_unique<Label>("x")),
            Error::kOutOfRange));
  Expect(Is(tabs.AddTab("\xff", std::make_unique<Label>("x")),
            Error::kOutOfRange));
  for (int tab = 0; tab < 16; ++tab) {
    Expect(tabs.AddTab(std::string(32, 'a'), std::make_unique<Label>("x"))
               .has_value());
  }
  Expect(Is(tabs.AddTab("More", std::make_unique<Label>("x")),
            Error::kOutOfRange));
}

// Covers: toolkit-polish R55: the setting is each tab's, one added after the
// call included, and not a widget the app put in a tab, which keeps its own.
void TestTheFocusRingSettingIsSentOnEachTabAndNoContent() {
  Harness harness;
  TabView &tabs = ContentOf<TabView>(harness);
  Expect(tabs.AddTab("One", std::make_unique<Button>("Inside")).has_value());
  Expect(tabs.HasFocusRing());
  Expect(tabs.SetFocusRing(false).has_value());
  Expect(
      tabs.AddTab("Two", std::make_unique<Label>("Content two")).has_value());
  Expect(!tabs.HasFocusRing());

  Expect(harness.Run() == 1);

  const auto sent = [&harness](const std::string &text) {
    return LastFor<app::SetButton>(harness.Platform(),
                                   TabButton(harness, text));
  };
  Expect(!sent("One").item.focus_ring);
  Expect(!sent("Two").item.focus_ring);
  Expect(sent("Inside").item.focus_ring);
}

// Covers: toolkit-polish R55: a tab the window refuses leaves no node of the
// widget's behind, so a later setting touches only the tabs that are there.
void TestATabTheWindowRefusesLeavesNoDanglingRingNode() {
  Harness harness;
  Column &column = ContentOf<Column>(harness);
  auto placed = column.Add(std::make_unique<TabView>());
  Expect(placed.has_value());
  TabView &tabs = static_cast<TabView &>(placed->get());
  Expect(tabs.AddTab("One", std::make_unique<Label>("x")).has_value());
  while (column.Add(std::make_unique<Box>()).has_value()) {
  }
  Expect(!tabs.AddTab("Two", std::make_unique<Label>("y")).has_value());
  Expect(tabs.SetFocusRing(false).has_value());
  Expect(!tabs.HasFocusRing());
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,modernize-use-auto)

int main() {
  TestATabTheWindowRefusesLeavesNoDanglingRingNode();
  TestTheFocusRingSettingIsSentOnEachTabAndNoContent();
  TestTheFirstTabIsSelectedAndOnlyItsContentIsShown();
  TestTheSelectedTabHasAnAccentLineUnderIt();
  TestTheStripIsThirtyTwoHighOverASeparator();
  TestAClickOnATabSelectsItAndTellsOnSelectedOnce();
  TestSetSelectedSelectsFromCodeWithoutTellingOnSelected();
  TestATabViewWithNoTabHasNoSelection();
  TestTheTitlesAndTheNumberOfTabsAreRanged();
  return check_status();
}
