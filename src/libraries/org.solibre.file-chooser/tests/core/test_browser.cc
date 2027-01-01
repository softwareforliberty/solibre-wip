// Covers: desktop R54, R55, R56, R73; text-editor R17; toolkit-parts R9;
// file-libraries R6
//
// One Files window's folder, history and selection: clicks with their counts,
// keys, the sidebar's places, Back and Forward, the home folder as the top, and
// what takes the list's place when a folder can't be read or is empty.
// jscpd:ignore-start (the same includes as the browser header it tests)
#include <solibre/file-chooser/browser.h>
#include <solibre/file-chooser/reach.h>
#include <solibre/file-chooser/sidebar.h>
#include <solibre/file-operations/places.h>
#include <solibre/file-operations/ports.h>
// jscpd:ignore-end

#include <algorithm>
#include <cerrno>
#include <cstddef>
#include <optional>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#include <solibre/file-chooser/listing.h>
#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../support/fakes.h"

// The times, rows and counts are the spec's own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::filechooser::Activation;
using solibre::filechooser::Browser;
using solibre::filechooser::Extent;
using solibre::filechooser::PlaceName;
using solibre::filechooser::Reach;
using solibre::filechooser::Reaches;
using solibre::filechooser::Row;
using solibre::filechooser::testing::FakeFolders;
using solibre::filechooser::testing::FakeRowSelection;
using solibre::filechooser::testing::kHomeOnly;
using solibre::filechooser::testing::kHomeWithTrash;
using solibre::filechooser::testing::kWholeWithTrash;
using solibre::filechooser::testing::Numbered;
using solibre::fileoperations::Entry;
using solibre::fileoperations::Kind;
using solibre::fileoperations::kPlaces;
using solibre::fileoperations::PlacePath;
using solibre::fileoperations::PlacesOf;
using solibre::testing::Expect;

const std::string kHome = "/users/user";
const std::string kTrash = kHome + "/library/trash";

Entry Folder(std::string name) {
  return {.name = std::move(name), .kind = Kind::kFolder};
}
Entry Document(std::string name) {
  return {.name = std::move(name), .kind = Kind::kDocument, .size = 1500};
}

// A folder tree: a map from a path to what reading it gives; a path it does
// not hold is missing. It starts as home with these folders: in the list's
// order docs, empty, locked and pics (rows 0 to 3), then a.txt and b.txt (rows
// 4 and 5); `.hidden`, `.` and `..` are left out of the list.
class Tree final : public FakeFolders {
 public:
  Tree() {
    Set(kHome, {Document("b.txt"), Folder("pics"), Document(".hidden"),
                Folder("docs"), Folder(".."), Folder("."), Document("a.txt"),
                Folder("locked"), Folder("empty")});
    Set(kHome + "/docs", {Folder("deep"), Document("x.txt")});
    Set(kHome + "/docs/deep", {Document("z")});
    Set(kHome + "/empty", {});
    Fail(kHome + "/locked", EACCES);
    Set(kHome + "/pics", {Document("p.png")});
    for (const char *place :
         {"desktop", "documents", "downloads", "music", "pictures", "videos"}) {
      Set(kHome + "/" + place, {Document("in-" + std::string(place))});
    }
  }

  // NOLINTNEXTLINE(misc-non-private-member-variables-in-classes)
  FakeRowSelection selection;

  /// How many times the folder at `path` was read.
  [[nodiscard]] int ReadsOf(const std::string &path) const {
    return static_cast<int>(std::ranges::count(reads, path));
  }
  /// Whether any folder was read that is not `top` or below it.
  [[nodiscard]] bool ReadAbove(const std::string &top) const {
    return std::ranges::any_of(reads, [&top](const std::string &read) {
      return read != top && !read.starts_with(top + "/");
    });
  }
};

constexpr std::size_t kDocs = 0;
constexpr std::size_t kEmpty = 1;
constexpr std::size_t kLocked = 2;
constexpr std::size_t kPics = 3;
constexpr std::size_t kATxt = 4;

// The rows the browser shows, the row of more items included.
std::vector<Row> RowsOf(const Browser &browser) {
  std::vector<Row> rows;
  const auto shown = browser.Shown();
  rows.reserve(shown->Size());
  for (std::size_t at = 0; at < shown->Size(); ++at) {
    rows.push_back(shown->RowAt(at));
  }
  return rows;
}

std::vector<std::string> NamesOf(const Browser &browser) {
  std::vector<std::string> names;
  for (const Row &row : RowsOf(browser)) {
    names.push_back(row.name);
  }
  return names;
}

using Names = std::vector<std::string>;

Browser Open(Tree &tree) {
  return {PlacesOf(kHome), tree, tree.selection, kHomeWithTrash};
}

// Shows the folder of a sidebar place, as a click on its button does.
void ShowPlace(Browser &browser, std::size_t place) {
  Expect(browser.ShowFolder(PlacePath(PlacesOf(kHome), place)));
}

// Opens the folder at `row` the way a double click does: a click of count 1,
// then one of count 2 (desktop R73).
void OpenByClicks(Browser &browser, std::size_t row) {
  browser.Click(row, 1);
  browser.Click(row, 2);
}

void TestItStartsOnTheHomeFolderWithItsRows() {
  Tree source;

  const Browser browser(PlacesOf(kHome), source, source.selection,
                        kHomeWithTrash);

  Expect(browser.Path() == kHome);
  Expect(browser.Title() == "Home");
  Expect(browser.Place() == std::optional<std::size_t>(0));
  Expect(NamesOf(browser) ==
         Names{"docs", "empty", "locked", "pics", "a.txt", "b.txt"});
  Expect(browser.Message().empty());
  Expect(!browser.SelectedRow());
  Expect(!browser.CanGoBack());
  Expect(!browser.CanGoForward());
  Expect(source.ReadsOf(kHome) == 1);
}

void TestTheSidebarHasSevenPlacesWithTheirDisplayNames() {
  Expect(kPlaces == 7);
  Expect(PlaceName(0) == "Home");
  Expect(PlaceName(1) == "Desktop");
  Expect(PlaceName(2) == "Documents");
  Expect(PlaceName(3) == "Downloads");
  Expect(PlaceName(4) == "Music");
  Expect(PlaceName(5) == "Pictures");
  Expect(PlaceName(6) == "Videos");
  Expect(PlaceName(7).empty());
}

void TestAPlaceShowsItsFolderAndIsTitledWithItsName() {
  Tree source;
  Browser browser(PlacesOf(kHome), source, source.selection, kHomeWithTrash);
  const std::vector<std::string> folders{"",           "/desktop", "/documents",
                                         "/downloads", "/music",   "/pictures",
                                         "/videos"};

  for (std::size_t place = 1; place < kPlaces; ++place) {
    ShowPlace(browser, place);

    Expect(browser.Path() == kHome + folders[place]);
    Expect(browser.Title() == PlaceName(place));
    Expect(browser.Place() == std::optional<std::size_t>(place));
  }
  ShowPlace(browser, 0);
  Expect(browser.Path() == kHome);
  Expect(browser.Title() == "Home");
}

// Covers: files-whole-filesystem R1, R3, R4: the whole extent shows `/`, titled
// Computer, and folders outside the home folder by their own names, and the
// home folder reached from outside is still Home; the home extent refuses
// what is outside it.
void TestTheWholeExtentShowsTheRootAsComputerAndFoldersByTheirNames() {
  Tree source;
  const std::string root(1, '/');
  source.Set(root, {Folder("system"), Folder("users")});
  source.Set("/system", {Folder("current")});
  source.Set("/system/current", {});
  source.Set("/users", {Folder("user")});
  Browser browser(PlacesOf(kHome), source, source.selection, kWholeWithTrash);

  Expect(browser.ShowFolder(root));
  Expect(browser.Path() == root);
  Expect(browser.Title() == "Computer");
  Expect(browser.ShowFolder("/system/current"));
  Expect(browser.Title() == "current");
  Expect(browser.ShowFolder("/users"));
  Expect(browser.ShowFolder(kHome));
  Expect(browser.Title() == "Home");

  Browser chooser(PlacesOf(kHome), source, source.selection, kHomeOnly);
  Expect(!chooser.ShowFolder("/system"));
  Expect(!chooser.ShowFolder(root));
}

void TestAFolderThatIsNoPlaceIsTitledWithItsOwnName() {
  Tree source;
  Browser browser(PlacesOf(kHome), source, source.selection, kHomeWithTrash);

  OpenByClicks(browser, kDocs);

  Expect(browser.Path() == kHome + "/docs");
  Expect(browser.Title() == "docs");
  Expect(!browser.Place());
}

void TestAFolderNamedLikeAPlaceBelowAnotherIsNoPlace() {
  Tree source;
  source.Set(kHome + "/docs", {Folder("Desktop")});
  source.Set(kHome + "/docs/Desktop", {});
  Browser browser(PlacesOf(kHome), source, source.selection, kHomeWithTrash);
  OpenByClicks(browser, kDocs);

  OpenByClicks(browser, 0);

  Expect(browser.Path() == kHome + "/docs/Desktop");
  Expect(browser.Title() == "Desktop");
  Expect(!browser.Place());
}

void TestALongFoldersTitleIsCutAndABadOnesIsReplaced() {
  Tree source;
  const std::string longest(200, 'n');
  const std::string bad =
      "a\xFF"
      "b";
  source.Set(kHome, {Folder(longest), Folder(bad)});
  source.Set(kHome + "/" + longest, {});
  source.Set(kHome + "/" + bad, {});
  Browser browser(PlacesOf(kHome), source, source.selection, kHomeWithTrash);

  // The bad name sorts first.
  OpenByClicks(browser, 0);
  Expect(browser.Title() == std::string("a") + "\xEF\xBF\xBD" + "b");

  browser.Back();
  OpenByClicks(browser, 1);
  Expect(browser.Title() == std::string(125, 'n') + "\xE2\x80\xA6");
}

void TestAClickSelectsARow() {
  Tree source;
  Browser browser(PlacesOf(kHome), source, source.selection, kHomeWithTrash);

  Expect(!browser.Click(kATxt, 1).Shown());
  Expect(browser.SelectedRow() == std::optional<std::size_t>(kATxt));
  Expect(!browser.Click(kPics, 1).Shown());
  Expect(browser.SelectedRow() == std::optional<std::size_t>(kPics));
}

void TestAClickOfCount2OpensAFolderAndAddsItToTheHistory() {
  Tree source;
  Browser browser(PlacesOf(kHome), source, source.selection, kHomeWithTrash);

  Expect(!browser.Click(kDocs, 1).Shown());
  Expect(browser.Click(kDocs, 2).Shown());

  Expect(browser.Path() == kHome + "/docs");
  Expect(NamesOf(browser) == Names{"deep", "x.txt"});
  Expect(!browser.SelectedRow());
  Expect(browser.CanGoBack());
  Expect(!browser.CanGoForward());
}

void TestAClickOfCount1OnTheSelectedRowOnlySelectsItAgain() {
  Tree source;
  Browser browser(PlacesOf(kHome), source, source.selection, kHomeWithTrash);

  Expect(!browser.Click(kDocs, 1).Shown());
  Expect(!browser.Click(kDocs, 1).Shown());

  Expect(browser.Path() == kHome);
  Expect(browser.SelectedRow() == std::optional<std::size_t>(kDocs));
}

void TestAClickOfAnotherCountOnlySelects() {
  Tree source;
  Browser browser(PlacesOf(kHome), source, source.selection, kHomeWithTrash);

  Expect(!browser.Click(kDocs, 3).Shown());
  Expect(!browser.Click(kDocs, 0).Shown());

  Expect(browser.Path() == kHome);
  Expect(browser.SelectedRow() == std::optional<std::size_t>(kDocs));
}

void TestAClickOfCount2OpensTheRowItIsOnWhateverWasSelected() {
  Tree source;
  Browser browser(PlacesOf(kHome), source, source.selection, kHomeWithTrash);

  Expect(!browser.Click(kDocs, 1).Shown());
  Expect(browser.Click(kPics, 2).Shown());

  Expect(browser.Path() == kHome + "/pics");
}

void TestADocumentIsNotShownByTwoClicksButActivatedByTheSecond() {
  Tree source;
  Browser browser(PlacesOf(kHome), source, source.selection, kHomeWithTrash);

  const Activation first = browser.Click(kATxt, 1);
  const Activation second = browser.Click(kATxt, 2);

  Expect(first.kind == Activation::Kind::kNone && first.path.empty());
  Expect(second.kind == Activation::Kind::kDocument);
  Expect(second.path == kHome + "/a.txt");
  Expect(!second.Shown());
  Expect(browser.Path() == kHome);
  Expect(!browser.CanGoBack());
  Expect(browser.SelectedRow() == std::optional<std::size_t>(kATxt));
}

void TestAFolderActivationIsShownAndHasNoPath() {
  Tree source;
  Browser browser(PlacesOf(kHome), source, source.selection, kHomeWithTrash);
  browser.Click(kDocs, 1);

  const Activation opened = browser.Click(kDocs, 2);

  Expect(opened.kind == Activation::Kind::kFolderShown);
  Expect(opened.Shown() && opened.path.empty());
}

void TestACountOfOneOnTheSelectedDocumentOnlySelectsIt() {
  Tree source;
  Browser browser(PlacesOf(kHome), source, source.selection, kHomeWithTrash);

  Expect(browser.Click(kATxt, 1).kind == Activation::Kind::kNone);
  Expect(browser.Click(kATxt, 1).kind == Activation::Kind::kNone);
  Expect(browser.Click(kATxt, 3).kind == Activation::Kind::kNone);
}

void TestEnterOnTheSelectedDocumentGivesItsPath() {
  Tree source;
  Browser browser(PlacesOf(kHome), source, source.selection, kHomeWithTrash);
  browser.Click(kATxt, 1);

  const Activation entered = browser.Enter();

  Expect(entered.kind == Activation::Kind::kDocument);
  Expect(entered.path == kHome + "/a.txt");
  Expect(browser.Path() == kHome);
}

// Each of the first two rows, clicked once and twice and entered, does nothing
// and gives no document.
void ExpectTheFirstTwoRowsNeverActivate(Browser &browser) {
  for (const std::size_t row : {std::size_t{0}, std::size_t{1}}) {
    Expect(browser.Click(row, 1).kind == Activation::Kind::kNone);
    Expect(browser.Click(row, 2).kind == Activation::Kind::kNone);
    Expect(browser.Enter().kind == Activation::Kind::kNone);
    Expect(!browser.SelectedDocument());
  }
}

void TestALinkOrOtherRowIsNeverActivated() {
  Tree source;
  source.Set(kHome + "/pics", {Entry{.name = "ln", .kind = Kind::kLink},
                               Entry{.name = "pipe", .kind = Kind::kOther}});
  Browser browser(PlacesOf(kHome), source, source.selection, kHomeWithTrash);
  OpenByClicks(browser, kPics);

  ExpectTheFirstTwoRowsNeverActivate(browser);
}

// Covers: files-whole-filesystem R13: in a folder outside the home folder only
// a folder or a document opens; a device node or a link does nothing and gives
// no document (passes at once: Enter and SelectedDocument already open only
// those two).
void TestOnlyFoldersAndDocumentsOpenOutsideHome() {
  Tree source;
  source.Set("/virtual/devices", {Entry{.name = "zero", .kind = Kind::kOther},
                                  Entry{.name = "link", .kind = Kind::kLink}});
  Browser browser(PlacesOf(kHome), source, source.selection, kWholeWithTrash);
  Expect(browser.ShowFolder("/virtual/devices"));

  ExpectTheFirstTwoRowsNeverActivate(browser);
  Expect(browser.Path() == "/virtual/devices");
}

// The test is of the joined path: a name that isn't valid UTF-8 gives none,
// and so does a valid name in a folder whose own name isn't.
void TestAPathThatIsNotValidUtf8IsNeverActivated() {
  Tree source;
  source.Set(kHome + "/pics",
             {Document("bad\xff.txt"), Document("good-\xc3\xa9.txt"),
              Folder("d\xc3\x28")});
  source.Set(kHome + "/pics/d\xc3\x28", {Document("fine.txt")});
  Browser browser(PlacesOf(kHome), source, source.selection, kHomeWithTrash);
  OpenByClicks(browser, kPics);
  const std::vector<Row> rows = RowsOf(browser);
  const auto find = [&rows](const std::string &name) {
    return static_cast<std::size_t>(std::ranges::find(rows, name, &Row::name) -
                                    rows.begin());
  };

  const std::size_t bad = find("bad\xff.txt");
  browser.Click(bad, 1);
  Expect(browser.Click(bad, 2).kind == Activation::Kind::kNone);
  Expect(browser.Enter().kind == Activation::Kind::kNone);

  const std::size_t good = find("good-\xc3\xa9.txt");
  browser.Click(good, 1);
  const Activation activation = browser.Click(good, 2);
  Expect(activation.kind == Activation::Kind::kDocument);
  Expect(activation.path == kHome + "/pics/good-\xc3\xa9.txt");

  OpenByClicks(browser, find("d\xc3\x28"));
  Expect(browser.Path() == kHome + "/pics/d\xc3\x28");
  browser.Click(0, 1);
  Expect(browser.Click(0, 2).kind == Activation::Kind::kNone);
  Expect(browser.Enter().kind == Activation::Kind::kNone);
}

void TestARowPastTheListIsNeverActivated() {
  Tree source;
  Browser browser(PlacesOf(kHome), source, source.selection, kHomeWithTrash);

  Expect(browser.Click(99, 2).kind == Activation::Kind::kNone);
  Expect(browser.Enter().kind == Activation::Kind::kNone);
}

void TestAClickOnNoRowChangesNothing() {
  Tree source;
  Browser browser(PlacesOf(kHome), source, source.selection, kHomeWithTrash);
  browser.Click(kATxt, 1);

  Expect(!browser.Click(99, 1).Shown());
  Expect(!browser.Click(99, 2).Shown());

  Expect(browser.SelectedRow() == std::optional<std::size_t>(kATxt));
}

void TestEnterOpensTheSelectedFolder() {
  Tree source;
  Browser browser(PlacesOf(kHome), source, source.selection, kHomeWithTrash);
  browser.Click(kPics, 1);

  Expect(browser.Enter().Shown());

  Expect(browser.Path() == kHome + "/pics");
  Expect(browser.CanGoBack());
}

void TestEnterOnADocumentOrWithNoSelectionShowsNoFolder() {
  Tree source;
  Browser browser(PlacesOf(kHome), source, source.selection, kHomeWithTrash);

  Expect(!browser.Enter().Shown());
  browser.Click(kATxt, 1);
  Expect(!browser.Enter().Shown());

  Expect(browser.Path() == kHome);
  Expect(!browser.CanGoBack());
}

void TestDownWithNoSelectionSelectsTheFirstRowAndMovesOneAtATime() {
  Tree source;
  Browser browser(PlacesOf(kHome), source, source.selection, kHomeWithTrash);

  Expect(browser.Down());
  Expect(browser.SelectedRow() == std::optional<std::size_t>(0));
  Expect(browser.Down());
  Expect(browser.SelectedRow() == std::optional<std::size_t>(1));
}

void TestUpWithNoSelectionSelectsTheLastRowAndMovesOneAtATime() {
  Tree source;
  Browser browser(PlacesOf(kHome), source, source.selection, kHomeWithTrash);

  Expect(browser.Up());
  Expect(browser.SelectedRow() == std::optional<std::size_t>(5));
  Expect(browser.Up());
  Expect(browser.SelectedRow() == std::optional<std::size_t>(4));
}

void TestEachKeyDoesNothingAtItsEnd() {
  Tree source;
  Browser browser(PlacesOf(kHome), source, source.selection, kHomeWithTrash);
  browser.Click(0, 1);

  Expect(!browser.Up());
  Expect(browser.SelectedRow() == std::optional<std::size_t>(0));

  browser.Click(5, 1);
  Expect(!browser.Down());
  Expect(browser.SelectedRow() == std::optional<std::size_t>(5));
}

void TestTheKeysDoNothingInAFolderWithNoRows() {
  Tree source;
  Browser browser(PlacesOf(kHome), source, source.selection, kHomeWithTrash);
  OpenByClicks(browser, kEmpty);

  Expect(!browser.Down());
  Expect(!browser.Up());
  Expect(!browser.SelectedRow());
}

// The list owns the selection (toolkit-parts R6, R9): a click and an arrow
// key set it there, and what a key of the list moved is what the browser reads.
void TestTheSelectionIsHeldByThePortAndNotByTheBrowser() {
  Tree source;
  Browser browser(PlacesOf(kHome), source, source.selection, kHomeWithTrash);

  browser.Click(2, 1);
  Expect(source.selection.row == std::optional<std::size_t>(2));
  source.selection.row = 4;

  Expect(browser.SelectedRow() == std::optional<std::size_t>(4));
  Expect(browser.Up());
  Expect(source.selection.row == std::optional<std::size_t>(3));
  Expect(browser.Down());
  Expect(browser.Down());
  Expect(source.selection.row == std::optional<std::size_t>(5));
}

// A new arrangement of the rows hands the port the row the same entry has in
// it, or none, since the port's rows are the old ones.
void TestARearrangementResetsThePortToTheSameEntryOrNone() {
  Tree source;
  Browser browser(PlacesOf(kHome), source, source.selection, kHomeWithTrash);
  browser.Click(4, 1);
  const int before = source.selection.resets;

  browser.SetFilter("txt");

  Expect(source.selection.resets == before + 1);
  Expect(source.selection.row == std::optional<std::size_t>(0));
  browser.SetFilter("zzz");
  Expect(source.selection.row == std::nullopt);
}

void TestTheRowOfMoreItemsIsNeverSelected() {
  Tree source;
  source.Set(kHome, Numbered(10001));
  Browser browser(PlacesOf(kHome), source, source.selection, kHomeWithTrash);
  Expect(RowsOf(browser).size() == 10001);

  Expect(!browser.Click(10000, 1).Shown());
  Expect(!browser.SelectedRow());
  Expect(browser.Up());
  Expect(browser.SelectedRow() == std::optional<std::size_t>(9999));
  Expect(!browser.Down());
  Expect(browser.SelectedRow() == std::optional<std::size_t>(9999));
}

void TestBackAndForwardMoveThroughTheHistory() {
  Tree source;
  Browser browser(PlacesOf(kHome), source, source.selection, kHomeWithTrash);
  OpenByClicks(browser, kDocs);
  OpenByClicks(browser, 0);
  Expect(browser.Path() == kHome + "/docs/deep");

  browser.Back();
  Expect(browser.Path() == kHome + "/docs");
  Expect(browser.CanGoBack());
  Expect(browser.CanGoForward());
  browser.Back();
  Expect(browser.Path() == kHome);
  Expect(!browser.CanGoBack());
  browser.Back();
  Expect(browser.Path() == kHome);

  browser.Forward();
  browser.Forward();
  Expect(browser.Path() == kHome + "/docs/deep");
  Expect(!browser.CanGoForward());
  browser.Forward();
  Expect(browser.Path() == kHome + "/docs/deep");
}

void TestAFolderOrPlaceAddedAfterBackDropsEveryLaterOne() {
  Tree source;
  Browser browser(PlacesOf(kHome), source, source.selection, kHomeWithTrash);
  OpenByClicks(browser, kDocs);
  OpenByClicks(browser, 0);
  browser.Back();

  ShowPlace(browser, 2);

  Expect(browser.Path() == kHome + "/documents");
  Expect(!browser.CanGoForward());
  browser.Back();
  Expect(browser.Path() == kHome + "/docs");
  browser.Back();
  Expect(browser.Path() == kHome);
  Expect(!browser.CanGoBack());
}

void TestAFolderOpenedAfterBackDropsEveryLaterOne() {
  Tree source;
  Browser browser(PlacesOf(kHome), source, source.selection, kHomeWithTrash);
  OpenByClicks(browser, kDocs);
  browser.Back();

  OpenByClicks(browser, kPics);

  Expect(browser.Path() == kHome + "/pics");
  Expect(!browser.CanGoForward());
}

void TestAPlaceIsAddedToTheHistoryEvenWhenItIsShown() {
  Tree source;
  Browser browser(PlacesOf(kHome), source, source.selection, kHomeWithTrash);

  ShowPlace(browser, 0);

  Expect(browser.Path() == kHome);
  Expect(browser.CanGoBack());
}

void TestNothingGoesAboveTheHomeFolder() {
  Tree source;
  Browser browser(PlacesOf(kHome), source, source.selection, kHomeWithTrash);

  // `..` and `.` are no rows, so none can be entered; Back stops at home.
  for (const Row &row : RowsOf(browser)) {
    Expect(row.name.front() != '.');
  }
  browser.Back();
  Expect(browser.Path() == kHome);
  OpenByClicks(browser, kDocs);
  browser.Back();
  browser.Back();
  Expect(browser.Path() == kHome);
  Expect(!source.ReadAbove(kHome));
}

// Covers: files-whole-filesystem R7: the enclosing folder is the parent, except
// at `/`, at the Trash's `items/` and where the reach refuses the parent; it is
// shown as a change of folder that adds to the history, with the folder it
// came from selected.
void TestEnclosingIsTheParentWhereTheReachReachesIt() {
  Tree tree;
  const std::string root(1, '/');
  tree.Set(root, {Folder("system"), Folder("users")});
  tree.Set("/system", {Folder("current")});
  tree.Set("/system/current", {});
  tree.Set("/users", {Folder("user")});
  tree.Set(kTrash + "/items", {Folder("f")});
  tree.Set(kTrash + "/items/f", {});
  Browser whole(PlacesOf(kHome), tree, tree.selection, kWholeWithTrash);

  whole.ShowFolder(root);
  Expect(!whole.Enclosing());
  whole.ShowFolder("/system/current");
  Expect(whole.Enclosing() == std::optional<std::string>("/system"));
  whole.ShowFolder(kHome);
  Expect(whole.Enclosing() == std::optional<std::string>("/users"));
  whole.ShowFolder(kTrash);
  Expect(!whole.Enclosing());
  whole.ShowFolder(kTrash + "/items/f");
  Expect(whole.Enclosing() == std::optional<std::string>(kTrash + "/items"));

  Browser home = Open(tree);
  Expect(!home.Enclosing());
  home.ShowFolder(kHome + "/docs");
  Expect(home.Enclosing() == std::optional<std::string>(kHome));
}

void TestShowingTheEnclosingFolderSelectsWhereItCameFromAndAddsToTheHistory() {
  Tree tree;
  const std::string root(1, '/');
  tree.Set(root, {Folder("system")});
  // `a` sorts before `current`, so the folder it came from is not row 0.
  tree.Set("/system", {Folder("other"), Folder("current"), Folder("a")});
  tree.Set("/system/current", {});
  Browser browser(PlacesOf(kHome), tree, tree.selection, kWholeWithTrash);
  browser.ShowFolder("/system/current");

  Expect(browser.ShowEnclosing());

  Expect(browser.Path() == "/system");
  Expect(browser.SelectedRow() == std::optional<std::size_t>(1));
  Expect(browser.CanGoBack());
  browser.Back();
  Expect(browser.Path() == "/system/current");
  browser.Forward();
  Expect(browser.Path() == "/system");

  Expect(browser.ShowEnclosing());
  Expect(browser.Path() == root);
  Expect(!browser.ShowEnclosing());
  Expect(browser.Path() == root);
}

// Covers: files-whole-filesystem R7: the folder it came from may be hidden, and
// then no row is selected.
void TestShowingTheEnclosingFolderOfAHiddenFolderSelectsNoRow() {
  Tree tree;
  tree.Set("/system", {Folder(".x"), Folder("current")});
  tree.Set("/system/.x", {});
  Browser browser(PlacesOf(kHome), tree, tree.selection, kWholeWithTrash);
  browser.ShowFolder("/system/.x");

  Expect(browser.ShowEnclosing());

  Expect(browser.Path() == "/system");
  Expect(!browser.SelectedRow());
  Expect(browser.CanGoBack());
  browser.Back();
  Expect(browser.Path() == "/system/.x");
}

void TestAFolderThatCantBeReadShowsItsErrorInPlaceOfTheList() {
  Tree source;
  Browser browser(PlacesOf(kHome), source, source.selection, kHomeWithTrash);

  OpenByClicks(browser, kLocked);

  Expect(browser.Path() == kHome + "/locked");
  Expect(RowsOf(browser).empty());
  Expect(browser.Message() ==
         "This folder can't be opened: " +
             std::error_code(EACCES, std::generic_category()).message());
  Expect(browser.Message() == "This folder can't be opened: Permission denied");
  Expect(!browser.SelectedRow());
}

void TestAMissingFolderGivesItsOwnErrorAndBackStillWorks() {
  Tree source;
  source.Set(kHome, {Folder("gone")});
  Browser browser(PlacesOf(kHome), source, source.selection, kHomeWithTrash);

  OpenByClicks(browser, 0);

  Expect(browser.Message() ==
         "This folder can't be opened: No such file or directory");
  browser.Back();
  Expect(browser.Path() == kHome);
  Expect(browser.Message().empty());
  Expect(RowsOf(browser).size() == 1);
}

void TestAnEmptyFolderShowsThatItIsEmpty() {
  Tree source;
  Browser browser(PlacesOf(kHome), source, source.selection, kHomeWithTrash);

  OpenByClicks(browser, kEmpty);

  Expect(browser.Message() == "This folder is empty");
  Expect(RowsOf(browser).empty());
}

void TestAFolderOfOnlyDotNamesIsEmpty() {
  Tree source;
  source.Set(kHome + "/empty", {Document(".a"), Folder(".b")});
  Browser browser(PlacesOf(kHome), source, source.selection, kHomeWithTrash);

  OpenByClicks(browser, kEmpty);

  Expect(browser.Message() == "This folder is empty");
}

void TestAFolderWithEntriesHasNoMessage() {
  Tree source;
  Browser browser(PlacesOf(kHome), source, source.selection, kHomeWithTrash);

  Expect(browser.Message().empty());
  OpenByClicks(browser, kDocs);
  Expect(browser.Message().empty());
}

void TestEachFolderShownIsReadOnceAndBackReadsItAgain() {
  Tree source;
  Browser browser(PlacesOf(kHome), source, source.selection, kHomeWithTrash);
  OpenByClicks(browser, kDocs);
  Expect(source.ReadsOf(kHome + "/docs") == 1);

  browser.Back();
  Expect(source.ReadsOf(kHome) == 2);
  browser.Forward();
  Expect(source.ReadsOf(kHome + "/docs") == 2);
}

void TestTheSelectionIsClearedWhenTheFolderChanges() {
  Tree source;
  Browser browser(PlacesOf(kHome), source, source.selection, kHomeWithTrash);
  browser.Click(kATxt, 1);

  ShowPlace(browser, 1);
  Expect(!browser.SelectedRow());

  browser.Click(0, 1);
  browser.Back();
  Expect(!browser.SelectedRow());
}

void TestAListingTheViewHoldsStaysTheOneItWasBuiltFor() {
  Tree source;
  Browser browser(PlacesOf(kHome), source, source.selection, kHomeWithTrash);
  const auto home = browser.Shown();

  OpenByClicks(browser, kDocs);

  Expect(home->Size() == 6);
  Expect(home->Size() > 0 && home->RowAt(0).name == "docs");
  Expect(browser.Shown() != home);
  Expect(browser.Shown()->Size() == 2);
}

// Covers: text-editor R25, R26: a folder at or below home is shown and added to
// the history.
void TestAFolderBelowHomeCanBeShownAtOnce() {
  Tree source;
  Browser browser(PlacesOf(kHome), source, source.selection, kHomeWithTrash);

  Expect(browser.ShowFolder(kHome + "/docs/deep"));

  Expect(browser.Path() == kHome + "/docs/deep");
  Expect(RowsOf(browser).size() == 1);
  Expect(browser.CanGoBack());
  browser.Back();
  Expect(browser.Path() == kHome);
}

// Covers: text-editor R25, R26: home itself is shown, and nothing outside it.
void TestAFolderOutsideHomeIsNeverShown() {
  Tree source;
  Browser browser(PlacesOf(kHome), source, source.selection, kHomeWithTrash);
  ShowPlace(browser, 2);

  Expect(!browser.ShowFolder("/users/other"));
  Expect(!browser.ShowFolder(kHome + "-other"));
  Expect(!browser.ShowFolder("/"));
  Expect(!browser.ShowFolder(kHome + "/../other"));
  Expect(browser.Path() == kHome + "/documents");
  Expect(browser.ShowFolder(kHome));
  Expect(browser.Path() == kHome);
}

// Covers: text-editor R26: the selected row's path, when it is a document
// that can be opened.
void TestTheSelectedDocumentIsGivenByItsPath() {
  Tree source;
  Browser browser(PlacesOf(kHome), source, source.selection, kHomeWithTrash);
  Expect(!browser.SelectedDocument().has_value());

  browser.Click(kATxt, 1);
  Expect(browser.SelectedDocument() ==
         std::optional<std::string>(kHome + "/a.txt"));

  browser.Click(kDocs, 1);
  Expect(!browser.SelectedDocument().has_value());
}

// --- The Trash (R8) ---

void TestTheTrashShowsItsItemsTitledTrash() {
  Tree tree;
  tree.Set(kTrash + "/items", {Folder("f"), Document("a")});
  Browser browser = Open(tree);

  Expect(browser.ShowFolder(kTrash + "/items"));

  Expect(browser.Path() == kTrash + "/items");
  Expect(browser.Title() == "Trash");
  Expect(browser.ShowsTrash());
  Expect(NamesOf(browser) == Names{"f", "a"});
  Expect(!browser.Place());
}

// Covers: files-whole-filesystem R11, R10: the browser asks the port whether
// the folder is writable with each read: a change of folder, Back, Forward and
// its own refresh; an unreadable folder still says why.
void TestWritableIsReadWithEachRead() {
  Tree tree;
  tree.unwritable.insert(kHome + "/pics");
  Browser browser = Open(tree);
  Expect(browser.Writable());

  browser.ShowFolder(kHome + "/pics");
  Expect(!browser.Writable());

  browser.Back();
  Expect(browser.Writable());
  browser.Forward();
  Expect(!browser.Writable());

  browser.Back();
  tree.unwritable.insert(kHome);
  browser.Reload();
  Expect(!browser.Writable());
}

void TestAnUnreadableFolderStillSaysWhy() {
  Tree tree;
  Browser browser = Open(tree);

  browser.ShowFolder(kHome + "/locked");

  Expect(!browser.Readable());
  Expect(browser.Message() == "This folder can't be opened: Permission denied");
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

// Covers: file-libraries R6: a window without the Trash reaches no path at or
// below the Trash folder, and a window with it reaches every path.
void TestReachesRefusesEveryPathAtOrBelowTheTrashWithoutTheTrash() {
  const auto places = PlacesOf(kHome);
  for (const std::string &path :
       {kTrash, kTrash + "/items", kTrash + "/items/f", kTrash + "/records",
        kTrash + "/records/a.kdl"}) {
    Expect(!Reaches(kHomeOnly, places, path));
    Expect(Reaches(kHomeWithTrash, places, path));
  }
  for (const std::string &path :
       {kHome, kHome + "/library", kHome + "/library/trashy",
        kHome + "/documents"}) {
    Expect(Reaches(kHomeOnly, places, path));
    Expect(Reaches(kHomeWithTrash, places, path));
  }
}

// Covers: files-whole-filesystem R1, R2: `/` and the paths outside the home
// folder are reached at the whole extent only, the Trash only with it, and a
// path that isn't plain never.
void TestReachesAtEachOfTheFourReaches() {
  const auto places = PlacesOf(kHome);
  const Reach home_only = kHomeOnly;
  const Reach home_trash = kHomeWithTrash;
  const Reach whole{.extent = Extent::kWhole, .with_trash = false};
  const Reach whole_trash = kWholeWithTrash;
  const std::string root(1, '/');

  for (const std::string &outside : {root, std::string("/system")}) {
    Expect(!Reaches(home_only, places, outside));
    Expect(!Reaches(home_trash, places, outside));
    Expect(Reaches(whole, places, outside));
    Expect(Reaches(whole_trash, places, outside));
  }
  for (const Reach reach : {home_only, home_trash, whole, whole_trash}) {
    Expect(Reaches(reach, places, kHome));
    Expect(!Reaches(reach, places, "/a/../b"));
    Expect(!Reaches(reach, places, "/a/"));
    Expect(!Reaches(reach, places, "relative"));
  }
  for (const Reach reach : {home_only, whole}) {
    Expect(!Reaches(reach, places, kTrash));
    Expect(!Reaches(reach, places, kTrash + "/items/f"));
  }
  for (const Reach reach : {home_trash, whole_trash}) {
    Expect(Reaches(reach, places, kTrash));
    Expect(Reaches(reach, places, kTrash + "/items/f"));
  }
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestItStartsOnTheHomeFolderWithItsRows();
  TestTheSidebarHasSevenPlacesWithTheirDisplayNames();
  TestAPlaceShowsItsFolderAndIsTitledWithItsName();
  TestTheWholeExtentShowsTheRootAsComputerAndFoldersByTheirNames();
  TestAFolderThatIsNoPlaceIsTitledWithItsOwnName();
  TestAFolderNamedLikeAPlaceBelowAnotherIsNoPlace();
  TestALongFoldersTitleIsCutAndABadOnesIsReplaced();
  TestAClickSelectsARow();
  TestAClickOfCount2OpensAFolderAndAddsItToTheHistory();
  TestAClickOfCount1OnTheSelectedRowOnlySelectsItAgain();
  TestAClickOfAnotherCountOnlySelects();
  TestAClickOfCount2OpensTheRowItIsOnWhateverWasSelected();
  TestADocumentIsNotShownByTwoClicksButActivatedByTheSecond();
  TestAFolderActivationIsShownAndHasNoPath();
  TestACountOfOneOnTheSelectedDocumentOnlySelectsIt();
  TestEnterOnTheSelectedDocumentGivesItsPath();
  TestALinkOrOtherRowIsNeverActivated();
  TestOnlyFoldersAndDocumentsOpenOutsideHome();
  TestAPathThatIsNotValidUtf8IsNeverActivated();
  TestARowPastTheListIsNeverActivated();
  TestAClickOnNoRowChangesNothing();
  TestEnterOpensTheSelectedFolder();
  TestEnterOnADocumentOrWithNoSelectionShowsNoFolder();
  TestDownWithNoSelectionSelectsTheFirstRowAndMovesOneAtATime();
  TestUpWithNoSelectionSelectsTheLastRowAndMovesOneAtATime();
  TestEachKeyDoesNothingAtItsEnd();
  TestTheKeysDoNothingInAFolderWithNoRows();
  TestTheSelectionIsHeldByThePortAndNotByTheBrowser();
  TestARearrangementResetsThePortToTheSameEntryOrNone();
  TestTheRowOfMoreItemsIsNeverSelected();
  TestBackAndForwardMoveThroughTheHistory();
  TestAFolderOrPlaceAddedAfterBackDropsEveryLaterOne();
  TestAFolderOpenedAfterBackDropsEveryLaterOne();
  TestAPlaceIsAddedToTheHistoryEvenWhenItIsShown();
  TestNothingGoesAboveTheHomeFolder();
  TestEnclosingIsTheParentWhereTheReachReachesIt();
  TestShowingTheEnclosingFolderSelectsWhereItCameFromAndAddsToTheHistory();
  TestShowingTheEnclosingFolderOfAHiddenFolderSelectsNoRow();
  TestAFolderThatCantBeReadShowsItsErrorInPlaceOfTheList();
  TestAMissingFolderGivesItsOwnErrorAndBackStillWorks();
  TestAnEmptyFolderShowsThatItIsEmpty();
  TestAFolderOfOnlyDotNamesIsEmpty();
  TestAFolderWithEntriesHasNoMessage();
  TestEachFolderShownIsReadOnceAndBackReadsItAgain();
  TestTheSelectionIsClearedWhenTheFolderChanges();
  TestAListingTheViewHoldsStaysTheOneItWasBuiltFor();
  TestAFolderBelowHomeCanBeShownAtOnce();
  TestAFolderOutsideHomeIsNeverShown();
  TestTheSelectedDocumentIsGivenByItsPath();
  TestTheTrashShowsItsItemsTitledTrash();
  TestWritableIsReadWithEachRead();
  TestAnUnreadableFolderStillSaysWhy();
  TestATrashFolderNotMadeYetIsEmpty();
  TestEveryPathThatShowsTheTrashShowsItsItemsOrTheFolderBelowIt();
  TestAFolderOutsideTheTrashShowsNoTrash();
  TestReachesRefusesEveryPathAtOrBelowTheTrashWithoutTheTrash();
  TestReachesAtEachOfTheFourReaches();
  return check_status();
}
