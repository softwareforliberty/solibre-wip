// Covers: toolkit-showcase R3, R4, R5, R6, R7, R8, R15, R16, Q5
//
// The rows of a sidebar list: which show, which is selected and where each key
// moves, with no window.
#include "core/sidebar_rows.h"

#include <chrono>
#include <cstddef>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"

// The numbers are the places of the rows of Demo().
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::testing::Expect;
using solibre::toolkit::detail::SidebarKey;
using solibre::toolkit::detail::SidebarRowKind;
using solibre::toolkit::detail::SidebarRows;
using solibre::toolkit::detail::SidebarRowSpec;

SidebarRowSpec Page(std::string title, std::vector<std::string> words = {}) {
  return {.kind = SidebarRowKind::kPage,
          .title = std::move(title),
          .keywords = std::move(words)};
}

SidebarRowSpec Header(std::string title) {
  return {.kind = SidebarRowKind::kHeader,
          .title = std::move(title),
          .keywords = {}};
}

SidebarRowSpec Child(std::string title, std::vector<std::string> words = {}) {
  return {.kind = SidebarRowKind::kChild,
          .title = std::move(title),
          .keywords = std::move(words)};
}

// Two headers over three page rows, the second with two children:
// 0 Content, 1 Text, 2 Controls (3 Checkbox, 4 Radio group), 5 Window,
// 6 Sidebar.
SidebarRows Demo() {
  SidebarRows rows;
  rows.Set({Header("Content"), Page("Text", {"font"}),
            Page("Controls", {"buttons"}), Child("Checkbox"),
            Child("Radio group", {"options"}), Header("Window"),
            Page("Sidebar")});
  return rows;
}

std::vector<std::size_t> ShownRows(const SidebarRows &rows) {
  std::vector<std::size_t> shown;
  for (std::size_t row = 0; row < rows.Rows().size(); ++row) {
    if (rows.Shown(row)) {
      shown.push_back(row);
    }
  }
  return shown;
}

using Places = std::vector<std::size_t>;

void TestRowsStartCollapsedAndAParentShowsItsChildrenWhenExpanded() {
  SidebarRows rows = Demo();
  Expect(rows.HasChildren(2));
  Expect(!rows.HasChildren(1));
  Expect(!rows.HasChildren(3));
  Expect(rows.ParentOf(3) == std::optional<std::size_t>(2));
  Expect(rows.ParentOf(4) == std::optional<std::size_t>(2));
  Expect(!rows.ParentOf(1));
  Expect(ShownRows(rows) == (Places{0, 1, 2, 5, 6}));
  rows.SetExpanded(2, true);
  Expect(rows.Expanded(2) && rows.ExpandedByUser(2));
  Expect(ShownRows(rows) == (Places{0, 1, 2, 3, 4, 5, 6}));
  rows.SetExpanded(1, true);
  Expect(!rows.Expanded(1));
  rows.SetExpanded(2, false);
  Expect(ShownRows(rows) == (Places{0, 1, 2, 5, 6}));
}

void TestToggleFlipsTheExpansionTheUserLeftAndNothingOnARowWithNoChildren() {
  SidebarRows rows = Demo();
  rows.Toggle(2);
  Expect(rows.ExpandedByUser(2));
  rows.Toggle(2);
  Expect(!rows.ExpandedByUser(2));
  rows.Toggle(1);
  Expect(!rows.ExpandedByUser(1));
}

void TestToggleDoesNothingWhileSearching() {
  SidebarRows rows = Demo();
  rows.SetExpanded(2, true);
  rows.SetSearch("check");
  rows.Toggle(2);
  Expect(rows.ExpandedByUser(2));
}

void TestLeftOnAParentWhileSearchingLeavesItsExpansion() {
  SidebarRows rows = Demo();
  rows.SetExpanded(2, true);
  rows.SetSearch("check");
  Expect(rows.Select(2));
  Expect(!rows.Move(SidebarKey::kLeft));
  Expect(rows.ExpandedByUser(2));
  rows.SetSearch("");
  Expect(ShownRows(rows) == (Places{0, 1, 2, 3, 4, 5, 6}));
}

void TestSettingRowsKeepsTheExpansionOfARowThatStays() {
  SidebarRows rows = Demo();
  rows.SetExpanded(2, true);
  rows.Set({Page("Text"), Page("Controls"), Child("Checkbox")});
  Expect(!rows.Expanded(1));
  rows.Set({Page("Text"), Page("Controls"), Child("Checkbox")});
  rows.SetExpanded(1, true);
  rows.Set({Page("Text"), Page("Controls"), Child("Checkbox"), Child("Radio")});
  Expect(rows.Expanded(1));
  Expect(ShownRows(rows) == (Places{0, 1, 2, 3}));
}

void TestASearchShowsTheMatchingRowsTheirParentsAndTheirHeaders() {
  SidebarRows rows = Demo();
  rows.SetSearch("radio");
  // The matching child, its parent expanded, and the header over them.
  Expect(ShownRows(rows) == (Places{0, 2, 4}));
  Expect(rows.Expanded(2));
  Expect(!rows.ExpandedByUser(2));
  rows.SetSearch("TEXT");
  Expect(ShownRows(rows) == (Places{0, 1}));
  rows.SetSearch("sidebar");
  Expect(ShownRows(rows) == (Places{5, 6}));
  rows.SetSearch("buttons");
  Expect(ShownRows(rows) == (Places{0, 2}));
}

void TestASearchThatMatchesNothingShowsNoRow() {
  SidebarRows rows = Demo();
  rows.SetSearch("zzz");
  Expect(ShownRows(rows).empty());
  Expect(!rows.AnyShown());
  // A header's own title matches no row.
  rows.SetSearch("window");
  Expect(!rows.AnyShown());
}

void TestEmptyTextShowsEveryRowAgainWithTheExpansionItHad() {
  SidebarRows rows = Demo();
  rows.SetExpanded(2, true);
  rows.SetSearch("sidebar");
  Expect(rows.AnyShown());
  Expect(ShownRows(rows) == (Places{5, 6}));
  rows.SetSearch("");
  Expect(ShownRows(rows) == (Places{0, 1, 2, 3, 4, 5, 6}));
  Expect(rows.Search().empty());
}

void TestTheFirstShownRowIsAPageOrChildRowAndTheFirstMatchMatches() {
  SidebarRows rows = Demo();
  Expect(rows.FirstShownSelectable() == std::optional<std::size_t>(1));
  Expect(rows.FirstMatching() == std::optional<std::size_t>(1));
  rows.SetSearch("radio");
  // The parent shows but does not match.
  Expect(rows.FirstShownSelectable() == std::optional<std::size_t>(2));
  Expect(rows.FirstMatching() == std::optional<std::size_t>(4));
  rows.SetSearch("zzz");
  Expect(!rows.FirstShownSelectable());
  Expect(!rows.FirstMatching());
}

void TestSelectingAPageRowSelectsItAndGivesItTheRingAndTheFill() {
  SidebarRows rows = Demo();
  Expect(!rows.Selected());
  Expect(!rows.Filled());
  // With none selected the ring is on the first page row.
  Expect(rows.Ring() == std::optional<std::size_t>(1));
  Expect(rows.Select(2));
  Expect(rows.Selected() == std::optional<std::size_t>(2));
  Expect(rows.Ring() == std::optional<std::size_t>(2));
  Expect(rows.Filled() == std::optional<std::size_t>(2));
  Expect(rows.Select(std::nullopt));
  Expect(!rows.Selected());
}

void TestAHeaderOrAPlacePastTheLastRowCannotBeSelected() {
  SidebarRows rows = Demo();
  Expect(rows.Select(1));
  Expect(!rows.Select(0));
  Expect(!rows.Select(5));
  Expect(!rows.Select(7));
  Expect(rows.Selected() == std::optional<std::size_t>(1));
}

void TestSelectingAChildExpandsItsParent() {
  SidebarRows rows = Demo();
  Expect(rows.Select(4));
  Expect(rows.ExpandedByUser(2));
  Expect(rows.Shown(4));
  Expect(rows.Filled() == std::optional<std::size_t>(4));
}

void TestCollapsingAParentOfTheSelectedChildKeepsTheSelectionAndFillsTheParent() {
  SidebarRows rows = Demo();
  Expect(rows.Select(4));
  rows.SetExpanded(2, false);
  Expect(rows.Selected() == std::optional<std::size_t>(4));
  Expect(!rows.Shown(4));
  Expect(rows.Filled() == std::optional<std::size_t>(2));
  // The focus ring goes to the parent too (R5).
  Expect(rows.Ring() == std::optional<std::size_t>(2));
}

void TestARowThatASearchHidesStaysSelectedButIsNotFilled() {
  SidebarRows rows = Demo();
  Expect(rows.Select(1));
  rows.SetSearch("radio");
  Expect(rows.Selected() == std::optional<std::size_t>(1));
  Expect(!rows.Filled());
  Expect(rows.Ring() == std::optional<std::size_t>(2));
  rows.SetSearch("");
  Expect(rows.Filled() == std::optional<std::size_t>(1));
}

void TestSettingTheRowsClearsTheSelection() {
  SidebarRows rows = Demo();
  Expect(rows.Select(2));
  rows.Set({Page("Text"), Page("Controls")});
  Expect(!rows.Selected());
  Expect(rows.Ring() == std::optional<std::size_t>(0));
}

void TestFromNoneDownGoesToTheFirstRowAndUpToTheLast() {
  SidebarRows rows = Demo();
  Expect(rows.Move(SidebarKey::kDown) == std::optional<std::size_t>(1));
  Expect(rows.Ring() == std::optional<std::size_t>(1));
  SidebarRows other = Demo();
  Expect(other.Move(SidebarKey::kUp) == std::optional<std::size_t>(6));
  Expect(other.Ring() == std::optional<std::size_t>(6));
}

void TestUpAndDownStopAtTheEndsAndSkipTheHeaders() {
  SidebarRows rows = Demo();
  Expect(rows.Select(1));
  Expect(!rows.Move(SidebarKey::kUp));
  Expect(rows.Ring() == std::optional<std::size_t>(1));
  Expect(rows.Move(SidebarKey::kDown) == std::optional<std::size_t>(2));
  Expect(rows.Move(SidebarKey::kDown) == std::optional<std::size_t>(6));
  Expect(!rows.Move(SidebarKey::kDown));
  Expect(rows.Move(SidebarKey::kUp) == std::optional<std::size_t>(2));
}

void TestHomeAndEndGoToTheFirstAndLastShownRow() {
  SidebarRows rows = Demo();
  rows.SetExpanded(2, true);
  Expect(rows.Select(3));
  Expect(rows.Move(SidebarKey::kHome) == std::optional<std::size_t>(1));
  Expect(rows.Move(SidebarKey::kEnd) == std::optional<std::size_t>(6));
}

void TestAMoveDoesNotSelectAndTheNextMoveStartsFromTheRing() {
  SidebarRows rows = Demo();
  Expect(rows.Select(1));
  Expect(rows.Move(SidebarKey::kDown) == std::optional<std::size_t>(2));
  Expect(rows.Selected() == std::optional<std::size_t>(1));
  // From the ring, not from the selected row.
  Expect(rows.Move(SidebarKey::kDown) == std::optional<std::size_t>(6));
}

void TestARowAChildIsAStopOnlyWhileItsParentIsExpanded() {
  SidebarRows rows = Demo();
  Expect(rows.Select(2));
  Expect(rows.Move(SidebarKey::kDown) == std::optional<std::size_t>(6));
  rows.SetExpanded(2, true);
  Expect(rows.Select(2));
  Expect(rows.Move(SidebarKey::kDown) == std::optional<std::size_t>(3));
}

void TestRightExpandsACollapsedParentAndLeftCollapsesAnExpandedOne() {
  SidebarRows rows = Demo();
  Expect(rows.Select(2));
  Expect(!rows.Move(SidebarKey::kLeft));
  Expect(!rows.ExpandedByUser(2));
  Expect(!rows.Move(SidebarKey::kRight));
  Expect(rows.ExpandedByUser(2));
  Expect(!rows.Move(SidebarKey::kRight));
  Expect(!rows.Move(SidebarKey::kLeft));
  Expect(!rows.ExpandedByUser(2));
  Expect(rows.Select(1));
  Expect(!rows.Move(SidebarKey::kRight));
  Expect(!rows.ExpandedByUser(1));
}

void TestLeftOnAChildMovesToItsParent() {
  SidebarRows rows = Demo();
  Expect(rows.Select(4));
  Expect(rows.Move(SidebarKey::kLeft) == std::optional<std::size_t>(2));
  Expect(rows.Ring() == std::optional<std::size_t>(2));
  Expect(rows.Selected() == std::optional<std::size_t>(4));
}

void TestOnlyTheShownRowsAreStops() {
  SidebarRows rows = Demo();
  rows.SetSearch("radio");
  Expect(rows.Move(SidebarKey::kHome) == std::optional<std::size_t>(2));
  Expect(rows.Move(SidebarKey::kDown) == std::optional<std::size_t>(4));
  Expect(!rows.Move(SidebarKey::kDown));
  rows.SetSearch("zzz");
  Expect(!rows.Move(SidebarKey::kDown));
  Expect(!rows.Move(SidebarKey::kEnd));
}

// 512 rows, as many as a list holds (Q5): a header over 255 parents of one
// child each, the search and the keys on them within a turn.
void TestFiveHundredAndTwelveRowsAreSearchedWithinATurn() {
  std::vector<SidebarRowSpec> specs{Header("All")};
  for (std::size_t page = 0; page < 255; ++page) {
    specs.push_back(Page("Page " + std::to_string(page), {"keyword"}));
    specs.push_back(Child("Child " + std::to_string(page)));
  }
  specs.push_back(Page("Last"));
  SidebarRows rows;
  rows.Set(std::move(specs));
  Expect(rows.Rows().size() == 512);
  const auto start = std::chrono::steady_clock::now();
  for (const std::string text : {"child 25", "zzz", "KEYWORD", "last", ""}) {
    rows.SetSearch(text);
    Expect(rows.AnyShown() == (text != "zzz"));
    Expect(!rows.Move(SidebarKey::kEnd) == (text == "zzz"));
    Expect(ShownRows(rows).empty() == (text == "zzz"));
  }
  Expect(std::chrono::steady_clock::now() - start <
         std::chrono::milliseconds(500));
}

void TestAMatchIsTheTitleOrAKeywordWithoutAsciiCase() {
  const SidebarRowSpec row = Page("Controls", {"Checkbox", "radio"});
  Expect(SidebarRows::Matches(row, "ontro"));
  Expect(SidebarRows::Matches(row, "CONTROLS"));
  Expect(SidebarRows::Matches(row, "check"));
  Expect(SidebarRows::Matches(row, "RADIO"));
  Expect(!SidebarRows::Matches(row, "text"));
  Expect(SidebarRows::Matches(row, ""));
}

void TestANonAsciiLetterMatchesOnlyItself() {
  const SidebarRowSpec row = Page("\xC3\x89t\xC3\xA9");
  Expect(SidebarRows::Matches(row, "\xC3\x89t"));
  Expect(!SidebarRows::Matches(row, "\xC3\xA9T"));
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestAMatchIsTheTitleOrAKeywordWithoutAsciiCase();
  TestANonAsciiLetterMatchesOnlyItself();
  TestRowsStartCollapsedAndAParentShowsItsChildrenWhenExpanded();
  TestToggleFlipsTheExpansionTheUserLeftAndNothingOnARowWithNoChildren();
  TestToggleDoesNothingWhileSearching();
  TestLeftOnAParentWhileSearchingLeavesItsExpansion();
  TestSettingRowsKeepsTheExpansionOfARowThatStays();
  TestASearchShowsTheMatchingRowsTheirParentsAndTheirHeaders();
  TestASearchThatMatchesNothingShowsNoRow();
  TestEmptyTextShowsEveryRowAgainWithTheExpansionItHad();
  TestTheFirstShownRowIsAPageOrChildRowAndTheFirstMatchMatches();
  TestSelectingAPageRowSelectsItAndGivesItTheRingAndTheFill();
  TestAHeaderOrAPlacePastTheLastRowCannotBeSelected();
  TestSelectingAChildExpandsItsParent();
  TestCollapsingAParentOfTheSelectedChildKeepsTheSelectionAndFillsTheParent();
  TestARowThatASearchHidesStaysSelectedButIsNotFilled();
  TestSettingTheRowsClearsTheSelection();
  TestFromNoneDownGoesToTheFirstRowAndUpToTheLast();
  TestUpAndDownStopAtTheEndsAndSkipTheHeaders();
  TestHomeAndEndGoToTheFirstAndLastShownRow();
  TestAMoveDoesNotSelectAndTheNextMoveStartsFromTheRing();
  TestARowAChildIsAStopOnlyWhileItsParentIsExpanded();
  TestRightExpandsACollapsedParentAndLeftCollapsesAnExpandedOne();
  TestLeftOnAChildMovesToItsParent();
  TestOnlyTheShownRowsAreStops();
  TestFiveHundredAndTwelveRowsAreSearchedWithinATurn();
  return check_status();
}
