// Covers: files-app R8, R14, R16, R17, R20, R21, R22, R24, R27, R30
//
// What a window's browser keeps beside its folder: its sort, hidden setting
// and filter, its own refresh, type-ahead and paging, the path bar's crumbs,
// the counts of folders, the pinned folders and the Trash.
#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../render/fakes.h"
#include "browse/core/browser.h"
#include "browse/core/files_ports.h"
#include "browse/core/listing.h"
#include "browse/core/places.h"

// The times, rows and counts are the spec's own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::files::Browser;
using solibre::files::Column;
using solibre::files::Crumb;
using solibre::files::Entry;
// jscpd:ignore-start (the usings of a test program)
using solibre::files::Kind;
using solibre::files::PlacesOf;
using solibre::files::SidebarButton;
using solibre::files::testing::FakeClock;
using solibre::files::testing::FakeFolders;
using solibre::files::testing::Numbered;
using solibre::testing::Expect;
// jscpd:ignore-end

const std::string kHome = "/users/user";
const std::string kTrash = kHome + "/library/trash";

using Names = std::vector<std::string>;

Entry Folder(std::string name) {
  return {.name = std::move(name), .kind = Kind::kFolder};
}
Entry Document(std::string name, std::uint64_t size = 1) {
  return {.name = std::move(name), .kind = Kind::kDocument, .size = size};
}

// Home holds, in the list's order: the folders big, docs, empty and locked
// (rows 0 to 3), then a.png, Apple.md, b.txt and banana.txt (rows 4 to 7); and
// `.hidden` and the folder `.cfg`, which are hidden.
class Tree final : public FakeFolders {
 public:
  Tree() {
    Set(kHome, {Document("banana.txt", 30), Folder("docs"),
                Document("b.txt", 5), Document(".hidden"), Folder("big"),
                Document("Apple.md", 20), Folder("locked"), Folder("empty"),
                Document("a.png", 10), Folder(".cfg")});
    Set(kHome + "/docs", {Document("x"), Document("y"), Document(".h")});
    Set(kHome + "/docs/deep", {Document("z")});
    Set(kHome + "/big", Numbered(10001));
    Set(kHome + "/empty", {});
    Fail(kHome + "/locked", EACCES);
    Set(kHome + "/only-hidden", {Document(".a"), Document(".b")});
  }

  // NOLINTNEXTLINE(misc-non-private-member-variables-in-classes)
  FakeClock clock;
};

constexpr std::size_t kBig = 0;
constexpr std::size_t kDocs = 1;
constexpr std::size_t kEmpty = 2;
constexpr std::size_t kLocked = 3;
constexpr std::size_t kAPng = 4;
constexpr std::size_t kBTxt = 6;
constexpr std::size_t kBanana = 7;

Browser Open(Tree &tree) { return {PlacesOf(kHome), tree, tree.clock}; }

Names NamesOf(const Browser &browser) {
  Names names;
  const auto shown = browser.Shown();
  for (std::size_t at = 0; at < shown->Size(); ++at) {
    names.push_back(shown->RowAt(at).name);
  }
  return names;
}

std::optional<std::string> SelectedName(const Browser &browser) {
  const auto row = browser.SelectedRow();
  if (!row) {
    return std::nullopt;
  }
  return browser.Shown()->RowAt(*row).name;
}

using Selected = std::optional<std::string>;

// --- Options (R21, R22, R24, R30) ---

void TestANewBrowserShowsNoHiddenEntryAndSortsByNameAscending() {
  Tree tree;

  const Browser browser = Open(tree);

  Expect(browser.Options().column == Column::kName);
  Expect(!browser.Options().descending);
  Expect(!browser.Options().hidden);
  Expect(browser.Options().filter.empty());
  Expect(NamesOf(browser) == Names{"big", "docs", "empty", "locked", "a.png",
                                   "Apple.md", "b.txt", "banana.txt"});
}

void TestAClickOnAHeaderSortsAndAnotherOnTheSameColumnReverses() {
  Tree tree;
  Browser browser = Open(tree);

  browser.SortBy(Column::kSize);
  const Names ascending = NamesOf(browser);
  browser.SortBy(Column::kSize);

  Expect(ascending == Names{"big", "docs", "empty", "locked", "b.txt", "a.png",
                            "Apple.md", "banana.txt"});
  Expect(browser.Options().column == Column::kSize);
  Expect(browser.Options().descending);
  Expect(NamesOf(browser) == Names{"locked", "empty", "docs", "big",
                                   "banana.txt", "Apple.md", "a.png", "b.txt"});
  browser.SortBy(Column::kName);
  Expect(browser.Options().column == Column::kName);
  Expect(!browser.Options().descending);
}

void TestSortingKeepsTheSelectedEntrySelected() {
  Tree tree;
  Browser browser = Open(tree);
  browser.Click(kBanana, 1);

  browser.SortBy(Column::kSize);

  Expect(SelectedName(browser) == Selected("banana.txt"));
  Expect(browser.SelectedRow() == std::optional<std::size_t>(7));
  browser.SortBy(Column::kSize);
  Expect(SelectedName(browser) == Selected("banana.txt"));
}

void TestSortingReadsNothingAgain() {
  Tree tree;
  Browser browser = Open(tree);

  browser.SortBy(Column::kKind);
  browser.SetHidden(true);
  browser.SetFilter("a");

  Expect(tree.reads.size() == 1);
}

void TestShowingHiddenEntriesAddsThemAndKeepsTheSelection() {
  Tree tree;
  Browser browser = Open(tree);
  browser.Click(kAPng, 1);

  browser.SetHidden(true);

  Expect(NamesOf(browser) == Names{".cfg", "big", "docs", "empty", "locked",
                                   ".hidden", "a.png", "Apple.md", "b.txt",
                                   "banana.txt"});
  Expect(SelectedName(browser) == Selected("a.png"));
}

void TestLeavingHiddenEntriesOutDeselectsAHiddenOneSelected() {
  Tree tree;
  Browser browser = Open(tree);
  browser.SetHidden(true);
  browser.Click(0, 1);
  Expect(SelectedName(browser) == Selected(".cfg"));

  browser.SetHidden(false);

  Expect(!browser.SelectedRow());
  Expect(!browser.Options().hidden);
}

void TestAFilterNarrowsTheRowsAndDropsASelectionItLeavesOut() {
  Tree tree;
  Browser browser = Open(tree);
  browser.Click(kBTxt, 1);

  browser.SetFilter("AN");

  Expect(NamesOf(browser) == Names{"banana.txt"});
  Expect(!browser.SelectedRow());
  browser.Click(0, 1);
  browser.SetFilter("ana");
  Expect(SelectedName(browser) == Selected("banana.txt"));
}

void TestAFilterWithNoMatchShowsNoItemsMatch() {
  Tree tree;
  Browser browser = Open(tree);

  browser.SetFilter("zzz");

  Expect(browser.Message() == "No items match");
  Expect(browser.Shown()->Size() == 0);
  browser.SetFilter("");
  Expect(browser.Message().empty());
}

void TestAnEmptyFolderAndOneOfOnlyHiddenEntriesGiveTheEmptyMessage() {
  Tree tree;
  Browser browser = Open(tree);

  browser.ShowFolder(kHome + "/empty");
  Expect(browser.Message() == "This folder is empty");
  browser.ShowFolder(kHome + "/only-hidden");
  Expect(browser.Message() == "This folder is empty");
  browser.SetHidden(true);
  Expect(browser.Message().empty());
}

void TestAChangeOfFolderEmptiesTheFilterButKeepsSortAndHidden() {
  Tree tree;
  Browser browser = Open(tree);
  browser.SortBy(Column::kSize);
  browser.SetHidden(true);
  browser.SetFilter("d");

  browser.ShowFolder(kHome + "/docs");
  Expect(browser.Options().filter.empty());
  browser.SetFilter("x");
  browser.Back();
  Expect(browser.Options().filter.empty());
  browser.SetFilter("x");
  browser.Forward();
  Expect(browser.Options().filter.empty());

  Expect(browser.Options().column == Column::kSize);
  Expect(browser.Options().hidden);
}

// --- Own refresh ---

void TestReloadReadsTheFolderAgainKeepingTheOptionsAndHistory() {
  Tree tree;
  Browser browser = Open(tree);
  browser.ShowFolder(kHome + "/docs");
  browser.SortBy(Column::kSize);
  tree.Set(kHome + "/docs", {Document("x"), Document("new")});

  browser.Reload();

  Expect(tree.reads.size() == 3);
  Expect(NamesOf(browser) == Names{"new", "x"});
  Expect(browser.Options().column == Column::kSize);
  Expect(browser.Path() == kHome + "/docs");
  Expect(browser.CanGoBack());
  Expect(!browser.CanGoForward());
}

void TestReloadSelectsTheNamedEntryElseKeepsTheSelectionByNameElseNone() {
  Tree tree;
  Browser browser = Open(tree);
  browser.Click(kBTxt, 1);
  tree.Set(kHome, {Document("b.txt"), Document("c.txt"), Document("a.txt")});

  browser.Reload();
  Expect(SelectedName(browser) == Selected("b.txt"));
  browser.Reload(std::string("c.txt"));
  Expect(SelectedName(browser) == Selected("c.txt"));
  tree.Set(kHome, {Document("a.txt")});
  browser.Reload();
  Expect(!browser.SelectedRow());
}

void TestReloadNeverSelectsAnEntryThatIsNotAmongTheRows() {
  Tree tree;
  Browser browser = Open(tree);
  browser.SetFilter("b.t");

  browser.Reload(std::string("a.png"));
  Expect(!browser.SelectedRow());
  browser.Reload(std::string(".hidden"));
  Expect(!browser.SelectedRow());
  browser.Reload(std::string("b.txt"));
  Expect(SelectedName(browser) == Selected("b.txt"));
}

void TestReloadOfAFolderThatCantBeReadGivesItsMessage() {
  Tree tree;
  Browser browser = Open(tree);

  tree.Fail(kHome, EACCES);
  browser.Reload();

  Expect(browser.Message() == "This folder can't be opened: Permission denied");
  Expect(browser.Shown()->Size() == 0);
}

// --- Type-ahead and paging (R16, R17) ---

void TestTypeAheadSelectsTheFirstRowStartingWithTheSearchWithoutAsciiCase() {
  Tree tree;
  Browser browser = Open(tree);

  Expect(browser.TypeAhead("a"));
  Expect(SelectedName(browser) == Selected("a.png"));
  Expect(browser.TypeAhead("P"));
  Expect(SelectedName(browser) == Selected("Apple.md"));
}

void TestTheSearchStartsAgainAfterASecondByTheClock() {
  Tree tree;
  Browser browser = Open(tree);
  browser.TypeAhead("a");

  tree.clock.steady += 999;
  Expect(!browser.TypeAhead("b"));
  Expect(SelectedName(browser) == Selected("a.png"));

  tree.clock.steady += 1000;
  Expect(browser.TypeAhead("b"));
  Expect(SelectedName(browser) == Selected("big"));
}

void TestTypeAheadWithNoMatchKeepsTheSelection() {
  Tree tree;
  Browser browser = Open(tree);
  browser.Click(kBTxt, 1);

  Expect(!browser.TypeAhead("q"));

  Expect(SelectedName(browser) == Selected("b.txt"));
}

void TestTypeAheadSkipsHiddenEntriesAndFoldsOnlyAscii() {
  Tree tree;
  tree.Set(kHome, {Document("\xC3\xA9t\xC3\xA9"), Document(".hid"),
                   Document("\xC3\x89z")});
  Browser browser = Open(tree);

  Expect(!browser.TypeAhead("."));
  tree.clock.steady += 1000;
  Expect(browser.TypeAhead("\xC3\x89"));
  Expect(SelectedName(browser) == Selected("\xC3\x89z"));
  // A lower case `é` doesn't find the upper case `É`: only ASCII is folded.
  tree.clock.steady += 1000;
  Expect(!browser.TypeAhead("\xC3\xA9z"));
}

void TestTheSearchStartsAgainInAnotherFolder() {
  Tree tree;
  Browser browser = Open(tree);
  browser.TypeAhead("a");

  browser.ShowFolder(kHome + "/docs");

  Expect(browser.TypeAhead("y"));
  Expect(SelectedName(browser) == Selected("y"));
}

void TestHomeAndEndSelectTheFirstAndLastRows() {
  Tree tree;
  Browser browser = Open(tree);

  Expect(browser.Last());
  Expect(browser.SelectedRow() == std::optional<std::size_t>(kBanana));
  Expect(!browser.Last());
  Expect(browser.First());
  Expect(browser.SelectedRow() == std::optional<std::size_t>(kBig));
  Expect(!browser.First());
}

void TestPageDownAndUpMoveByTheRowsAndStopAtTheEnds() {
  Tree tree;
  Browser browser = Open(tree);

  Expect(browser.PageDown(3));
  Expect(browser.SelectedRow() == std::optional<std::size_t>(0));
  Expect(browser.PageDown(3));
  Expect(browser.SelectedRow() == std::optional<std::size_t>(3));
  Expect(browser.PageDown(3));
  Expect(browser.SelectedRow() == std::optional<std::size_t>(6));
  Expect(browser.PageDown(3));
  Expect(browser.SelectedRow() == std::optional<std::size_t>(7));
  Expect(!browser.PageDown(3));
  Expect(browser.PageUp(3));
  Expect(browser.SelectedRow() == std::optional<std::size_t>(4));
  Expect(browser.PageUp(10));
  Expect(browser.SelectedRow() == std::optional<std::size_t>(0));
  Expect(!browser.PageUp(10));
}

void TestPageUpWithNoSelectionTakesTheLastRow() {
  Tree tree;
  Browser browser = Open(tree);

  Expect(browser.PageUp(3));

  Expect(browser.SelectedRow() == std::optional<std::size_t>(kBanana));
}

void TestAPageIsAtLeastOneRow() {
  Tree tree;
  Browser browser = Open(tree);
  browser.Click(kDocs, 1);

  Expect(browser.PageDown(0));
  Expect(browser.SelectedRow() == std::optional<std::size_t>(kEmpty));
  Expect(browser.PageUp(0));
  Expect(browser.SelectedRow() == std::optional<std::size_t>(kDocs));
}

void TestTheKeysNeverSelectTheRowOfMoreItems() {
  Tree tree;
  Browser browser = Open(tree);
  browser.ShowFolder(kHome + "/big");

  Expect(browser.Last());
  Expect(browser.SelectedRow() == std::optional<std::size_t>(9999));
  Expect(!browser.PageDown(50));
  Expect(browser.First());
  Expect(browser.PageDown(100000));
  Expect(browser.SelectedRow() == std::optional<std::size_t>(9999));
}

void TestTheKeysDoNothingWithNoRows() {
  Tree tree;
  Browser browser = Open(tree);
  browser.ShowFolder(kHome + "/empty");

  Expect(!browser.First());
  Expect(!browser.Last());
  Expect(!browser.PageUp(3));
  Expect(!browser.PageDown(3));
  Expect(!browser.TypeAhead("a"));
}

// --- Crumbs (R14) ---

std::vector<std::string> Labels(const std::vector<Crumb> &crumbs) {
  std::vector<std::string> labels;
  labels.reserve(crumbs.size());
  for (const Crumb &crumb : crumbs) {
    labels.push_back(crumb.label);
  }
  return labels;
}

void TestTheHomeFolderIsOneCrumb() {
  Tree tree;
  const Browser browser = Open(tree);

  const std::vector<Crumb> crumbs = browser.Crumbs();

  Expect(crumbs.size() == 1);
  Expect(crumbs.at(0).label == "Home");
  Expect(crumbs.at(0).folder == kHome);
}

void TestAFolderBelowHomeHasACrumbForEachFolderFromHome() {
  Tree tree;
  Browser browser = Open(tree);
  browser.ShowFolder(kHome + "/docs/deep");

  const std::vector<Crumb> crumbs = browser.Crumbs();

  Expect(Labels(crumbs) == Names{"Home", "docs", "deep"});
  Expect(crumbs.at(1).folder == kHome + "/docs");
  Expect(crumbs.at(2).folder == kHome + "/docs/deep");
}

void TestFourCrumbsAreAllShownAndMoreAreCutToTheFirstAnEllipsisAndTheLastThree() {
  Tree tree;
  tree.Set(kHome + "/a/b/c", {});
  tree.Set(kHome + "/a/b/c/d", {});
  Browser browser = Open(tree);

  browser.ShowFolder(kHome + "/a/b/c");
  Expect(Labels(browser.Crumbs()) == Names{"Home", "a", "b", "c"});

  browser.ShowFolder(kHome + "/a/b/c/d");
  const std::vector<Crumb> crumbs = browser.Crumbs();
  Expect(Labels(crumbs) == Names{"Home", "\xE2\x80\xA6", "b", "c", "d"});
  Expect(crumbs.at(0).folder == kHome);
  Expect(crumbs.at(1).folder.empty());
  Expect(crumbs.at(2).folder == kHome + "/a/b");
  Expect(crumbs.at(4).folder == kHome + "/a/b/c/d");
}

void TestACrumbIsNamedLikeATitleAndAFolderOfBadBytesIsNotLost() {
  Tree tree;
  const std::string long_name(200, 'n');
  tree.Set(kHome + "/" + long_name, {});
  tree.Set(kHome + "/bad\xFF", {});
  Browser browser = Open(tree);

  browser.ShowFolder(kHome + "/" + long_name);
  Expect(browser.Crumbs().at(1).label ==
         std::string(125, 'n') + "\xE2\x80\xA6");
  browser.ShowFolder(kHome + "/bad\xFF");
  Expect(browser.Crumbs().at(1).label == "bad\xEF\xBF\xBD");
  Expect(browser.Crumbs().at(1).folder == kHome + "/bad\xFF");
}

void TestTheTrashStartsTheCrumbsInPlaceOfHome() {
  Tree tree;
  tree.Set(kTrash + "/items", {Folder("f")});
  tree.Set(kTrash + "/items/f", {});
  Browser browser = Open(tree);

  browser.ShowFolder(kTrash);
  Expect(Labels(browser.Crumbs()) == Names{"Trash"});
  Expect(browser.Crumbs().at(0).folder == kTrash + "/items");
  browser.ShowFolder(kTrash + "/items/f");
  Expect(Labels(browser.Crumbs()) == Names{"Trash", "f"});
}

// --- Counts (R27) ---

void TestAFolderRowsSizeIsItsEntriesWithoutHiddenOnes() {
  Tree tree;
  Browser browser = Open(tree);

  Expect(browser.CountText(kDocs) == "2 items");
  Expect(browser.CountText(kEmpty) == "0 items");
  Expect(browser.CountText(kBig) == "10,000+ items");
  Expect(browser.CountText(kLocked) == "\xE2\x80\x94");
}

void TestOneEntryIsOneItem() {
  Tree tree;
  tree.Set(kHome + "/one", {Document("x")});
  tree.Set(kHome, {Folder("one")});
  Browser browser = Open(tree);

  Expect(browser.CountText(0) == "1 item");
}

void TestTheCountsHiddenEntriesWhenTheyAreShown() {
  Tree tree;
  Browser browser = Open(tree);
  browser.SetHidden(true);

  Expect(browser.CountText(2) == "3 items");
}

void TestAFolderIsCountedOncePerReadAndSetting() {
  Tree tree;
  Browser browser = Open(tree);

  static_cast<void>(browser.CountText(kDocs));
  static_cast<void>(browser.CountText(kDocs));
  Expect(tree.counts.size() == 1);
  browser.SetHidden(true);
  static_cast<void>(browser.CountText(kDocs));
  static_cast<void>(browser.CountText(kDocs));
  Expect(tree.counts.size() == 2);
  browser.Reload();
  static_cast<void>(browser.CountText(kDocs));
  Expect(tree.counts.size() == 3);
  browser.SortBy(Column::kSize);
  static_cast<void>(browser.CountText(0));
  Expect(tree.counts.size() == 4);
}

void TestARowThatIsNoFolderHasNoCount() {
  Tree tree;
  Browser browser = Open(tree);

  Expect(browser.CountText(kAPng).empty());
  Expect(browser.CountText(99).empty());
  Expect(tree.counts.empty());
}

// --- Following and leaving (R20) ---

void TestARenamedFolderIsFollowedByTheShownFolderAndTheHistory() {
  Tree tree;
  Browser browser = Open(tree);
  browser.ShowFolder(kHome + "/docs");
  browser.ShowFolder(kHome + "/docs/deep");
  const std::size_t reads = tree.reads.size();

  browser.Follow(kHome + "/docs", kHome + "/papers");

  Expect(browser.Path() == kHome + "/papers/deep");
  browser.Back();
  Expect(browser.Path() == kHome + "/papers");
  browser.Back();
  Expect(browser.Path() == kHome);
  Expect(tree.reads.size() == reads + 2);
}

void TestFollowLeavesAFolderThatOnlySharesAPrefixAlone() {
  Tree tree;
  tree.Set(kHome + "/docs-old", {});
  Browser browser = Open(tree);
  browser.ShowFolder(kHome + "/docs-old");

  browser.Follow(kHome + "/docs", kHome + "/papers");

  Expect(browser.Path() == kHome + "/docs-old");
}

void TestAFolderMovedToTheTrashSendsAWindowInItToTheFolderItWasIn() {
  Tree tree;
  Browser browser = Open(tree);
  browser.ShowFolder(kHome + "/docs");
  browser.ShowFolder(kHome + "/docs/deep");
  tree.Set(kHome, {Document("a.txt")});

  browser.Leave(kHome + "/docs", kHome);

  Expect(browser.Path() == kHome);
  Expect(NamesOf(browser) == Names{"a.txt"});
  Expect(!browser.SelectedRow());
  browser.Back();
  Expect(browser.Path() == kHome);
}

void TestLeaveDoesNothingToAWindowOutsideTheFolder() {
  Tree tree;
  Browser browser = Open(tree);
  const std::size_t reads = tree.reads.size();

  browser.Leave(kHome + "/docs", kHome);

  Expect(browser.Path() == kHome);
  Expect(tree.reads.size() == reads);
}

// --- The sidebar and the Trash (R8, R19, R20) ---

void TestTheSidebarHasThePlacesThePinsAndTheTrashWhenAsked() {
  Tree tree;
  Browser browser = Open(tree);

  Expect(browser.Sidebar(false).size() == 7);
  browser.SetPins({kHome + "/docs", "/elsewhere"});
  const std::vector<SidebarButton> buttons = browser.Sidebar(true);

  Expect(buttons.size() == 9);
  Expect(buttons.at(7).label == "docs");
  Expect(buttons.at(8).label == "Trash");
}

void TestAPinnedFolderIsShownByShowFolder() {
  Tree tree;
  Browser browser = Open(tree);
  browser.SetPins({kHome + "/docs/deep"});

  Expect(browser.ShowFolder(browser.Sidebar(false).at(7).folder));

  Expect(browser.Path() == kHome + "/docs/deep");
  Expect(browser.Title() == "deep");
  Expect(!browser.Place());
}

void TestTheTrashShowsItsItemsTitledTrash() {
  Tree tree;
  tree.Set(kTrash + "/items", {Folder("f"), Document("a")});
  Browser browser = Open(tree);

  Expect(browser.ShowFolder(browser.Sidebar(true).back().folder));

  Expect(browser.Path() == kTrash + "/items");
  Expect(browser.Title() == "Trash");
  Expect(browser.ShowsTrash());
  Expect(NamesOf(browser) == Names{"f", "a"});
  Expect(!browser.Place());
}

void TestAnEmptyTrashSaysSo() {
  Tree tree;
  tree.Set(kTrash + "/items", {});
  Browser browser = Open(tree);

  browser.ShowFolder(kTrash);

  Expect(browser.Message() == "The Trash is empty");
}

// Covers: files-app R8: the Trash folder isn't made until an entry is moved
// there, and until then the Trash is empty, not unreadable.
void TestATrashFolderNotMadeYetIsEmpty() {
  Tree tree;
  tree.Fail(kTrash + "/items", ENOENT);
  Browser browser = Open(tree);

  browser.ShowFolder(kTrash);

  Expect(browser.Message() == "The Trash is empty");
  Expect(browser.Readable());
}

void TestEveryPathThatShowsTheTrashShowsItsItemsOrTheFolderBelowIt() {
  Tree tree;
  tree.Set(kTrash + "/items", {});
  tree.Set(kTrash + "/items/f", {Document("a")});
  Browser browser = Open(tree);

  browser.ShowFolder(kTrash + "/records");
  Expect(browser.Path() == kTrash + "/items");
  browser.ShowFolder(kTrash + "/records/a.kdl");
  Expect(browser.Path() == kTrash + "/items");
  browser.ShowFolder(kTrash + "/items/f");
  Expect(browser.Path() == kTrash + "/items/f");
  Expect(browser.Title() == "f");
  Expect(browser.ShowsTrash());
  Expect(browser.Message().empty());
}

void TestAFolderOutsideTheTrashShowsNoTrash() {
  Tree tree;
  Browser browser = Open(tree);

  browser.ShowFolder(kHome + "/docs");

  Expect(!browser.ShowsTrash());
  Expect(browser.Message().empty());
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestANewBrowserShowsNoHiddenEntryAndSortsByNameAscending();
  TestAClickOnAHeaderSortsAndAnotherOnTheSameColumnReverses();
  TestSortingKeepsTheSelectedEntrySelected();
  TestSortingReadsNothingAgain();
  TestShowingHiddenEntriesAddsThemAndKeepsTheSelection();
  TestLeavingHiddenEntriesOutDeselectsAHiddenOneSelected();
  TestAFilterNarrowsTheRowsAndDropsASelectionItLeavesOut();
  TestAFilterWithNoMatchShowsNoItemsMatch();
  TestAnEmptyFolderAndOneOfOnlyHiddenEntriesGiveTheEmptyMessage();
  TestAChangeOfFolderEmptiesTheFilterButKeepsSortAndHidden();
  TestReloadReadsTheFolderAgainKeepingTheOptionsAndHistory();
  TestReloadSelectsTheNamedEntryElseKeepsTheSelectionByNameElseNone();
  TestReloadNeverSelectsAnEntryThatIsNotAmongTheRows();
  TestReloadOfAFolderThatCantBeReadGivesItsMessage();
  TestTypeAheadSelectsTheFirstRowStartingWithTheSearchWithoutAsciiCase();
  TestTheSearchStartsAgainAfterASecondByTheClock();
  TestTypeAheadWithNoMatchKeepsTheSelection();
  TestTypeAheadSkipsHiddenEntriesAndFoldsOnlyAscii();
  TestTheSearchStartsAgainInAnotherFolder();
  TestHomeAndEndSelectTheFirstAndLastRows();
  TestPageDownAndUpMoveByTheRowsAndStopAtTheEnds();
  TestPageUpWithNoSelectionTakesTheLastRow();
  TestAPageIsAtLeastOneRow();
  TestTheKeysNeverSelectTheRowOfMoreItems();
  TestTheKeysDoNothingWithNoRows();
  TestTheHomeFolderIsOneCrumb();
  TestAFolderBelowHomeHasACrumbForEachFolderFromHome();
  TestFourCrumbsAreAllShownAndMoreAreCutToTheFirstAnEllipsisAndTheLastThree();
  TestACrumbIsNamedLikeATitleAndAFolderOfBadBytesIsNotLost();
  TestTheTrashStartsTheCrumbsInPlaceOfHome();
  TestATrashFolderNotMadeYetIsEmpty();
  TestAFolderRowsSizeIsItsEntriesWithoutHiddenOnes();
  TestOneEntryIsOneItem();
  TestTheCountsHiddenEntriesWhenTheyAreShown();
  TestAFolderIsCountedOncePerReadAndSetting();
  TestARowThatIsNoFolderHasNoCount();
  TestARenamedFolderIsFollowedByTheShownFolderAndTheHistory();
  TestFollowLeavesAFolderThatOnlySharesAPrefixAlone();
  TestAFolderMovedToTheTrashSendsAWindowInItToTheFolderItWasIn();
  TestLeaveDoesNothingToAWindowOutsideTheFolder();
  TestTheSidebarHasThePlacesThePinsAndTheTrashWhenAsked();
  TestAPinnedFolderIsShownByShowFolder();
  TestTheTrashShowsItsItemsTitledTrash();
  TestAnEmptyTrashSaysSo();
  TestEveryPathThatShowsTheTrashShowsItsItemsOrTheFolderBelowIt();
  TestAFolderOutsideTheTrashShowsNoTrash();
  return check_status();
}
