// Covers: toolkit-showcase R1, R2, R3, R8
//
// The sidebar list through the public API, against the fake worker: the rows
// it shows, a click selecting and telling the app, the selection the app sets,
// each refusal, and the row of the same value staying selected when the rows
// change.
// jscpd:ignore-start (each file names the headers it uses, as the include check
// asks)
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "harness.h"
#include "key_down.h"
#include "protocol/app.h"
#include "solibre/toolkit/column.h"
#include "solibre/toolkit/error.h"
#include "solibre/toolkit/list.h"
#include "solibre/toolkit/sidebar_list.h"
#include "solibre/toolkit/stock_icon.h"
// jscpd:ignore-end

// The numbers are rows, widths and ids.
// jscpd:ignore-start (each file names the symbols it uses)
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace app = solibre::display::protocol::app;
using solibre::testing::Expect;
using solibre::toolkit::Column;
using solibre::toolkit::Error;
using solibre::toolkit::List;
using solibre::toolkit::RowIcon;
using solibre::toolkit::SidebarEntry;
using solibre::toolkit::SidebarHeader;
using solibre::toolkit::SidebarList;
using solibre::toolkit::SidebarRow;
using solibre::toolkit::testing::Batch;
using solibre::toolkit::testing::ContentOf;
using solibre::toolkit::testing::Harness;
using solibre::toolkit::testing::Is;
using solibre::toolkit::testing::KeyDownOn;
using solibre::toolkit::testing::LastFor;
using solibre::toolkit::testing::Messages;
using solibre::toolkit::testing::SentOf;
// jscpd:ignore-end

constexpr const char *kFill = "sidebar.item";
constexpr const char *kFilled = "sidebar.item.fill.selected";

SidebarEntry<int> Header(std::string title) {
  return SidebarHeader{std::move(title)};
}

SidebarEntry<int> Page(std::string title, int value) {
  return SidebarRow<int>{.title = std::move(title),
                         .icon = std::nullopt,
                         .value = value,
                         .keywords = {},
                         .children = {}};
}

// A list of the header Pages, the rows Text (1) and Controls (2), the header
// Window and its row Sidebar (3), placed in a window.
SidebarList<int> &PlaceList(Harness &harness) {
  auto made = std::make_unique<SidebarList<int>>(harness.App());
  Expect(made->SetRows({Header("Pages"), Page("Text", 1), Page("Controls", 2),
                        Header("Window"), Page("Sidebar", 3)})
             .has_value());
  auto placed = harness.MakeWindow().SetContent(std::move(made));
  Expect(placed.has_value());
  return placed->get();
}

// The last `set-button` sent for the row labelled `title`.
app::SetButton ButtonOf(Harness &harness, const std::string &title) {
  app::SetButton found;
  bool seen = false;
  for (const auto &button : SentOf<app::SetButton>(harness.Platform())) {
    if (button.item.label == title) {
      found = button;
      seen = true;
    }
  }
  Expect(seen);
  return found;
}

// The node of the row labelled `title` in the list `PlaceList` places: a run
// gives the same ids each time.
std::uint32_t NodeOf(const std::string &title) {
  Harness harness;
  (void)PlaceList(harness);
  Expect(harness.Run() == 1);
  return ButtonOf(harness, title).node;
}

Batch Click(std::uint32_t node) {
  return Messages(app::Region{.window = 1,
                              .region = node,
                              .kind = app::RegionKind::kClicked,
                              .count = 1});
}

void TestEachPageRowIsAButtonOfItsTitleAndAHeaderIsATextInTheWindowTitleFont() {
  Harness harness;
  (void)PlaceList(harness);

  Expect(harness.Run() == 1);

  for (const char *title : {"Text", "Controls", "Sidebar"}) {
    Expect(ButtonOf(harness, title).container.fill == kFill);
  }
  std::vector<std::string> headers;
  for (const auto &text : SentOf<app::SetText>(harness.Platform())) {
    if (text.font == "font.window.title") {
      Expect(text.colour == "text.secondary");
      headers.push_back(text.text);
    }
  }
  Expect(headers == (std::vector<std::string>{"Pages", "Window"}));
}

void TestTheListIsFilledSidebarFill() {
  Harness harness;
  (void)PlaceList(harness);

  Expect(harness.Run() == 1);

  const auto boxes = SentOf<app::SetBox>(harness.Platform());
  Expect(std::ranges::any_of(boxes, [](const app::SetBox &box) {
    return box.container.fill == "sidebar.fill";
  }));
}

void TestAClickSelectsTheRowAndCallsTheHandlerWithItsValue() {
  Harness harness;
  SidebarList<int> &list = PlaceList(harness);
  std::vector<int> heard;
  list.OnSelected([&heard](int value) { heard.push_back(value); });

  Expect(harness.Run({Click(NodeOf("Controls"))}) == 1);

  Expect(list.Selected() == std::optional<int>(2));
  Expect(heard == std::vector<int>{2});
  Expect(ButtonOf(harness, "Controls").container.fill == kFilled);
  Expect(ButtonOf(harness, "Text").container.fill == kFill);
}

void TestAClickOnASelectedRowCallsTheHandlerAgain() {
  Harness harness;
  SidebarList<int> &list = PlaceList(harness);
  std::vector<int> heard;
  list.OnSelected([&heard](int value) { heard.push_back(value); });
  const std::uint32_t text = NodeOf("Text");

  Expect(harness.Run({Click(text), Click(text)}) == 1);

  Expect(list.Selected() == std::optional<int>(1));
  Expect(heard == (std::vector<int>{1, 1}));
}

void TestSetSelectedSelectsWithoutCallingTheHandlerAndRefusesAValueNoRowHas() {
  Harness harness;
  SidebarList<int> &list = PlaceList(harness);
  int heard = 0;
  list.OnSelected([&heard](int) { ++heard; });

  Expect(list.SetSelected(3).has_value());
  Expect(list.Selected() == std::optional<int>(3));
  Expect(Is(list.SetSelected(9), Error::kOutOfRange));
  Expect(list.Selected() == std::optional<int>(3));
  Expect(list.SetSelected(std::nullopt).has_value());
  Expect(!list.Selected());
  Expect(harness.Run() == 1);

  Expect(heard == 0);
}

void TestTheRowOfTheSameValueStaysSelectedWhenTheRowsChange() {
  Harness harness;
  SidebarList<int> &list = PlaceList(harness);
  Expect(list.SetSelected(2).has_value());

  Expect(list.SetRows({Page("Sidebar", 3), Page("Controls renamed", 2)})
             .has_value());
  Expect(list.Selected() == std::optional<int>(2));
  Expect(harness.Run() == 1);

  Expect(ButtonOf(harness, "Controls renamed").container.fill == kFilled);
}

void TestTheSelectionIsClearedWhenItsValueIsGoneFromTheRows() {
  Harness harness;
  SidebarList<int> &list = PlaceList(harness);
  Expect(list.SetSelected(2).has_value());

  Expect(list.SetRows({Page("Text", 1), Page("Sidebar", 3)}).has_value());

  Expect(!list.Selected());
}

void TestAValueShownTwiceSelectsItsFirstRow() {
  Harness harness;
  SidebarList<int> &list = PlaceList(harness);

  Expect(list.SetRows({Page("First", 7), Page("Second", 7)}).has_value());
  Expect(list.SetSelected(7).has_value());
  Expect(harness.Run() == 1);

  Expect(ButtonOf(harness, "First").container.fill == kFilled);
  Expect(ButtonOf(harness, "Second").container.fill == kFill);
}

void TestARowThatIsRefusedChangesNothing() {
  Harness harness;
  SidebarList<int> &list = PlaceList(harness);
  Expect(list.SetSelected(1).has_value());

  Expect(Is(list.SetRows({Page("", 1)}), Error::kOutOfRange));
  Expect(
      Is(list.SetRows({Page(std::string(256, 'x'), 1)}), Error::kOutOfRange));
  std::vector<SidebarEntry<int>> many;
  many.reserve(513);
  for (int each = 0; each < 513; ++each) {
    many.push_back(Page("Row", each));
  }
  Expect(Is(list.SetRows(std::move(many)), Error::kOutOfRange));
  Expect(Is(list.SetRows(
                {SidebarRow<int>{.title = "Words",
                                 .icon = std::nullopt,
                                 .value = 1,
                                 .keywords = std::vector<std::string>(17, "k"),
                                 .children = {}}}),
            Error::kOutOfRange));
  Expect(Is(list.SetRows({SidebarRow<int>{.title = "Icon",
                                          .icon = RowIcon::Bundle(""),
                                          .value = 1,
                                          .keywords = {},
                                          .children = {}}}),
            Error::kOutOfRange));
  Expect(list.Selected() == std::optional<int>(1));
  Expect(harness.Run() == 1);

  Expect(ButtonOf(harness, "Text").container.fill == kFilled);
}

constexpr std::uint32_t kUp = 0xff52;
constexpr std::uint32_t kDown = 0xff54;
constexpr std::uint32_t kLeft = 0xff51;
constexpr std::uint32_t kRight = 0xff53;
constexpr std::uint32_t kHome = 0xff50;
constexpr std::uint32_t kEnd = 0xff57;

// The header Content, the rows Text (1), Controls (2) with the children
// Checkbox (21) and Radio group (22), and Sidebar (3).
SidebarList<int> &PlaceTree(Harness &harness) {
  auto made = std::make_unique<SidebarList<int>>(harness.App());
  std::vector<SidebarEntry<int>> entries;
  entries.push_back(Header("Content"));
  entries.push_back(Page("Text", 1));
  SidebarRow<int> controls{
      .title = "Controls",
      .icon = std::nullopt,
      .value = 2,
      .keywords = {"buttons"},
      .children = {
          {.title = "Checkbox", .value = 21, .keywords = {}},
          {.title = "Radio group", .value = 22, .keywords = {"options"}}}};
  entries.emplace_back(std::move(controls));
  entries.push_back(Page("Sidebar", 3));
  Expect(made->SetRows(std::move(entries)).has_value());
  auto placed = harness.MakeWindow().SetContent(std::move(made));
  Expect(placed.has_value());
  return placed->get();
}

// The node of each button of `PlaceTree` by its label.
std::map<std::string, std::uint32_t> TreeNodes() {
  Harness harness;
  (void)PlaceTree(harness);
  Expect(harness.Run() == 1);
  std::map<std::string, std::uint32_t> nodes;
  for (const auto &button : SentOf<app::SetButton>(harness.Platform())) {
    nodes[button.item.label] = button.node;
  }
  // A button that is missing fails here, not as an abort in a later lookup.
  for (const char *label : {"Text", "Controls", "Sidebar", "Checkbox",
                            "Radio group", "Expand Controls"}) {
    Expect(nodes.contains(label));
    nodes.try_emplace(label, 0);
  }
  return nodes;
}

// Whether the box that holds the row button `node` is hidden.
bool RowHidden(Harness &harness, std::uint32_t node) {
  for (const auto &add : SentOf<app::NodeAdd>(harness.Platform())) {
    if (add.node == node) {
      return LastFor<app::SetBox>(harness.Platform(), add.parent).hidden;
    }
  }
  Expect(false);
  return false;
}

// A window of `PlaceTree`, the node of each of its buttons by label, and the
// values the app is told of.
// A plain fixture: its members are what the tests use.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
struct Tree {
  std::map<std::string, std::uint32_t> nodes = TreeNodes();
  Harness harness;
  SidebarList<int> &list = PlaceTree(harness);
  std::vector<int> heard;

  Tree() {
    list.OnSelected([this](int value) { heard.push_back(value); });
  }
  Tree(const Tree &) = delete;
  Tree &operator=(const Tree &) = delete;
  Tree(Tree &&) = delete;
  Tree &operator=(Tree &&) = delete;
  ~Tree() = default;

  [[nodiscard]] std::uint32_t Node(const std::string &label) const {
    return nodes.at(label);
  }
  bool Hidden(const std::string &label) {
    return RowHidden(harness, Node(label));
  }
  // Whether a SetBox of the run sets the Tab stop to the button `label`.
  bool TabStopIs(const std::string &label) {
    return std::ranges::any_of(
        SentOf<app::SetBox>(harness.Platform()), [&](const app::SetBox &box) {
          return std::cmp_equal(box.focus_stop, Node(label));
        });
  }
  // The nodes the worker was asked to focus, in order.
  std::vector<std::uint32_t> Focused() {
    std::vector<std::uint32_t> focused;
    for (const auto &each : SentOf<app::FocusField>(harness.Platform())) {
      focused.push_back(each.node);
    }
    return focused;
  }
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

using solibre::toolkit::ParentClick;

void TestRowsStartCollapsedAndTheArrowOfAParentExpandsItsChildrenAndSelectsNothing() {
  Tree tree;

  Expect(tree.harness.Run({Click(tree.Node("Expand Controls"))}) == 1);

  Expect(!tree.Hidden("Text"));
  Expect(!tree.Hidden("Checkbox"));
  Expect(!tree.Hidden("Radio group"));
  Expect(tree.heard.empty() && !tree.list.Selected());
}

void TestAChildStaysHiddenWhileItsParentIsCollapsed() {
  Tree tree;

  Expect(tree.harness.Run() == 1);

  Expect(tree.Hidden("Checkbox"));
  Expect(tree.Hidden("Radio group"));
}

void TestSetExpandedExpandsAParentAndRefusesAValueThatIsNoParents() {
  Tree tree;

  Expect(tree.list.SetExpanded(2, true).has_value());
  Expect(Is(tree.list.SetExpanded(1, true), Error::kOutOfRange));
  Expect(Is(tree.list.SetExpanded(99, true), Error::kOutOfRange));
  Expect(tree.harness.Run() == 1);

  Expect(!tree.Hidden("Checkbox"));
  Expect(ButtonOf(tree.harness, "Collapse Controls").node ==
         tree.Node("Expand Controls"));
}

void TestSelectingAChildExpandsItsParent() {
  Tree tree;

  Expect(tree.list.SetSelected(22).has_value());
  Expect(tree.harness.Run() == 1);

  Expect(!tree.Hidden("Radio group"));
  Expect(ButtonOf(tree.harness, "Radio group").container.fill == kFilled);
}

void TestAClickOnAParentSelectsItByDefault() {
  Tree tree;

  Expect(tree.harness.Run({Click(tree.Node("Controls"))}) == 1);

  Expect(tree.list.Selected() == std::optional<int>(2));
  Expect(tree.heard == std::vector<int>{2});
}

void TestAClickOnAParentOnlyExpandsItInThatMode() {
  Tree tree;
  tree.list.SetParentClick(ParentClick::kOnlyExpands);

  Expect(tree.harness.Run({Click(tree.Node("Controls"))}) == 1);

  Expect(!tree.list.Selected() && tree.heard.empty());
  Expect(!tree.Hidden("Checkbox"));
}

void TestChangingWhatAParentClickDoesKeepsTheSelection() {
  Tree tree;
  Expect(tree.list.SetSelected(1).has_value());

  tree.list.SetParentClick(ParentClick::kOnlyExpands);

  Expect(tree.list.Selected() == std::optional<int>(1));
}

void TestCollapsingTheParentOfTheSelectedChildFillsTheParentAndKeepsTheSelection() {
  Tree tree;
  Expect(tree.list.SetSelected(21).has_value());

  Expect(tree.harness.Run({Click(tree.Node("Expand Controls"))}) == 1);

  Expect(tree.list.Selected() == std::optional<int>(21));
  Expect(tree.heard.empty());
  Expect(tree.Hidden("Checkbox"));
  Expect(ButtonOf(tree.harness, "Controls").container.fill == kFilled);
}

void TestASearchShowsOnlyTheMatchingRowsTheirParentsAndTheirHeaders() {
  Tree tree;

  tree.list.SetSearchText("OPTIONS");
  Expect(tree.harness.Run() == 1);

  Expect(tree.Hidden("Text"));
  Expect(!tree.Hidden("Controls"));
  Expect(!tree.Hidden("Radio group"));
  Expect(tree.Hidden("Checkbox"));
  Expect(tree.Hidden("Sidebar"));
  Expect(tree.list.FirstMatching() == std::optional<int>(22));
}

void TestASearchThatMatchesNothingShowsNoMatches() {
  Tree tree;

  tree.list.SetSearchText("zzz");
  Expect(!tree.list.FirstMatching());
  Expect(tree.harness.Run() == 1);

  Expect(tree.Hidden("Text"));
  Expect(std::ranges::any_of(
      SentOf<app::SetText>(tree.harness.Platform()),
      [](const app::SetText &text) { return text.text == "No matches"; }));
}

void TestEmptySearchTextShowsTheRowsAgainWithTheExpansionTheyHad() {
  Tree tree;
  tree.list.SetSearchText("zzz");

  tree.list.SetSearchText("");
  Expect(tree.harness.Run() == 1);

  Expect(!tree.Hidden("Text"));
  Expect(tree.Hidden("Checkbox"));
}

void TestTheListIsOneTabStopOnTheSelectedRow() {
  Tree tree;
  Expect(tree.list.SetSelected(3).has_value());

  Expect(tree.harness.Run() == 1);

  Expect(tree.TabStopIs("Sidebar"));
}

// Covers: toolkit-showcase R4: the worker refuses a box whose Tab stop it does
// not hold yet, so the node message of the stop comes before the box names it.
void TestTheTabStopIsAddedBeforeTheBoxNamesIt() {
  Tree tree;

  Expect(tree.harness.Run() == 1);

  const std::int32_t stop = static_cast<std::int32_t>(tree.Node("Text"));
  bool added = false;
  bool named_before_added = false;
  for (const auto &message : tree.harness.Platform().Sent()) {
    if (const auto *add = std::get_if<app::NodeAdd>(&message)) {
      added = added || std::cmp_equal(add->node, stop);
    } else if (const auto *box = std::get_if<app::SetBox>(&message)) {
      named_before_added =
          named_before_added || (box->focus_stop == stop && !added);
    }
  }
  Expect(added);
  Expect(!named_before_added);
}

void TestTheListIsOneTabStopOnTheFirstRowWhenNoneIsSelected() {
  Tree tree;

  Expect(tree.harness.Run() == 1);

  Expect(tree.TabStopIs("Text"));
}

void TestDownAndUpSelectTheNextAndPreviousRowAndMoveTheFocus() {
  Tree tree;
  Expect(tree.list.SetSelected(1).has_value());

  Expect(tree.harness.Run({KeyDownOn(kDown, tree.Node("Text")),
                           KeyDownOn(kUp, tree.Node("Controls")),
                           KeyDownOn(kUp, tree.Node("Text"))}) == 1);

  Expect(tree.heard == (std::vector<int>{2, 1}));
  Expect(tree.list.Selected() == std::optional<int>(1));
  Expect(tree.Focused() == (std::vector<std::uint32_t>{tree.Node("Controls"),
                                                       tree.Node("Text")}));
}

// A window of a `List` with its keys on, and under it a sidebar list of the
// rows Text (selected) and Controls.
// A plain fixture: its members are what the tests use.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
struct Beside {
  Beside() {
    auto &column = ContentOf<Column>(harness);
    auto files = column.Add(std::make_unique<List>());
    auto sidebar =
        column.Add(std::make_unique<SidebarList<int>>(harness.App()));
    Expect(files.has_value() && sidebar.has_value());
    list = &files->get();
    pages = &sidebar->get();
    Expect(pages->SetRows({Page("Text", 1), Page("Controls", 2)}).has_value());
    Expect(list->SetRowCount(10).has_value());
    Expect(list->SetKeysEnabled(true).has_value());
    Expect(list->SetSelected(4).has_value());
    Expect(pages->SetSelected(1).has_value());
  }

  Harness harness;
  List *list = nullptr;
  SidebarList<int> *pages = nullptr;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

// Covers: toolkit-showcase R4: a sidebar list does not count as the window's
// one list with its keys on, and a Down on one of its rows moves its own
// selection and reaches no other list of the window.
void TestAKeyOnASidebarRowReachesNoOtherListOfTheWindow() {
  // The node of the Text row, which a run of the same window gives.
  Beside probe;
  Expect(probe.harness.Run() == 1);
  const std::uint32_t text = ButtonOf(probe.harness, "Text").node;

  Beside beside;
  std::vector<std::uint32_t> heard;
  beside.list->OnSelected(
      [&heard](std::uint32_t row) { heard.push_back(row); });

  Expect(beside.harness.Run({KeyDownOn(kDown, text)}) == 1);

  Expect(beside.pages->Selected() == std::optional<int>(2));
  Expect(heard.empty());
  Expect(beside.list->Selected() == std::optional<std::uint32_t>(4));
  Expect(SentOf<app::ScrollToRow>(beside.harness.Platform()).empty());
}

void TestHomeAndEndSelectTheFirstAndLastRowAndTheEndsStop() {
  Tree tree;

  Expect(tree.harness.Run({KeyDownOn(kEnd, tree.Node("Text")),
                           KeyDownOn(kDown, tree.Node("Sidebar")),
                           KeyDownOn(kHome, tree.Node("Sidebar")),
                           KeyDownOn(kUp, tree.Node("Text"))}) == 1);

  Expect(tree.heard == (std::vector<int>{3, 1}));
}

void TestRightExpandsAParentAndLeftMovesFromAChildToItsParent() {
  Tree tree;
  Expect(tree.list.SetSelected(2).has_value());

  Expect(tree.harness.Run({KeyDownOn(kRight, tree.Node("Controls")),
                           KeyDownOn(kDown, tree.Node("Controls")),
                           KeyDownOn(kLeft, tree.Node("Checkbox"))}) == 1);

  Expect(tree.list.Selected() == std::optional<int>(2));
  Expect(!tree.Hidden("Checkbox"));
}

void TestAKeyWithTheFocusOutsideTheListOrAReleaseIsNotTaken() {
  Tree tree;
  app::Key release{.window = 1,
                   .keysym = kDown,
                   .text = "",
                   .pressed = false,
                   .repeat = false,
                   .modifiers = 0,
                   .focus = static_cast<std::int32_t>(tree.Node("Text"))};

  Expect(tree.harness.Run({Messages(app::Key{.window = 1,
                                             .keysym = kDown,
                                             .text = "",
                                             .pressed = true,
                                             .repeat = false,
                                             .modifiers = 0,
                                             .focus = -1}),
                           Messages(release)}) == 1);

  Expect(tree.heard.empty() && !tree.list.Selected());
}

void TestInOnlyExpandsModeAKeyMovesTheRingToAParentWithoutSelectingIt() {
  Tree tree;
  tree.list.SetParentClick(ParentClick::kOnlyExpands);
  Expect(tree.list.SetSelected(1).has_value());

  Expect(tree.harness.Run({KeyDownOn(kDown, tree.Node("Text"))}) == 1);

  Expect(tree.heard.empty() && tree.list.Selected() == std::optional<int>(1));
  Expect(tree.Focused() == std::vector<std::uint32_t>{tree.Node("Controls")});
}

void TestARowWithAStockIconShowsItAndAnUnreadableIconKeepsItsPlaceEmpty() {
  Harness harness;
  harness.Platform().SealPixels(true);
  harness.Platform().icons.AddThemeIcon("/theme", "sidebar", 16);
  auto made = std::make_unique<SidebarList<int>>(harness.App());
  std::vector<SidebarEntry<int>> entries;
  entries.emplace_back(SidebarRow<int>{
      .title = "With",
      .icon = RowIcon::Stock(solibre::toolkit::StockIcon::kSidebar),
      .value = 1,
      .keywords = {},
      .children = {}});
  entries.emplace_back(SidebarRow<int>{.title = "Missing",
                                       .icon = RowIcon::Bundle("missing"),
                                       .value = 2,
                                       .keywords = {},
                                       .children = {}});
  entries.emplace_back(SidebarRow<int>{.title = "Plain",
                                       .icon = std::nullopt,
                                       .value = 3,
                                       .keywords = {},
                                       .children = {}});
  Expect(made->SetRows(std::move(entries)).has_value());
  Expect(harness.MakeWindow().SetContent(std::move(made)).has_value());

  Expect(harness.Run() == 1);

  Expect(SentOf<app::SetSurfaceOut>(harness.Platform()).size() == 1);
  Expect(ButtonOf(harness, "Missing").node != 0);
  // A picture for each row that names an icon, the unreadable one included,
  // so a title stays where Files' rows drew it; "Plain" names none.
  const auto adds = SentOf<app::NodeAdd>(harness.Platform());
  Expect(std::ranges::count_if(adds, [](const app::NodeAdd &add) {
           return add.kind == app::NodeKind::kSurface;
         }) == 2);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestAKeyOnASidebarRowReachesNoOtherListOfTheWindow();
  TestARowWithAStockIconShowsItAndAnUnreadableIconKeepsItsPlaceEmpty();
  TestRowsStartCollapsedAndTheArrowOfAParentExpandsItsChildrenAndSelectsNothing();
  TestAChildStaysHiddenWhileItsParentIsCollapsed();
  TestSetExpandedExpandsAParentAndRefusesAValueThatIsNoParents();
  TestSelectingAChildExpandsItsParent();
  TestAClickOnAParentSelectsItByDefault();
  TestAClickOnAParentOnlyExpandsItInThatMode();
  TestChangingWhatAParentClickDoesKeepsTheSelection();
  TestCollapsingTheParentOfTheSelectedChildFillsTheParentAndKeepsTheSelection();
  TestASearchShowsOnlyTheMatchingRowsTheirParentsAndTheirHeaders();
  TestASearchThatMatchesNothingShowsNoMatches();
  TestEmptySearchTextShowsTheRowsAgainWithTheExpansionTheyHad();
  TestTheListIsOneTabStopOnTheSelectedRow();
  TestTheTabStopIsAddedBeforeTheBoxNamesIt();
  TestTheListIsOneTabStopOnTheFirstRowWhenNoneIsSelected();
  TestDownAndUpSelectTheNextAndPreviousRowAndMoveTheFocus();
  TestHomeAndEndSelectTheFirstAndLastRowAndTheEndsStop();
  TestRightExpandsAParentAndLeftMovesFromAChildToItsParent();
  TestAKeyWithTheFocusOutsideTheListOrAReleaseIsNotTaken();
  TestInOnlyExpandsModeAKeyMovesTheRingToAParentWithoutSelectingIt();
  TestAClickOnASelectedRowCallsTheHandlerAgain();
  TestSetSelectedSelectsWithoutCallingTheHandlerAndRefusesAValueNoRowHas();
  TestTheRowOfTheSameValueStaysSelectedWhenTheRowsChange();
  TestTheSelectionIsClearedWhenItsValueIsGoneFromTheRows();
  TestAValueShownTwiceSelectsItsFirstRow();
  TestARowThatIsRefusedChangesNothing();
  TestEachPageRowIsAButtonOfItsTitleAndAHeaderIsATextInTheWindowTitleFont();
  TestTheListIsFilledSidebarFill();
  TestAClickSelectsTheRowAndCallsTheHandlerWithItsValue();
  return check_status();
}
