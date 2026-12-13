// Covers: desktop R54, R55, R56, R73; text-editor R17
//
// One Files window's folder, history and selection: clicks with their counts,
// keys, the sidebar's places, Back and Forward, the home folder as the top, and
// what takes the list's place when a folder can't be read or is empty.
#include "browse/core/browser.h"

#include <algorithm>
#include <cerrno>
#include <cstddef>
#include <optional>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../render/fakes.h"
#include "browse/core/files_ports.h"
#include "browse/core/listing.h"

// The times, rows and counts are the spec's own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::files::Activation;
using solibre::files::Browser;
using solibre::files::Entry;
using solibre::files::Kind;
using solibre::files::kPlaces;
using solibre::files::PlaceName;
using solibre::files::Row;
using solibre::files::testing::FakeFolders;
using solibre::files::testing::Numbered;
using solibre::testing::Expect;

const std::string kHome = "/users/user";

Entry Folder(std::string name) { return {std::move(name), Kind::kFolder, 0}; }
Entry Document(std::string name) {
  return {std::move(name), Kind::kDocument, 1500};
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

std::vector<std::string> NamesOf(const Browser &browser) {
  std::vector<std::string> names;
  for (const Row &row : browser.Rows()) {
    names.push_back(row.name);
  }
  return names;
}

using Names = std::vector<std::string>;

// Opens the folder at `row` the way a double click does: a click of count 1,
// then one of count 2 (desktop R73).
void OpenByClicks(Browser &browser, std::size_t row) {
  browser.Click(row, 1);
  browser.Click(row, 2);
}

void TestItStartsOnTheHomeFolderWithItsRows() {
  Tree source;

  const Browser browser(kHome, source);

  Expect(browser.Path() == kHome);
  Expect(browser.Title() == "Home");
  Expect(browser.Place() == std::optional<std::size_t>(0));
  Expect(NamesOf(browser) ==
         Names{"docs", "empty", "locked", "pics", "a.txt", "b.txt"});
  Expect(browser.Message().empty());
  Expect(!browser.Selected());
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
  Browser browser(kHome, source);
  const std::vector<std::string> folders{"",           "/desktop", "/documents",
                                         "/downloads", "/music",   "/pictures",
                                         "/videos"};

  for (std::size_t place = 1; place < kPlaces; ++place) {
    browser.ShowPlace(place);

    Expect(browser.Path() == kHome + folders[place]);
    Expect(browser.Title() == PlaceName(place));
    Expect(browser.Place() == std::optional<std::size_t>(place));
  }
  browser.ShowPlace(0);
  Expect(browser.Path() == kHome);
  Expect(browser.Title() == "Home");
}

void TestAFolderThatIsNoPlaceIsTitledWithItsOwnName() {
  Tree source;
  Browser browser(kHome, source);

  OpenByClicks(browser, kDocs);

  Expect(browser.Path() == kHome + "/docs");
  Expect(browser.Title() == "docs");
  Expect(!browser.Place());
}

void TestAFolderNamedLikeAPlaceBelowAnotherIsNoPlace() {
  Tree source;
  source.Set(kHome + "/docs", {Folder("Desktop")});
  source.Set(kHome + "/docs/Desktop", {});
  Browser browser(kHome, source);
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
  Browser browser(kHome, source);

  // The bad name sorts first.
  OpenByClicks(browser, 0);
  Expect(browser.Title() == std::string("a") + "\xEF\xBF\xBD" + "b");

  browser.Back();
  OpenByClicks(browser, 1);
  Expect(browser.Title() == std::string(125, 'n') + "\xE2\x80\xA6");
}

void TestAClickSelectsARow() {
  Tree source;
  Browser browser(kHome, source);

  Expect(!browser.Click(kATxt, 1).Shown());
  Expect(browser.Selected() == std::optional<std::size_t>(kATxt));
  Expect(!browser.Click(kPics, 1).Shown());
  Expect(browser.Selected() == std::optional<std::size_t>(kPics));
}

void TestAClickOfCount2OpensAFolderAndAddsItToTheHistory() {
  Tree source;
  Browser browser(kHome, source);

  Expect(!browser.Click(kDocs, 1).Shown());
  Expect(browser.Click(kDocs, 2).Shown());

  Expect(browser.Path() == kHome + "/docs");
  Expect(NamesOf(browser) == Names{"deep", "x.txt"});
  Expect(!browser.Selected());
  Expect(browser.CanGoBack());
  Expect(!browser.CanGoForward());
}

void TestAClickOfCount1OnTheSelectedRowOnlySelectsItAgain() {
  Tree source;
  Browser browser(kHome, source);

  Expect(!browser.Click(kDocs, 1).Shown());
  Expect(!browser.Click(kDocs, 1).Shown());

  Expect(browser.Path() == kHome);
  Expect(browser.Selected() == std::optional<std::size_t>(kDocs));
}

void TestAClickOfAnotherCountOnlySelects() {
  Tree source;
  Browser browser(kHome, source);

  Expect(!browser.Click(kDocs, 3).Shown());
  Expect(!browser.Click(kDocs, 0).Shown());

  Expect(browser.Path() == kHome);
  Expect(browser.Selected() == std::optional<std::size_t>(kDocs));
}

void TestAClickOfCount2OpensTheRowItIsOnWhateverWasSelected() {
  Tree source;
  Browser browser(kHome, source);

  Expect(!browser.Click(kDocs, 1).Shown());
  Expect(browser.Click(kPics, 2).Shown());

  Expect(browser.Path() == kHome + "/pics");
}

void TestADocumentIsNotShownByTwoClicksButActivatedByTheSecond() {
  Tree source;
  Browser browser(kHome, source);

  const Activation first = browser.Click(kATxt, 1);
  const Activation second = browser.Click(kATxt, 2);

  Expect(first.kind == Activation::Kind::kNone && first.path.empty());
  Expect(second.kind == Activation::Kind::kDocument);
  Expect(second.path == kHome + "/a.txt");
  Expect(!second.Shown());
  Expect(browser.Path() == kHome);
  Expect(!browser.CanGoBack());
  Expect(browser.Selected() == std::optional<std::size_t>(kATxt));
}

void TestAFolderActivationIsShownAndHasNoPath() {
  Tree source;
  Browser browser(kHome, source);
  browser.Click(kDocs, 1);

  const Activation opened = browser.Click(kDocs, 2);

  Expect(opened.kind == Activation::Kind::kFolderShown);
  Expect(opened.Shown() && opened.path.empty());
}

void TestACountOfOneOnTheSelectedDocumentOnlySelectsIt() {
  Tree source;
  Browser browser(kHome, source);

  Expect(browser.Click(kATxt, 1).kind == Activation::Kind::kNone);
  Expect(browser.Click(kATxt, 1).kind == Activation::Kind::kNone);
  Expect(browser.Click(kATxt, 3).kind == Activation::Kind::kNone);
}

void TestEnterOnTheSelectedDocumentGivesItsPath() {
  Tree source;
  Browser browser(kHome, source);
  browser.Click(kATxt, 1);

  const Activation entered = browser.Enter();

  Expect(entered.kind == Activation::Kind::kDocument);
  Expect(entered.path == kHome + "/a.txt");
  Expect(browser.Path() == kHome);
}

void TestALinkOrOtherRowIsNeverActivated() {
  Tree source;
  source.Set(kHome + "/pics",
             {Entry{"ln", Kind::kLink, 0}, Entry{"pipe", Kind::kOther, 0}});
  Browser browser(kHome, source);
  OpenByClicks(browser, kPics);

  for (const std::size_t row : {std::size_t{0}, std::size_t{1}}) {
    Expect(browser.Click(row, 1).kind == Activation::Kind::kNone);
    Expect(browser.Click(row, 2).kind == Activation::Kind::kNone);
    Expect(browser.Enter().kind == Activation::Kind::kNone);
  }
}

// The test is of the joined path: a name that isn't valid UTF-8 gives none,
// and so does a valid name in a folder whose own name isn't.
void TestAPathThatIsNotValidUtf8IsNeverActivated() {
  Tree source;
  source.Set(kHome + "/pics",
             {Document("bad\xff.txt"), Document("good-\xc3\xa9.txt"),
              Folder("d\xc3\x28")});
  source.Set(kHome + "/pics/d\xc3\x28", {Document("fine.txt")});
  Browser browser(kHome, source);
  OpenByClicks(browser, kPics);
  const std::vector<Row> &rows = browser.Rows();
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
  Browser browser(kHome, source);

  Expect(browser.Click(99, 2).kind == Activation::Kind::kNone);
  Expect(browser.Enter().kind == Activation::Kind::kNone);
}

void TestAClickOnNoRowChangesNothing() {
  Tree source;
  Browser browser(kHome, source);
  browser.Click(kATxt, 1);

  Expect(!browser.Click(99, 1).Shown());
  Expect(!browser.Click(99, 2).Shown());

  Expect(browser.Selected() == std::optional<std::size_t>(kATxt));
}

void TestEnterOpensTheSelectedFolder() {
  Tree source;
  Browser browser(kHome, source);
  browser.Click(kPics, 1);

  Expect(browser.Enter().Shown());

  Expect(browser.Path() == kHome + "/pics");
  Expect(browser.CanGoBack());
}

void TestEnterOnADocumentOrWithNoSelectionShowsNoFolder() {
  Tree source;
  Browser browser(kHome, source);

  Expect(!browser.Enter().Shown());
  browser.Click(kATxt, 1);
  Expect(!browser.Enter().Shown());

  Expect(browser.Path() == kHome);
  Expect(!browser.CanGoBack());
}

void TestDownWithNoSelectionSelectsTheFirstRowAndMovesOneAtATime() {
  Tree source;
  Browser browser(kHome, source);

  Expect(browser.Down());
  Expect(browser.Selected() == std::optional<std::size_t>(0));
  Expect(browser.Down());
  Expect(browser.Selected() == std::optional<std::size_t>(1));
}

void TestUpWithNoSelectionSelectsTheLastRowAndMovesOneAtATime() {
  Tree source;
  Browser browser(kHome, source);

  Expect(browser.Up());
  Expect(browser.Selected() == std::optional<std::size_t>(5));
  Expect(browser.Up());
  Expect(browser.Selected() == std::optional<std::size_t>(4));
}

void TestEachKeyDoesNothingAtItsEnd() {
  Tree source;
  Browser browser(kHome, source);
  browser.Click(0, 1);

  Expect(!browser.Up());
  Expect(browser.Selected() == std::optional<std::size_t>(0));

  browser.Click(5, 1);
  Expect(!browser.Down());
  Expect(browser.Selected() == std::optional<std::size_t>(5));
}

void TestTheKeysDoNothingInAFolderWithNoRows() {
  Tree source;
  Browser browser(kHome, source);
  OpenByClicks(browser, kEmpty);

  Expect(!browser.Down());
  Expect(!browser.Up());
  Expect(!browser.Selected());
}

void TestTheRowOfMoreItemsIsNeverSelected() {
  Tree source;
  source.Set(kHome, Numbered(10001));
  Browser browser(kHome, source);
  Expect(browser.Rows().size() == 10001);

  Expect(!browser.Click(10000, 1).Shown());
  Expect(!browser.Selected());
  Expect(browser.Up());
  Expect(browser.Selected() == std::optional<std::size_t>(9999));
  Expect(!browser.Down());
  Expect(browser.Selected() == std::optional<std::size_t>(9999));
}

void TestBackAndForwardMoveThroughTheHistory() {
  Tree source;
  Browser browser(kHome, source);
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
  Browser browser(kHome, source);
  OpenByClicks(browser, kDocs);
  OpenByClicks(browser, 0);
  browser.Back();

  browser.ShowPlace(2);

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
  Browser browser(kHome, source);
  OpenByClicks(browser, kDocs);
  browser.Back();

  OpenByClicks(browser, kPics);

  Expect(browser.Path() == kHome + "/pics");
  Expect(!browser.CanGoForward());
}

void TestAPlaceIsAddedToTheHistoryEvenWhenItIsShown() {
  Tree source;
  Browser browser(kHome, source);

  browser.ShowPlace(0);

  Expect(browser.Path() == kHome);
  Expect(browser.CanGoBack());
}

void TestAPlaceThatDoesNotExistIsIgnored() {
  Tree source;
  Browser browser(kHome, source);

  browser.ShowPlace(7);

  Expect(browser.Path() == kHome);
  Expect(!browser.CanGoBack());
}

void TestNothingGoesAboveTheHomeFolder() {
  Tree source;
  Browser browser(kHome, source);

  // `..` and `.` are no rows, so none can be entered; Back stops at home.
  for (const Row &row : browser.Rows()) {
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

void TestAFolderThatCantBeReadShowsItsErrorInPlaceOfTheList() {
  Tree source;
  Browser browser(kHome, source);

  OpenByClicks(browser, kLocked);

  Expect(browser.Path() == kHome + "/locked");
  Expect(browser.Rows().empty());
  Expect(browser.Message() ==
         "This folder can't be opened: " +
             std::error_code(EACCES, std::generic_category()).message());
  Expect(browser.Message() == "This folder can't be opened: Permission denied");
  Expect(!browser.Selected());
}

void TestAMissingFolderGivesItsOwnErrorAndBackStillWorks() {
  Tree source;
  source.Set(kHome, {Folder("gone")});
  Browser browser(kHome, source);

  OpenByClicks(browser, 0);

  Expect(browser.Message() ==
         "This folder can't be opened: No such file or directory");
  browser.Back();
  Expect(browser.Path() == kHome);
  Expect(browser.Message().empty());
  Expect(browser.Rows().size() == 1);
}

void TestAnEmptyFolderShowsThatItIsEmpty() {
  Tree source;
  Browser browser(kHome, source);

  OpenByClicks(browser, kEmpty);

  Expect(browser.Message() == "This folder is empty");
  Expect(browser.Rows().empty());
}

void TestAFolderOfOnlyDotNamesIsEmpty() {
  Tree source;
  source.Set(kHome + "/empty", {Document(".a"), Folder(".b")});
  Browser browser(kHome, source);

  OpenByClicks(browser, kEmpty);

  Expect(browser.Message() == "This folder is empty");
}

void TestAFolderWithEntriesHasNoMessage() {
  Tree source;
  Browser browser(kHome, source);

  Expect(browser.Message().empty());
  OpenByClicks(browser, kDocs);
  Expect(browser.Message().empty());
}

void TestEachFolderShownIsReadOnceAndBackReadsItAgain() {
  Tree source;
  Browser browser(kHome, source);
  OpenByClicks(browser, kDocs);
  Expect(source.ReadsOf(kHome + "/docs") == 1);

  browser.Back();
  Expect(source.ReadsOf(kHome) == 2);
  browser.Forward();
  Expect(source.ReadsOf(kHome + "/docs") == 2);
}

void TestTheSelectionIsClearedWhenTheFolderChanges() {
  Tree source;
  Browser browser(kHome, source);
  browser.Click(kATxt, 1);

  browser.ShowPlace(1);
  Expect(!browser.Selected());

  browser.Click(0, 1);
  browser.Back();
  Expect(!browser.Selected());
}

void TestAListingTheViewHoldsStaysTheOneItWasBuiltFor() {
  Tree source;
  Browser browser(kHome, source);
  const auto home = browser.Shown();

  OpenByClicks(browser, kDocs);

  Expect(home->Rows().size() == 6);
  Expect(!home->Rows().empty() && home->Rows().front().name == "docs");
  Expect(browser.Shown() != home);
  Expect(browser.Shown()->Rows().size() == 2);
}

// Covers: text-editor R25, R26: a folder at or below home is shown and added to
// the history.
void TestAFolderBelowHomeCanBeShownAtOnce() {
  Tree source;
  Browser browser(kHome, source);

  Expect(browser.ShowFolder(kHome + "/docs/deep"));

  Expect(browser.Path() == kHome + "/docs/deep");
  Expect(browser.Rows().size() == 1);
  Expect(browser.CanGoBack());
  browser.Back();
  Expect(browser.Path() == kHome);
}

// Covers: text-editor R25, R26: home itself is shown, and nothing outside it.
void TestAFolderOutsideHomeIsNeverShown() {
  Tree source;
  Browser browser(kHome, source);
  browser.ShowPlace(2);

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
  Browser browser(kHome, source);
  Expect(!browser.SelectedDocument().has_value());

  browser.Click(kATxt, 1);
  Expect(browser.SelectedDocument() ==
         std::optional<std::string>(kHome + "/a.txt"));

  browser.Click(kDocs, 1);
  Expect(!browser.SelectedDocument().has_value());
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestItStartsOnTheHomeFolderWithItsRows();
  TestTheSidebarHasSevenPlacesWithTheirDisplayNames();
  TestAPlaceShowsItsFolderAndIsTitledWithItsName();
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
  TestAPathThatIsNotValidUtf8IsNeverActivated();
  TestARowPastTheListIsNeverActivated();
  TestAClickOnNoRowChangesNothing();
  TestEnterOpensTheSelectedFolder();
  TestEnterOnADocumentOrWithNoSelectionShowsNoFolder();
  TestDownWithNoSelectionSelectsTheFirstRowAndMovesOneAtATime();
  TestUpWithNoSelectionSelectsTheLastRowAndMovesOneAtATime();
  TestEachKeyDoesNothingAtItsEnd();
  TestTheKeysDoNothingInAFolderWithNoRows();
  TestTheRowOfMoreItemsIsNeverSelected();
  TestBackAndForwardMoveThroughTheHistory();
  TestAFolderOrPlaceAddedAfterBackDropsEveryLaterOne();
  TestAFolderOpenedAfterBackDropsEveryLaterOne();
  TestAPlaceIsAddedToTheHistoryEvenWhenItIsShown();
  TestAPlaceThatDoesNotExistIsIgnored();
  TestNothingGoesAboveTheHomeFolder();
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
  return check_status();
}
