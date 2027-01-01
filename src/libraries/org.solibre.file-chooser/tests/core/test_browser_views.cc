// Covers: files-app R8, R14, R16, R17, R20, R21, R22, R24, R27, R30;
// file-libraries R6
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

// jscpd:ignore-start (the same includes as the browser header it tests)
#include <solibre/file-chooser/listing.h>
#include <solibre/file-chooser/reach.h>
#include <solibre/file-chooser/sidebar.h>
#include <solibre/file-operations/places.h>
#include <solibre/file-operations/ports.h>
// jscpd:ignore-end
#include <solibre/file-chooser/browser.h>
#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../support/fakes.h"

// The times, rows and counts are the spec's own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::filechooser::Browser;
using solibre::filechooser::Column;
using solibre::filechooser::Crumb;
using solibre::filechooser::Extent;
using solibre::fileoperations::Entry;
// jscpd:ignore-start (the usings of a test program)
using solibre::filechooser::SidebarButton;
using solibre::filechooser::testing::FakeFolders;
using solibre::filechooser::testing::FakeRowSelection;
using solibre::filechooser::testing::kChooser;
using solibre::filechooser::testing::kFiles;
using solibre::filechooser::testing::Numbered;
using solibre::fileoperations::Kind;
using solibre::fileoperations::PlacesOf;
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
  FakeRowSelection selection;
};

constexpr std::size_t kBig = 0;
constexpr std::size_t kDocs = 1;
constexpr std::size_t kEmpty = 2;
constexpr std::size_t kLocked = 3;
constexpr std::size_t kAPng = 4;
constexpr std::size_t kBTxt = 6;
constexpr std::size_t kBanana = 7;

Browser Open(Tree &tree) {
  return {PlacesOf(kHome), tree, tree.selection, kFiles};
}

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

// Covers: file-libraries R17: the sort column and direction are set outright,
// whatever they were, and the selected entry stays selected.
void TestSetSortSetsTheColumnAndTheDirectionOutright() {
  Tree tree;
  Browser browser = Open(tree);
  browser.Click(kBanana, 1);

  browser.SetSort(Column::kSize, true);
  browser.SetSort(Column::kSize, true);

  Expect(browser.Options().column == Column::kSize);
  Expect(browser.Options().descending);
  Expect(SelectedName(browser) == Selected("banana.txt"));
  // The order two clicks on the header give.
  Browser clicked = Open(tree);
  clicked.SortBy(Column::kSize);
  clicked.SortBy(Column::kSize);
  Expect(NamesOf(browser) == NamesOf(clicked));
  browser.SetSort(Column::kName, false);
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

// Every folder of the path has a crumb: the bar shows the first, `…` and the
// last three of more than four itself (toolkit-parts R19).
void TestEveryFolderOfAFarPathHasACrumb() {
  Tree tree;
  tree.Set(kHome + "/a/b/c", {});
  tree.Set(kHome + "/a/b/c/d", {});
  Browser browser = Open(tree);

  browser.ShowFolder(kHome + "/a/b/c");
  Expect(Labels(browser.Crumbs()) == Names{"Home", "a", "b", "c"});

  browser.ShowFolder(kHome + "/a/b/c/d");
  const std::vector<Crumb> crumbs = browser.Crumbs();
  Expect(Labels(crumbs) == Names{"Home", "a", "b", "c", "d"});
  Expect(crumbs.at(0).folder == kHome);
  Expect(crumbs.at(1).folder == kHome + "/a");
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

// Covers: files-whole-filesystem R5, R3: outside the home folder the path bar
// starts at Computer, which is `/` itself; at or below the home folder it
// starts at Home, however the folder was reached.
void TestAFolderOutsideHomeHasCrumbsFromComputer() {
  Tree tree;
  const std::string root(1, '/');
  tree.Set(root, {});
  tree.Set("/system", {});
  tree.Set("/system/current", {});
  Browser browser(PlacesOf(kHome), tree, tree.selection,
                  {.extent = Extent::kWhole, .with_trash = true});

  browser.ShowFolder("/system/current");
  const std::vector<Crumb> crumbs = browser.Crumbs();
  Expect(Labels(crumbs) == Names{"Computer", "system", "current"});
  Expect(crumbs.at(0).folder == root);
  Expect(crumbs.at(1).folder == "/system");
  Expect(crumbs.at(2).folder == "/system/current");

  browser.ShowFolder(root);
  Expect(Labels(browser.Crumbs()) == Names{"Computer"});
  Expect(browser.Crumbs().at(0).folder == root);

  browser.ShowFolder(kHome + "/docs");
  Expect(Labels(browser.Crumbs()) == Names{"Home", "docs"});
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

void TestTheSidebarHasThePlacesThePinsAndTheTrashWithTheTrashReach() {
  Tree tree;
  Browser browser = Open(tree);

  Expect(browser.Sidebar().size() == 7 + 1);
  browser.SetPins({kHome + "/docs", "/elsewhere"});
  const std::vector<SidebarButton> buttons = browser.Sidebar();

  Expect(buttons.size() == 9);
  Expect(buttons.at(7).label == "docs");
  Expect(buttons.at(8).label == "Trash");
}

// Covers: file-libraries R6: the Trash place is in the sidebar only with the
// Trash reach.
void TestTheSidebarHasNoTrashWithoutTheTrashReach() {
  Tree tree;
  Browser browser(PlacesOf(kHome), tree, tree.selection, kChooser);
  browser.SetPins({kHome + "/docs"});

  const std::vector<SidebarButton> buttons = browser.Sidebar();

  Expect(buttons.size() == 8);
  Expect(buttons.at(7).label == "docs");
}

// Covers: files-whole-filesystem R4, R8: a whole window's sidebar starts with
// Computer, and shows a pin outside the home folder.
void TestTheWholeWindowsSidebarHasComputerAndEveryPin() {
  Tree tree;
  Browser browser(PlacesOf(kHome), tree, tree.selection,
                  {.extent = Extent::kWhole, .with_trash = true});
  browser.SetPins({"/system"});

  const std::vector<SidebarButton> buttons = browser.Sidebar();

  Expect(buttons.size() == 1 + 7 + 1 + 1);
  Expect(buttons.at(0).label == "Computer");
  Expect(buttons.at(8).folder == "/system");
}

// Covers: file-libraries R6: the Trash folder's own entry, `trash` in
// `~/library`, is not a row without the Trash reach.
void TestTheTrashFoldersEntryIsLeftOutOfItsParentWithoutTheTrash() {
  Tree tree;
  tree.Set(kHome + "/library", {Folder("config"), Folder("trash")});
  Browser with = Open(tree);
  Browser without(PlacesOf(kHome), tree, tree.selection, kChooser);

  with.ShowFolder(kHome + "/library");
  without.ShowFolder(kHome + "/library");

  Expect(NamesOf(with) == Names{"config", "trash"});
  Expect(NamesOf(without) == Names{"config"});
}

// Covers: file-libraries R6: a window without the Trash shows no path at or
// below the Trash folder.
void TestAWindowWithoutTheTrashRefusesEveryPathAtOrBelowTheTrash() {
  Tree tree;
  Browser browser(PlacesOf(kHome), tree, tree.selection, kChooser);

  for (const std::string &path :
       {kTrash, kTrash + "/items", kTrash + "/items/f", kTrash + "/records"}) {
    Expect(!browser.ShowFolder(path));
    Expect(browser.Path() == kHome);
  }
  Expect(!browser.ShowsTrash());
  Expect(browser.ShowFolder(kHome + "/docs"));
}

void TestAPinnedFolderIsShownByShowFolder() {
  Tree tree;
  Browser browser = Open(tree);
  browser.SetPins({kHome + "/docs/deep"});

  Expect(browser.ShowFolder(browser.Sidebar().at(7).folder));

  Expect(browser.Path() == kHome + "/docs/deep");
  Expect(browser.Title() == "deep");
  Expect(!browser.Place());
}

void TestAnEmptyTrashSaysSo() {
  Tree tree;
  tree.Set(kTrash + "/items", {});
  Browser browser = Open(tree);

  browser.ShowFolder(kTrash);

  Expect(browser.Message() == "The Trash is empty");
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestANewBrowserShowsNoHiddenEntryAndSortsByNameAscending();
  TestAClickOnAHeaderSortsAndAnotherOnTheSameColumnReverses();
  TestSetSortSetsTheColumnAndTheDirectionOutright();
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
  TestTheHomeFolderIsOneCrumb();
  TestAFolderBelowHomeHasACrumbForEachFolderFromHome();
  TestEveryFolderOfAFarPathHasACrumb();
  TestACrumbIsNamedLikeATitleAndAFolderOfBadBytesIsNotLost();
  TestAFolderOutsideHomeHasCrumbsFromComputer();
  TestTheTrashStartsTheCrumbsInPlaceOfHome();
  TestAFolderRowsSizeIsItsEntriesWithoutHiddenOnes();
  TestOneEntryIsOneItem();
  TestTheCountsHiddenEntriesWhenTheyAreShown();
  TestAFolderIsCountedOncePerReadAndSetting();
  TestARowThatIsNoFolderHasNoCount();
  TestARenamedFolderIsFollowedByTheShownFolderAndTheHistory();
  TestFollowLeavesAFolderThatOnlySharesAPrefixAlone();
  TestAFolderMovedToTheTrashSendsAWindowInItToTheFolderItWasIn();
  TestLeaveDoesNothingToAWindowOutsideTheFolder();
  TestTheSidebarHasThePlacesThePinsAndTheTrashWithTheTrashReach();
  TestTheSidebarHasNoTrashWithoutTheTrashReach();
  TestTheWholeWindowsSidebarHasComputerAndEveryPin();
  TestTheTrashFoldersEntryIsLeftOutOfItsParentWithoutTheTrash();
  TestAWindowWithoutTheTrashRefusesEveryPathAtOrBelowTheTrash();
  TestAPinnedFolderIsShownByShowFolder();
  TestAnEmptyTrashSaysSo();
  return check_status();
}
