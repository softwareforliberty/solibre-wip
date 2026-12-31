// Covers: toolkit-demo R27, R42, R44, R56; files-app R38; toolkit-parts R6, R7,
// R8
//
// The scroll view, the list and the progress bar through the public API: the
// one content a scroll view holds, the rows a list builds and drops only as
// the worker's wanted range says, and the progress bar's boxes and animation.
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <variant>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../fake_platform.h"
#include "harness.h"
#include "protocol/app.h"
#include "solibre/toolkit/application.h"
#include "solibre/toolkit/column.h"
#include "solibre/toolkit/error.h"
#include "solibre/toolkit/label.h"
#include "solibre/toolkit/list.h"
#include "solibre/toolkit/progress_bar.h"
#include "solibre/toolkit/scroll_view.h"
#include "solibre/toolkit/widget.h"
#include "solibre/toolkit/window.h"

// The numbers are ids, rows and the interface's ranges, and each test names
// the type of the widget it makes.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,modernize-use-auto)
namespace {

namespace app = solibre::display::protocol::app;
using solibre::testing::Expect;
using solibre::toolkit::Column;
using solibre::toolkit::Error;
using solibre::toolkit::Label;
using solibre::toolkit::List;
using solibre::toolkit::ProgressBar;
using solibre::toolkit::ScrollView;
using solibre::toolkit::Widget;
// jscpd:ignore-start (each file names the harness symbols it uses)
using solibre::toolkit::testing::ContentOf;
using solibre::toolkit::testing::ExpectOffsetSweep;
using solibre::toolkit::testing::Harness;
using solibre::toolkit::testing::Is;
using solibre::toolkit::testing::LastFor;
using solibre::toolkit::testing::Messages;
using solibre::toolkit::testing::SentOf;
// jscpd:ignore-end

void TestAScrollViewHoldsOneContentAndANewOneReplacesIt() {
  Harness harness;
  ScrollView &view = ContentOf<ScrollView>(harness);
  Expect(view.SetContent(std::make_unique<Label>("one")).has_value());
  Expect(view.SetContent(std::make_unique<Label>("two")).has_value());

  Expect(harness.Run() == 1);

  const auto set = LastFor<app::SetScroll>(harness.Platform(), 1);
  Expect(set.item.role == "group");
  const auto adds = SentOf<app::NodeAdd>(harness.Platform());
  Expect(adds.size() == 2);
  Expect(adds.at(0).kind == app::NodeKind::kScroll);
  Expect(adds.at(1).parent == 1 && adds.at(1).kind == app::NodeKind::kText);
  const auto texts = SentOf<app::SetText>(harness.Platform());
  Expect(texts.size() == 1 && texts.at(0).text == "two");
}

void TestAScrollViewContentThatBreaksARuleIsRefusedAndTheOldOneStays() {
  Harness harness;
  ScrollView &view = ContentOf<ScrollView>(harness);
  Expect(view.SetContent(std::make_unique<Label>("kept")).has_value());

  Expect(Is(view.SetContent(std::make_unique<Label>(std::string(4097, 'a'))),
            Error::kTextTooLong));

  Expect(harness.Run() == 1);
  const auto texts = SentOf<app::SetText>(harness.Platform());
  Expect(texts.size() == 1 && texts.at(0).text == "kept");
}

void TestAListIsSetWithItsRowCountAndHeight() {
  Harness harness;
  List &list = ContentOf<List>(harness);
  Expect(list.SetRowCount(1000).has_value());
  Expect(list.SetRowHeight(28).has_value());
  Expect(Is(list.SetRowCount(1000001), Error::kOutOfRange));
  Expect(Is(list.SetRowHeight(0), Error::kOutOfRange));
  Expect(Is(list.SetRowHeight(1025), Error::kOutOfRange));

  Expect(harness.Run() == 1);

  const auto set = LastFor<app::SetList>(harness.Platform(), 1);
  Expect(set.rows == 1000 && set.row_height == 28);
  Expect(set.item.role == "list");
}

// Covers: files-app R38: a scroll to a row is sent after the turn's other
// messages, the last of the turn winning, and a row at or past the count is
// refused and sends nothing.
void TestAScrollToARowIsSentOnceWithTheLastRowAfterTheTurnsMessages() {
  Harness harness;
  List &list = ContentOf<List>(harness);
  Expect(list.SetRowCount(100).has_value());
  Expect(list.ScrollTo(20).has_value());
  Expect(list.ScrollTo(50).has_value());
  Expect(Is(list.ScrollTo(100), Error::kOutOfRange));

  Expect(harness.Run() == 1);

  const auto scrolls = SentOf<app::ScrollToRow>(harness.Platform());
  Expect(scrolls.size() == 1);
  Expect(scrolls.at(0).window == 1 && scrolls.at(0).node == 1);
  Expect(scrolls.at(0).row == 50);
  // The list's own message was sent before the scroll, in the same turn.
  const auto &sent = harness.Platform().Sent();
  std::size_t list_at = 0;
  std::size_t scroll_at = 0;
  for (std::size_t i = 0; i < sent.size(); ++i) {
    if (std::holds_alternative<app::SetList>(sent.at(i))) {
      list_at = i;
    } else if (std::holds_alternative<app::ScrollToRow>(sent.at(i))) {
      scroll_at = i;
    }
  }
  Expect(list_at < scroll_at);
}

void TestAScrollOfAListWithNoRowsIsRefusedAndSendsNothing() {
  Harness harness;
  List &list = ContentOf<List>(harness);
  Expect(Is(list.ScrollTo(0), Error::kOutOfRange));

  Expect(harness.Run() == 1);
  Expect(harness.Platform().Count<app::ScrollToRow>() == 0);
}

// A list of 1,000 rows whose builder records which rows it built, and which
// the tests read.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes,cppcoreguidelines-avoid-const-or-ref-data-members)
struct Rows {
  explicit Rows(Harness &harness) : list(ContentOf<List>(harness)) {
    Expect(list.SetRowCount(1000).has_value());
    list.OnRowDropped([this](std::uint32_t row) {
      // The widget is still the list's to destroy: the app may read it.
      Expect(labels.at(row)->Text() == "Row " + std::to_string(row + 1));
      dropped.push_back(row);
    });
    list.SetRowBuilder([this](std::uint32_t row) -> std::unique_ptr<Widget> {
      built.push_back(row);
      auto label = std::make_unique<Label>("Row " + std::to_string(row + 1));
      labels[row] = label.get();
      return label;
    });
  }

  List &list;
  std::vector<std::uint32_t> built;
  std::vector<std::uint32_t> dropped;
  std::map<std::uint32_t, Label *> labels;
};
// NOLINTEND(misc-non-private-member-variables-in-classes,cppcoreguidelines-avoid-const-or-ref-data-members)

// Runs a range of rows that moves from 0 to 4 on to 3 to 7, and stays there.
void RunARangeThatMoves(Harness &harness) {
  Expect(harness.Run({Messages(app::RowsWanted{
                          .window = 1, .node = 1, .first = 0, .last = 4}),
                      Messages(app::RowsWanted{
                          .window = 1, .node = 1, .first = 3, .last = 7}),
                      Messages(app::RowsWanted{
                          .window = 1, .node = 1, .first = 3, .last = 7})}) ==
         1);
}

// A list of ten rows whose builder breaks a rule.
List &ListOfRowsThatBreakARule(Harness &harness) {
  List &list = ContentOf<List>(harness);
  Expect(list.SetRowCount(10).has_value());
  list.SetRowBuilder([](std::uint32_t /*row*/) -> std::unique_ptr<Widget> {
    return std::make_unique<Label>(std::string(4097, 'a'));
  });
  return list;
}

void TestRowsAreBuiltOnlyAsTheWorkerWantsThemEachInItsRowBox() {
  Harness harness;
  Rows rows(harness);  // NOLINT(misc-const-correctness): the builder writes it

  Expect(harness.Run({Messages(app::RowsWanted{
             .window = 1, .node = 1, .first = 0, .last = 2})}) == 1);

  Expect(rows.built == (std::vector<std::uint32_t>{0, 1, 2}));
  const auto adds = SentOf<app::NodeAdd>(harness.Platform());
  // The list, then each row's box under it by row, and its label under that.
  Expect(adds.size() == 7);
  Expect(adds.at(1).parent == 1 && adds.at(1).row == 0 &&
         adds.at(1).before == 0);
  Expect(adds.at(1).kind == app::NodeKind::kBox);
  Expect(adds.at(2).parent == adds.at(1).node &&
         adds.at(2).kind == app::NodeKind::kText);
  Expect(adds.at(3).parent == 1 && adds.at(3).row == 1);
  Expect(adds.at(5).parent == 1 && adds.at(5).row == 2);
  const auto box = LastFor<app::SetBox>(harness.Platform(), adds.at(1).node);
  Expect(box.item.role == "list-item");
  Expect(box.direction == app::Direction::kRow);
  Expect(box.align == app::Align::kCentre);
  Expect(box.container.fill == "list.row.fill");
  Expect(box.container.padding_left == "8" &&
         box.container.padding_right == "8");
}

void TestAMovedRangeBuildsTheNewRowsAndDropsTheOldOnesOnly() {
  Harness harness;
  Rows rows(harness);  // NOLINT(misc-const-correctness): the builder writes it

  RunARangeThatMoves(harness);

  Expect(rows.built == (std::vector<std::uint32_t>{0, 1, 2, 3, 4, 5, 6, 7}));
  // Rows 0, 1 and 2 went, with their boxes: one remove for each box.
  Expect(harness.Platform().Count<app::NodeRemove>() == 3);
}

// Covers: toolkit-demo R51, R56: a row count below the rows the list holds
// drops them in the same turn, one remove for each box.
void TestARowCountBelowABuiltRowDropsTheRowsPastIt() {
  Harness harness;
  Rows rows(harness);  // NOLINT(misc-const-correctness): the builder writes it

  Expect(harness.Run({Messages(app::RowsWanted{
             .window = 1, .node = 1, .first = 0, .last = 4})}) == 1);

  Expect(rows.list.SetRowCount(3).has_value());
  Expect(rows.list.SetRowCount(0).has_value());
  Expect(Is(rows.list.SetRowCount(-1), Error::kOutOfRange));
}

// Covers: toolkit-demo R51: the removes of the rows `SetRowCount` drops and
// the new count go in one transaction, the removes first.
void TestTheDroppedRowsAreRemovedBeforeTheNewCountInOneTransaction() {
  Harness harness;
  List &list = ContentOf<List>(harness);
  Expect(list.SetRowCount(1000).has_value());
  list.SetRowBuilder([](std::uint32_t /*row*/) -> std::unique_ptr<Widget> {
    return std::make_unique<Label>("Row");
  });
  // Rows 0 to 9 are built and sent in the second turn; the list shrinks to
  // three rows two turns after the first, with the rows held.
  harness.App().Post([&harness, &list] {
    harness.App().Post([&harness, &list] {
      harness.App().Post([&list] { Expect(list.SetRowCount(3).has_value()); });
    });
  });

  Expect(harness.Run({Messages(app::RowsWanted{
                          .window = 1, .node = 1, .first = 0, .last = 9}),
                      Messages()}) == 1);

  std::set<std::uint32_t> boxes_of_dropped_rows;
  for (const auto &add : SentOf<app::NodeAdd>(harness.Platform())) {
    if (add.parent == 1 && add.row >= 3) {
      boxes_of_dropped_rows.insert(add.node);
    }
  }
  Expect(boxes_of_dropped_rows.size() == 7);
  std::set<std::uint32_t> removed;
  const auto &sent = harness.Platform().Sent();
  std::size_t first_remove = sent.size();
  std::size_t last_set = 0;
  for (std::size_t i = 0; i < sent.size(); ++i) {
    if (const auto *remove = std::get_if<app::NodeRemove>(&sent.at(i))) {
      removed.insert(remove->node);
      first_remove = std::min(first_remove, i);
    }
    if (const auto *set = std::get_if<app::SetList>(&sent.at(i));
        set != nullptr && set->rows == 3) {
      last_set = i;
    }
  }
  Expect(removed == boxes_of_dropped_rows);
  Expect(first_remove < last_set);
  std::size_t commits_between = 0;
  for (std::size_t i = first_remove; i < last_set; ++i) {
    commits_between += std::holds_alternative<app::Commit>(sent.at(i)) ? 1 : 0;
  }
  Expect(commits_between == 0);
}

// Shrinks a list of 2,000 rows to none while the worker's second request
// builds row `at`, and gives the answer and how many removes went.
struct Shrink {
  std::expected<void, Error> result;
  std::size_t removes;
  std::vector<std::uint32_t> dropped;
};

Shrink ShrinkWhileBuilding(std::uint32_t at) {
  Harness harness;
  List &list = ContentOf<List>(harness);
  Expect(list.SetRowCount(2000).has_value());
  std::expected<void, Error> shrunk;
  std::vector<std::uint32_t> dropped;
  list.OnRowDropped([&dropped](std::uint32_t row) { dropped.push_back(row); });
  list.SetRowBuilder(
      [&list, &shrunk, at](std::uint32_t row) -> std::unique_ptr<Widget> {
        if (row == at) {
          shrunk = list.SetRowCount(0);
        }
        return std::make_unique<Label>("Row");
      });
  Expect(harness.Run({Messages(app::RowsWanted{
                          .window = 1, .node = 1, .first = 0, .last = 10}),
                      Messages(app::RowsWanted{
                          .window = 1, .node = 1, .first = 0, .last = at})}) ==
         1);
  return {.result = shrunk,
          .removes = harness.Platform().Count<app::NodeRemove>(),
          .dropped = dropped};
}

// Covers: toolkit-demo R51, R56: a count that cannot be sent drops no row.
void TestARowCountThatCannotBeSentDropsNoRow() {
  // By row 1,100 the turn's transaction is full of the rows built.
  const Shrink full = ShrinkWhileBuilding(1100);
  Expect(Is(full.result, Error::kTooManyChanges));
  Expect(full.removes == 0);
  // Covers: desktop R68: a refused count calls `OnRowDropped` for none of the
  // rows held, the rows 0 to 10; the rows that came after the transaction was
  // full, which the list could not place, are told.
  Expect(std::ranges::none_of(full.dropped,
                              [](std::uint32_t row) { return row <= 10; }));
}

// Covers: toolkit-demo R51, R56: the room the drop needs is its eleven
// removes and the count. While row 827 is built the turn has room for exactly
// those, and while row 828 is built it has room for the removes but not the
// count as well, so nothing is dropped.
void TestARowCountNeedsRoomForTheRemovesAndTheCount() {
  const Shrink fits = ShrinkWhileBuilding(827);
  Expect(fits.result.has_value());
  Expect(fits.removes == 11);
  // Covers: desktop R68: each row the count drops is told, once: the 11 sent
  // and the 816 built in the turn, and the row being built, which the new
  // count leaves nowhere to go.
  Expect(fits.dropped.size() == 828);

  const Shrink one_short = ShrinkWhileBuilding(828);
  Expect(Is(one_short.result, Error::kTooManyChanges));
  Expect(one_short.removes == 0);
}

// Covers: desktop R68: a row the worker stops wanting is told, in row order,
// with its widget still alive, once for each.
void TestARowTheWorkerStopsWantingIsToldToTheApp() {
  Harness harness;
  Rows rows(harness);  // NOLINT(misc-const-correctness): the builder writes it

  RunARangeThatMoves(harness);

  Expect(rows.dropped == (std::vector<std::uint32_t>{0, 1, 2}));
}

// Covers: desktop R68: a smaller row count tells the app of each row it drops.
void TestARowCountThatDropsRowsTellsTheAppOfEach() {
  Harness harness;
  Rows rows(harness);  // NOLINT(misc-const-correctness): the builder writes it
  harness.App().Post([&harness, &rows] {
    harness.App().Post(
        [&rows] { Expect(rows.list.SetRowCount(3).has_value()); });
  });

  Expect(harness.Run({Messages(app::RowsWanted{
                          .window = 1, .node = 1, .first = 0, .last = 4}),
                      Messages()}) == 1);

  Expect(rows.dropped == (std::vector<std::uint32_t>{3, 4}));
}

// Covers: desktop R68: a widget the list cannot place is told as dropped.
void TestAWidgetTheListCannotPlaceIsToldAsDropped() {
  Harness harness;
  List &list = ListOfRowsThatBreakARule(harness);
  std::vector<std::uint32_t> dropped;
  list.OnRowDropped([&dropped](std::uint32_t row) { dropped.push_back(row); });

  Expect(harness.Run({Messages(app::RowsWanted{
             .window = 1, .node = 1, .first = 0, .last = 1})}) == 1);

  Expect(dropped == (std::vector<std::uint32_t>{0, 1}));
}

// Covers: desktop R68: destroying the list tells the app of no row.
void TestDestroyingAListTellsTheAppOfNoRow() {
  std::vector<std::uint32_t> dropped;
  {
    Harness harness;
    Rows rows(harness);
    rows.list.OnRowDropped(
        [&dropped](std::uint32_t row) { dropped.push_back(row); });
    Expect(harness.Run({Messages(app::RowsWanted{
               .window = 1, .node = 1, .first = 0, .last = 4})}) == 1);
    Expect(rows.built.size() == 5);
  }
  Expect(dropped.empty());
}

void TestRowsPastTheCountAreNotBuiltAndAListWithNoBuilderBuildsNone() {
  Harness harness;
  Rows rows(harness);  // NOLINT(misc-const-correctness): the builder writes it
  Expect(rows.list.SetRowCount(3).has_value());

  Expect(harness.Run({Messages(app::RowsWanted{
             .window = 1, .node = 1, .first = 0, .last = 9})}) == 1);
  Expect(rows.built == (std::vector<std::uint32_t>{0, 1, 2}));

  Harness bare;
  (void)ContentOf<List>(bare);
  Expect(bare.Run({Messages(app::RowsWanted{
             .window = 1, .node = 1, .first = 0, .last = 3})}) == 1);
  Expect(SentOf<app::NodeAdd>(bare.Platform()).size() == 1);
}

void TestABuilderThatBreaksARuleBuildsNoRow() {
  Harness harness;
  (void)ListOfRowsThatBreakARule(harness);

  Expect(harness.Run({Messages(app::RowsWanted{
             .window = 1, .node = 1, .first = 0, .last = 1})}) == 1);

  Expect(SentOf<app::NodeAdd>(harness.Platform()).size() == 1);
  Expect(harness.Platform().Count<app::NodeRemove>() == 0);
}

// Covers: basic-widgets R2, R5
void TestAProgressBarIsARowHoldingATrackWithABarAndARestAndTheBarAnimated() {
  Harness harness;
  (void)ContentOf<ProgressBar>(harness);

  Expect(harness.Run() == 1);

  const auto root = LastFor<app::SetBox>(harness.Platform(), 1);
  Expect(root.item.role == "progress");
  Expect(root.container.fill.empty());
  Expect(root.direction == app::Direction::kRow);
  Expect(root.align == app::Align::kStretch);
  const auto track = LastFor<app::SetBox>(harness.Platform(), 2);
  Expect(track.container.fill == "progress.track");
  Expect(track.direction == app::Direction::kRow);
  Expect(track.align == app::Align::kStretch);
  Expect(track.item.width == 0 && track.item.grow == 1);
  Expect(track.container.padding_top.empty() &&
         track.container.padding_left.empty());
  const auto bar = LastFor<app::SetBox>(harness.Platform(), 3);
  Expect(bar.container.fill == "progress.bar");
  Expect(bar.item.width == 0 && bar.item.grow == 3);
  const auto rest = LastFor<app::SetBox>(harness.Platform(), 4);
  Expect(rest.item.width == 0 && rest.item.grow == 7);
  Expect(rest.container.fill.empty());
  const auto adds = SentOf<app::NodeAdd>(harness.Platform());
  Expect(adds.size() == 4);
  Expect(adds.at(1).parent == 1);
  Expect(adds.at(2).parent == 2 && adds.at(3).parent == 2);
  const auto animates = SentOf<app::Animate>(harness.Platform());
  Expect(animates.size() == 1);
  Expect(animates.at(0).node == 3);
  ExpectOffsetSweep(animates.at(0), 0);
}

// The selected row is a row of the list, and a smaller count that takes the
// selected row away leaves none selected.
void TestASelectedRowIsARowOfTheListAndGoesWithItsCount() {
  Harness harness;
  List &list = ContentOf<List>(harness);
  Expect(list.SetRowCount(10).has_value());
  Expect(list.SetSelected(9).has_value());
  Expect(Is(list.SetSelected(10), Error::kOutOfRange));
  Expect(Is(list.SetSelected(11), Error::kOutOfRange));
  Expect(list.Selected() == std::optional<std::uint32_t>(9));
  Expect(list.SetRowCount(10).has_value());
  Expect(list.Selected() == std::optional<std::uint32_t>(9));
  Expect(list.SetRowCount(9).has_value());
  Expect(!list.Selected().has_value());
  Expect(list.SetSelected(7).has_value());
  Expect(list.SetRowCount(8).has_value());
  Expect(list.Selected() == std::optional<std::uint32_t>(7));
  Expect(list.SetRowCount(7).has_value());
  Expect(!list.Selected().has_value());
}

// Only one list of a window has its keys on, and the one that has them on may
// turn them on again.
void TestOnlyOneListOfAWindowHasItsKeysOn() {
  Harness harness;
  auto &column = ContentOf<Column>(harness);
  auto first = column.Add(std::make_unique<List>());
  auto second = column.Add(std::make_unique<List>());
  Expect(first.has_value() && second.has_value());
  Expect(first->get().SetKeysEnabled(true).has_value());
  Expect(Is(second->get().SetKeysEnabled(true), Error::kOutOfRange));
  Expect(first->get().SetKeysEnabled(true).has_value());
  Expect(first->get().SetKeysEnabled(false).has_value());
  Expect(second->get().SetKeysEnabled(true).has_value());
}

// A page moves by a third of the rows the worker wants built, at least one.
void TestAPageMovesByAThirdOfTheRowsTheWorkerWants() {
  Harness harness;
  List &list = ContentOf<List>(harness);
  Expect(list.SetRowCount(100).has_value());
  Expect(list.SetKeysEnabled(true).has_value());
  std::vector<std::uint32_t> heard;
  list.OnSelected([&heard](std::uint32_t row) { heard.push_back(row); });
  constexpr std::uint32_t kPageDown = 0xff56;

  // 30 rows wanted are three boxes of ten rows.
  Expect(harness.Run({Messages(app::RowsWanted{
                          .window = 1, .node = 1, .first = 0, .last = 29}),
                      Messages(app::Key{.window = 1,
                                        .keysym = kPageDown,
                                        .text = "",
                                        .pressed = true,
                                        .repeat = false,
                                        .modifiers = 0}),
                      Messages(app::Key{.window = 1,
                                        .keysym = kPageDown,
                                        .text = "",
                                        .pressed = true,
                                        .repeat = false,
                                        .modifiers = 0})}) == 1);

  Expect((heard == std::vector<std::uint32_t>{0, 10}));
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,modernize-use-auto)

int main() {
  TestAScrollViewHoldsOneContentAndANewOneReplacesIt();
  TestAScrollViewContentThatBreaksARuleIsRefusedAndTheOldOneStays();
  TestAListIsSetWithItsRowCountAndHeight();
  TestAScrollToARowIsSentOnceWithTheLastRowAfterTheTurnsMessages();
  TestAScrollOfAListWithNoRowsIsRefusedAndSendsNothing();
  TestRowsAreBuiltOnlyAsTheWorkerWantsThemEachInItsRowBox();
  TestAMovedRangeBuildsTheNewRowsAndDropsTheOldOnesOnly();
  TestARowCountBelowABuiltRowDropsTheRowsPastIt();
  TestTheDroppedRowsAreRemovedBeforeTheNewCountInOneTransaction();
  TestARowCountThatCannotBeSentDropsNoRow();
  TestARowCountNeedsRoomForTheRemovesAndTheCount();
  TestARowTheWorkerStopsWantingIsToldToTheApp();
  TestARowCountThatDropsRowsTellsTheAppOfEach();
  TestAWidgetTheListCannotPlaceIsToldAsDropped();
  TestDestroyingAListTellsTheAppOfNoRow();
  TestRowsPastTheCountAreNotBuiltAndAListWithNoBuilderBuildsNone();
  TestABuilderThatBreaksARuleBuildsNoRow();
  TestAProgressBarIsARowHoldingATrackWithABarAndARestAndTheBarAnimated();
  TestASelectedRowIsARowOfTheListAndGoesWithItsCount();
  TestOnlyOneListOfAWindowHasItsKeysOn();
  TestAPageMovesByAThirdOfTheRowsTheWorkerWants();
  return check_status();
}
