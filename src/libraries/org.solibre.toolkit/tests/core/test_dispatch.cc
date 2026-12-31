// Covers: toolkit-parts R50, R51; toolkit-demo R35, R42, R47, R57, text-editor
// R10, R12, system-settings R14, spreadsheet R33, R34; files-app R44
//
// Each worker message reaches the events of the node or the window it names:
// a region, an edit (accepted or amended with its serial), a submit, the rows
// wanted, a resize and a close.
#include "core/dispatch.h"

#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../support.h"
#include "core/active_stack.h"
#include "core/box_presses.h"
#include "core/edits.h"
#include "core/grid_editor.h"
#include "core/node_state.h"
#include "core/text_events.h"
#include "core/typing_steps.h"
#include "core/window_model.h"
#include "protocol/app.h"
#include "scene/rules.h"
#include "solibre/toolkit/modifiers.h"
#include "solibre/toolkit/types.h"

// The numbers are ids, rows and serials.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace app = solibre::display::protocol::app;
namespace scene = solibre::display::scene;
using solibre::testing::Expect;
using solibre::toolkit::AreaRefusal;
using solibre::toolkit::Cell;
using solibre::toolkit::CellKind;
using solibre::toolkit::Click;
using solibre::toolkit::Key;
using solibre::toolkit::Modifier;
using solibre::toolkit::Modifiers;
using solibre::toolkit::Size;
namespace edit = solibre::toolkit::detail::edit;
// jscpd:ignore-start (each file names the symbols it uses)
using solibre::toolkit::detail::ActiveStack;
using solibre::toolkit::detail::BoxPresses;
using solibre::toolkit::detail::Dispatch;
using solibre::toolkit::detail::NodeState;
using solibre::toolkit::detail::PendingChanges;
using solibre::toolkit::detail::Placement;
using solibre::toolkit::detail::Properties;
using solibre::toolkit::detail::WindowModel;
// jscpd:ignore-end
using solibre::toolkit::detail::WindowSpec;
// jscpd:ignore-start (each file names the symbols it uses)
using solibre::toolkit::testing::As;
using solibre::toolkit::testing::FakeNodeEvents;
using solibre::toolkit::testing::FakeStack;
using solibre::toolkit::testing::FakeTextMemory;
using solibre::toolkit::testing::FakeWindowEvents;
using solibre::toolkit::testing::Is;
using solibre::toolkit::testing::MakeNode;
using solibre::toolkit::testing::TakeFocus;
// jscpd:ignore-end
using scene::Kind;

// The window each fixture opens: titled, 400 by 300 units, resizable down to
// 200 by 100.
WindowSpec TitledWindow() {
  return WindowSpec{.title = "Title",
                    .size = {.width = 400, .height = 300},
                    .minimum = {.width = 200, .height = 100},
                    .resizable = true};
}

// One window with a node of the kind the dispatch addresses; the tests read
// and set its parts.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
struct Fixture {
  PendingChanges pending;
  FakeWindowEvents window_events;
  WindowModel model{1, TitledWindow(), &window_events, pending};
  std::map<std::uint32_t, WindowModel *> windows{{1, &model}};
  std::set<std::uint32_t> closing;
  FakeTextMemory memory;
  ActiveStack stacks;
  BoxPresses presses;
  Dispatch dispatch{windows, closing, stacks, presses};
  FakeNodeEvents events;
  std::unique_ptr<NodeState> node;

  explicit Fixture(Kind kind = Kind::kField) : node(MakeNode(kind, &events)) {
    Expect(model.Root().Adopt(*node).has_value());
    (void)model.Flush();
    pending.Reset();
  }

  // A click on the node, as the worker sends it.
  void ClickNode() {
    dispatch.Handle(app::Region{.window = 1,
                                .region = node->Id(),
                                .kind = app::RegionKind::kClicked,
                                .count = 1});
  }
  // Sets the text of the node's area and takes it to send to the worker.
  void SendAreaText(const std::string &text) {
    Expect(node->Area()->Set(text, memory).has_value());
    Expect(node->Area()->TakeToSend().has_value());
  }
  // The worker's answer that the node's area took its waiting text.
  void AreaTaken() {
    dispatch.Handle(app::AreaSet{.window = 1, .node = node->Id()});
  }
  // The worker's refusal, for want of memory, of the node's area's text.
  void AreaRefusedForMemory() {
    dispatch.Handle(app::AreaRefused{
        .window = 1, .node = node->Id(), .reason = app::AreaRefusal::kMemory});
  }
};

// One window with no events, which the dispatch addresses.
struct Bare {
  std::set<std::uint32_t> closing;
  PendingChanges pending;
  WindowModel model{1, TitledWindow(), nullptr, pending};
  std::map<std::uint32_t, WindowModel *> windows{{1, &model}};
  ActiveStack stacks;
  BoxPresses presses;
  Dispatch dispatch{windows, closing, stacks, presses};
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

void TestARegionReachesTheNodeItNames() {
  Fixture fixture(Kind::kRegion);
  fixture.dispatch.Handle(app::Region{.window = 1,
                                      .region = fixture.node->Id(),
                                      .kind = app::RegionKind::kPressed,
                                      .count = 0});
  fixture.dispatch.Handle(app::Region{.window = 1,
                                      .region = fixture.node->Id(),
                                      .kind = app::RegionKind::kClicked,
                                      .count = 2});

  Expect(fixture.events.regions.size() == 2);
  Expect(fixture.events.regions.at(0) == app::RegionKind::kPressed);
  Expect(fixture.events.regions.at(1) == app::RegionKind::kClicked);
  // Covers: desktop R73: the node is given the click's count.
  Expect(fixture.events.counts.at(0) == 0);
  Expect(fixture.events.counts.at(1) == 2);
}

void TestAButtonsClickReachesItThroughARegion() {
  Fixture fixture(Kind::kButton);
  fixture.ClickNode();

  Expect(fixture.events.regions.size() == 1);
}

void TestAMessageForAnUnknownWindowOrNodeIsIgnored() {
  Fixture fixture;
  fixture.dispatch.Handle(app::Region{.window = 9,
                                      .region = fixture.node->Id(),
                                      .kind = app::RegionKind::kClicked,
                                      .count = 1});
  fixture.dispatch.Handle(app::Region{.window = 1,
                                      .region = 77,
                                      .kind = app::RegionKind::kClicked,
                                      .count = 1});
  fixture.dispatch.Handle(
      app::RowsWanted{.window = 9, .node = 1, .first = 0, .last = 3});
  fixture.dispatch.Handle(
      app::Resized{.window = 9, .width = 500, .height = 400});
  fixture.dispatch.Handle(app::Close{9});

  Expect(fixture.events.regions.empty());
  Expect(fixture.events.edits.empty());
  Expect(fixture.events.submits == 0);
  Expect(fixture.window_events.closes == 0);
  Expect(fixture.window_events.resized.empty());
  Expect(fixture.closing.empty());
}

void TestANodeWithNoEventsIsIgnored() {
  Fixture fixture;
  const auto bare = MakeNode(Kind::kField);
  Expect(fixture.model.Root().Adopt(*bare).has_value());

  fixture.dispatch.Handle(app::Region{.window = 1,
                                      .region = bare->Id(),
                                      .kind = app::RegionKind::kClicked,
                                      .count = 1});

  Expect(bare->Props().text.empty());
}

// A list of 100 rows with the rows `held` built under it.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
struct ListFixture {
  Fixture fixture{Kind::kList};
  std::vector<std::unique_ptr<NodeState>> rows;

  explicit ListFixture(const std::vector<std::uint32_t> &held) {
    Expect(fixture.node->Edit([](Properties &p) { p.rows = 100; }).has_value());
    for (const std::uint32_t row : held) {
      rows.push_back(MakeNode(Kind::kBox));
      Expect(fixture.node
                 ->Adopt(*rows.back(), Placement{.before = nullptr, .row = row})
                 .has_value());
    }
    (void)fixture.model.Flush();
  }
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

void TestRowsWantedGivesTheRowsToBuildAndToDrop() {
  ListFixture list({0, 1, 2, 3});
  list.fixture.dispatch.Handle(app::RowsWanted{
      .window = 1, .node = list.fixture.node->Id(), .first = 2, .last = 5});

  Expect(list.fixture.events.wanted.size() == 1);
  Expect(list.fixture.events.wanted.at(0).build ==
         (std::vector<std::uint32_t>{4, 5}));
  Expect(list.fixture.events.wanted.at(0).drop ==
         (std::vector<std::uint32_t>{0, 1}));
}

void TestRowsWantedForRowsAlreadyHeldCallsNothing() {
  ListFixture list({2, 3, 4, 5});
  list.fixture.dispatch.Handle(app::RowsWanted{
      .window = 1, .node = list.fixture.node->Id(), .first = 2, .last = 5});

  Expect(list.fixture.events.wanted.empty());
}

void TestRowsWantedNeverReachesPastTheListsRows() {
  ListFixture list({});
  list.fixture.dispatch.Handle(app::RowsWanted{
      .window = 1, .node = list.fixture.node->Id(), .first = 98, .last = 150});

  Expect(list.fixture.events.wanted.size() == 1);
  Expect(list.fixture.events.wanted.at(0).build ==
         (std::vector<std::uint32_t>{98, 99}));
}

void TestRowsWantedForAListWithNoRowsCallsNothing() {
  ListFixture list({});
  Expect(
      list.fixture.node->Edit([](Properties &p) { p.rows = 0; }).has_value());
  list.fixture.dispatch.Handle(app::RowsWanted{
      .window = 1, .node = list.fixture.node->Id(), .first = 0, .last = 5});

  Expect(list.fixture.events.wanted.empty());
}

void TestAResizeIsRecordedAndHeardByTheWindow() {
  Fixture fixture;
  fixture.dispatch.Handle(
      app::Resized{.window = 1, .width = 640, .height = 480});

  Expect(fixture.model.CurrentSize() == (Size{.width = 640, .height = 480}));
  Expect(fixture.window_events.resized.size() == 1);
  Expect(fixture.window_events.resized.at(0) ==
         (Size{.width = 640, .height = 480}));
}

void TestACloseTheWindowAllowsIsKeptToBeClosed() {
  Fixture fixture;
  fixture.dispatch.Handle(app::Close{1});

  Expect(fixture.window_events.closes == 1);
  Expect(fixture.closing.contains(1));
}

void TestACloseTheWindowRefusesKeepsTheWindow() {
  Fixture fixture;
  fixture.window_events.allow_close = false;
  fixture.dispatch.Handle(app::Close{1});

  Expect(fixture.window_events.closes == 1);
  Expect(fixture.closing.empty());
}

void TestAWindowWithNoEventsIsClosedAndResizedAllTheSame() {
  Bare bare;
  bare.dispatch.Handle(app::Resized{.window = 1, .width = 500, .height = 400});
  bare.dispatch.Handle(app::Close{1});

  Expect(bare.model.CurrentSize() == (Size{.width = 500, .height = 400}));
  Expect(bare.closing.contains(1));
}

// Covers: desktop R26, R67: the pointer coming onto a button and leaving it
// reach its events.
void TestAHoverReachesTheButtonItNames() {
  Fixture fixture(Kind::kButton);
  fixture.dispatch.Handle(
      app::Hovered{.window = 1, .node = fixture.node->Id(), .inside = true});
  fixture.dispatch.Handle(
      app::Hovered{.window = 1, .node = fixture.node->Id(), .inside = false});
  fixture.dispatch.Handle(
      app::Hovered{.window = 1, .node = 99, .inside = true});
  fixture.dispatch.Handle(
      app::Hovered{.window = 2, .node = fixture.node->Id(), .inside = true});

  Expect(fixture.events.hovers == (std::vector<bool>{true, false}));
}

// Covers: desktop R68: a key and a change of focus reach the window they
// name, and one for another window reaches none.
void TestAKeyAndAFocusReachTheWindowTheyName() {
  Fixture fixture;
  fixture.dispatch.Handle(app::Key{.window = 1,
                                   .keysym = 65,
                                   .text = "a",
                                   .pressed = true,
                                   .repeat = false});
  fixture.dispatch.Handle(app::Key{
      .window = 1, .keysym = 65, .text = "a", .pressed = true, .repeat = true});
  fixture.dispatch.Handle(app::Key{.window = 2,
                                   .keysym = 66,
                                   .text = "b",
                                   .pressed = true,
                                   .repeat = false});
  fixture.dispatch.Handle(app::Focus{.window = 1, .focused = true});
  fixture.dispatch.Handle(app::Focus{.window = 1, .focused = false});
  fixture.dispatch.Handle(app::Focus{.window = 2, .focused = true});

  const std::vector<Key> expected{
      {.keysym = 65, .text = "a", .pressed = true, .repeat = false},
      {.keysym = 65, .text = "a", .pressed = true, .repeat = true}};
  Expect(fixture.window_events.keys == expected);
  Expect(fixture.window_events.focus == (std::vector<bool>{true, false}));
}

// Covers: toolkit-parts R3, R4: the worker's modifier bits become the key's
// and the click's `Modifiers`.
void TestAKeyAndAClickCarryTheModifiersTheWorkerSent() {
  Fixture fixture(Kind::kButton);
  constexpr std::uint8_t kShiftAndCtrl = 2 | 8;
  fixture.dispatch.Handle(app::Key{.window = 1,
                                   .keysym = 65,
                                   .text = "A",
                                   .pressed = true,
                                   .repeat = false,
                                   .modifiers = kShiftAndCtrl});
  fixture.dispatch.Handle(app::Region{.window = 1,
                                      .region = fixture.node->Id(),
                                      .kind = app::RegionKind::kClicked,
                                      .count = 2,
                                      .modifiers = 1});

  const Modifiers expected =
      Modifiers::None().With(Modifier::kShift).With(Modifier::kCtrl);
  Expect(fixture.window_events.keys.size() == 1);
  Expect(fixture.window_events.keys.front().modifiers == expected);
  Expect(fixture.events.clicks.size() == 1);
  Expect(fixture.events.clicks.front() ==
         (Click{.count = 2,
                .modifiers = Modifiers::None().With(Modifier::kSuper)}));
}

// Covers: toolkit-showcase R4: a key carries the node the worker's focus is on,
// or -1.
void TestAKeyCarriesTheNodeTheWorkersFocusIsOn() {
  Fixture fixture;
  fixture.dispatch.Handle(app::Key{.window = 1,
                                   .keysym = 65,
                                   .text = "a",
                                   .pressed = true,
                                   .repeat = false,
                                   .modifiers = 0,
                                   .focus = 7});
  fixture.dispatch.Handle(app::Key{.window = 1,
                                   .keysym = 65,
                                   .text = "a",
                                   .pressed = true,
                                   .repeat = false});

  Expect(fixture.window_events.key_focuses ==
         (std::vector<std::int32_t>{7, -1}));
}

void TestAWindowWithNoEventsHearsNoKeyOrFocus() {
  Bare bare;
  bare.dispatch.Handle(app::Key{.window = 1,
                                .keysym = 65,
                                .text = "a",
                                .pressed = true,
                                .repeat = false});
  bare.dispatch.Handle(app::Focus{.window = 1, .focused = true});

  Expect(bare.closing.empty());
}

void TestTheSessionsOwnMessagesAreLeftAlone() {
  Fixture fixture;
  fixture.dispatch.Handle(app::Hello{.min_version = 6, .max_version = 6});
  fixture.dispatch.Handle(app::Session{1});
  fixture.dispatch.Handle(app::Ping{3});

  Expect(fixture.events.regions.empty());
  Expect(fixture.window_events.closes == 0);
  Expect(fixture.closing.empty());
}

std::string AreaText(const Fixture &fixture) {
  const auto &body = fixture.node->Area()->Body();
  return body->Copy(0, body->Size()).value();
}

void TestAnAreaAnswerForANodeThatIsNoAreaIsIgnored() {
  Fixture fixture(Kind::kField);

  fixture.AreaTaken();
  fixture.AreaRefusedForMemory();

  Expect(fixture.events.area_refusals.empty());
}

void TestAnAreaSetMakesTheSetTextTheCopyAndCallsNoEditHandler() {
  Fixture fixture(Kind::kTextArea);
  fixture.SendAreaText("the set text");

  fixture.AreaTaken();

  Expect(AreaText(fixture) == "the set text");
  Expect(fixture.events.area_edits.empty());
  Expect(fixture.events.area_refusals.empty());
  // The caret went to the start of the text the copy became.
  Expect(fixture.events.area_carets.size() == 1);
  Expect(!fixture.events.area_carets.empty() &&
         fixture.events.area_carets.back().column == 1);
}

void TestARefusedSetKeepsTheCopyAndTellsTheAppWhy() {
  Fixture fixture(Kind::kTextArea);
  fixture.SendAreaText("old");
  fixture.AreaTaken();
  fixture.SendAreaText("new");

  fixture.AreaRefusedForMemory();

  Expect(AreaText(fixture) == "old");
  Expect(fixture.events.area_refusals.size() == 1);
  Expect(fixture.events.area_refusals.at(0) == AreaRefusal::kNoMemory);
}

void TestAnAnswerNoSetWaitsForTellsTheAppNothing() {
  Fixture fixture(Kind::kTextArea);

  fixture.AreaTaken();
  fixture.dispatch.Handle(app::AreaRefused{.window = 1,
                                           .node = fixture.node->Id(),
                                           .reason = app::AreaRefusal::kMemory,
                                           .serial = 2});

  Expect(fixture.events.area_refusals.empty());
  Expect(AreaText(fixture).empty());
}

// Covers: file-tracking R33
void TestARefusalOfAnOlderSetIsNotToldAndSendsTheWaitingSet() {
  Fixture fixture(Kind::kTextArea);
  fixture.SendAreaText("first");
  Expect(fixture.node->Area()->Set("second", fixture.memory).has_value());

  fixture.AreaRefusedForMemory();

  Expect(fixture.events.area_refusals.empty());
  const auto out = fixture.model.Flush();
  Expect(out.size() == 1);
  Expect(Is<app::SetAreaTextOut>(out.at(0)));
  Expect(As<app::SetAreaTextOut>(out.at(0)).text.bytes == 6);
}

void TestAFlipThatChangesASwitchIsKeptAndToldToItsNode() {
  Fixture fixture(Kind::kSwitch);
  fixture.dispatch.Handle(app::Flipped{
      .window = 1, .node = fixture.node->Id(), .serial = 1, .on = true});

  Expect(fixture.events.flips == std::vector<bool>{true});
  Expect(fixture.node->Props().on);
  Expect(fixture.node->Props().seen == 1);
  Expect(fixture.model.Flush().empty());
}

void TestAFlipToTheStateTheSwitchHasIsRecordedAndNotToldToItsNode() {
  Fixture fixture(Kind::kSwitch);
  fixture.dispatch.Handle(app::Flipped{
      .window = 1, .node = fixture.node->Id(), .serial = 1, .on = false});

  Expect(fixture.events.flips.empty());
  Expect(fixture.node->Props().seen == 1);
  Expect(!fixture.node->Props().on);
}

void TestAFlipForAnUnknownNodeOrANodeThatIsNoSwitchIsIgnored() {
  Fixture fixture;
  fixture.dispatch.Handle(app::Flipped{
      .window = 1, .node = fixture.node->Id(), .serial = 1, .on = true});
  fixture.dispatch.Handle(
      app::Flipped{.window = 1, .node = 77, .serial = 1, .on = true});
  fixture.dispatch.Handle(app::Flipped{
      .window = 9, .node = fixture.node->Id(), .serial = 1, .on = true});

  Expect(fixture.events.flips.empty());
  Expect(!fixture.node->Props().on);
  Expect(fixture.node->Props().seen == 0);
}

// Covers: toolkit-showcase R9: a `divided` is kept in the divider's state with
// its serial and told to its node.
void TestADragIsKeptWithItsSerialAndToldToTheDividersNode() {
  Fixture fixture(Kind::kDivider);
  fixture.dispatch.Handle(app::Divided{
      .window = 1, .node = fixture.node->Id(), .serial = 5, .width = 240});

  Expect(fixture.events.drags == std::vector<std::int32_t>{240});
  Expect(fixture.node->Props().divider_width == 240);
  Expect(fixture.node->Props().seen == 5);
}

void TestADragForAnUnknownNodeOrANodeThatIsNoDividerIsIgnored() {
  Fixture fixture;
  fixture.dispatch.Handle(app::Divided{
      .window = 1, .node = fixture.node->Id(), .serial = 5, .width = 240});
  fixture.dispatch.Handle(
      app::Divided{.window = 1, .node = 77, .serial = 5, .width = 240});

  Expect(fixture.events.drags.empty());
  Expect(fixture.node->Props().seen == 0);
}

// Covers: toolkit-showcase R21: a `box-sized` is told to the node it names.
void TestABoxSizeIsToldToItsNode() {
  Fixture fixture(Kind::kBox);
  fixture.dispatch.Handle(app::BoxSized{
      .window = 1, .node = fixture.node->Id(), .width = 700, .height = 500});
  fixture.dispatch.Handle(
      app::BoxSized{.window = 1, .node = 77, .width = 700, .height = 500});

  Expect((fixture.events.sizes ==
          std::vector<std::pair<std::int32_t, std::int32_t>>{{700, 500}}));
}

// Covers: canvas-slider R5: a `box-pointer` is told to the box it names, and
// one that names no box of the window's is dropped.
void TestABoxsPressIsToldToItsNode() {
  Fixture fixture(Kind::kBox);
  app::BoxPointer press{.window = 1,
                        .node = fixture.node->Id(),
                        .kind = app::BoxPointerKind::kPress};
  press.window = 2;
  fixture.dispatch.Handle(press);
  press.window = 1;
  press.node = 77;
  fixture.dispatch.Handle(press);
  Expect(fixture.events.pointers.empty());
  press.node = fixture.node->Id();
  fixture.dispatch.Handle(press);

  Expect(fixture.events.pointers.size() == 1);
}

// Covers: files-app R44: a `field-focus` is kept in the field's state and told
// to its node when it differs from what the field had.
void TestAFieldFocusIsKeptAndToldToItsNodeWhenItChanges() {
  Fixture fixture;
  Expect(!fixture.node->Focused());
  fixture.dispatch.Handle(app::FieldFocus{
      .window = 1, .node = fixture.node->Id(), .focused = true});
  Expect(fixture.node->Focused());
  Expect(fixture.events.focus_changes == std::vector<bool>{true});
  fixture.dispatch.Handle(app::FieldFocus{
      .window = 1, .node = fixture.node->Id(), .focused = true});
  Expect(fixture.events.focus_changes == std::vector<bool>{true});
  fixture.dispatch.Handle(app::FieldFocus{
      .window = 1, .node = fixture.node->Id(), .focused = false});
  Expect(!fixture.node->Focused());
  Expect((fixture.events.focus_changes == std::vector<bool>{true, false}));
  Expect(fixture.model.Flush().empty());
}

void TestAFieldFocusForAnUnknownNodeOrANodeThatIsNoFieldIsIgnored() {
  Fixture fixture(Kind::kButton);
  fixture.dispatch.Handle(app::FieldFocus{
      .window = 1, .node = fixture.node->Id(), .focused = true});
  fixture.dispatch.Handle(
      app::FieldFocus{.window = 1, .node = 77, .focused = true});
  fixture.dispatch.Handle(app::FieldFocus{
      .window = 9, .node = fixture.node->Id(), .focused = true});
  Expect(fixture.events.focus_changes.empty());
  Expect(!fixture.node->Focused());
}

// A grid in a window, of `rows` by `columns` as the app set it.
struct GridFixture : Fixture {
  GridFixture(std::uint32_t rows, std::uint32_t columns)
      : Fixture(Kind::kGrid) {
    Expect(node->Edit([&](Properties &p) {
                 p.rows = rows;
                 p.columns = columns;
               })
               .has_value());
    node->InputResize(rows, columns);
  }
};

// A press on the cell at `row` and `column` of the grid `node` at `time` ms,
// as the worker sends each press: with a count of 1 and no modifier.
app::GridPointer CellPress(std::uint32_t node, std::uint32_t row,
                           std::uint32_t column, std::uint64_t time) {
  return app::GridPointer{.window = 1,
                          .node = node,
                          .row = row,
                          .column = column,
                          .header = false,
                          .count = 1,
                          .modifiers = 0,
                          .time = time};
}

// Covers: file-tracking R39: a key on the focused grid goes to its input,
// which moves the selection and tells the app and the worker, and is not the
// window's key; the key's release is not either.
void TestAKeyOnTheFocusedGridGoesToItsInputAndIsTaken() {
  GridFixture fixture(10, 10);
  const auto focus = static_cast<std::int32_t>(fixture.node->Id());
  constexpr std::uint32_t kDown = 0xff54;

  fixture.dispatch.Handle(app::Key{.window = 1,
                                   .keysym = kDown,
                                   .text = "",
                                   .pressed = true,
                                   .repeat = false,
                                   .modifiers = 0,
                                   .focus = focus,
                                   .time = 0});
  fixture.dispatch.Handle(app::Key{.window = 1,
                                   .keysym = kDown,
                                   .text = "",
                                   .pressed = false,
                                   .repeat = false,
                                   .modifiers = 0,
                                   .focus = focus,
                                   .time = 0});

  Expect(fixture.events.grid_events.size() == 1);
  Expect(fixture.events.grid_events.at(0).cell.row == 1);
  Expect(fixture.node->Heard().selected == Cell{.row = 1, .column = 0});
  Expect(fixture.window_events.keys.empty());
  Expect(fixture.node->Input()->Editor().Selected().row == 1);
}

// Covers: file-tracking R39: a key the grid takes none of, or one on another
// node, is the window's.
void TestAKeyTheGridDoesNotTakeIsTheWindows() {
  GridFixture fixture(10, 10);
  const auto focus = static_cast<std::int32_t>(fixture.node->Id());
  constexpr std::uint32_t kControlC = 'c';

  fixture.dispatch.Handle(app::Key{.window = 1,
                                   .keysym = kControlC,
                                   .text = "c",
                                   .pressed = true,
                                   .repeat = false,
                                   .modifiers = 8,
                                   .focus = focus,
                                   .time = 0});
  fixture.dispatch.Handle(app::Key{.window = 1,
                                   .keysym = 0xff54,
                                   .text = "",
                                   .pressed = true,
                                   .repeat = false,
                                   .modifiers = 0,
                                   .focus = -1,
                                   .time = 0});

  Expect(fixture.window_events.keys.size() == 2);
  Expect(fixture.events.grid_events.empty());
}

// Covers: file-tracking R39: a press the worker names by cell is the input's:
// a press on another cell selects it, and a press on a header, or outside the
// grid, selects nothing.
void TestAGridPointerGoesToTheInput() {
  GridFixture fixture(10, 10);
  const std::uint32_t grid = fixture.node->Id();

  fixture.dispatch.Handle(app::GridPointer{.window = 1,
                                           .node = grid,
                                           .row = 0,
                                           .column = 0,
                                           .header = true,
                                           .count = 1,
                                           .modifiers = 0,
                                           .time = 0});
  fixture.dispatch.Handle(CellPress(grid, 10, 0, 0));
  fixture.dispatch.Handle(CellPress(77, 0, 0, 0));
  Expect(fixture.events.grid_events.empty());

  fixture.dispatch.Handle(CellPress(grid, 3, 2, 0));
  Expect(fixture.events.grid_events.size() == 1);
  Expect(fixture.node->Heard().selected == Cell{.row = 3, .column = 2});

  // The worker sends every press with a count of 1; the input counts them: a
  // second press on the selected cell within 500 ms starts an edit.
  fixture.dispatch.Handle(CellPress(grid, 3, 2, 100));
  Expect(fixture.events.grid_events.size() == 2);
  Expect(fixture.events.grid_events.at(1).kind ==
         solibre::display::GridEventKind::kStartEdit);
}

// Covers: file-tracking R39 (ADR 0039): the toolkit counts a grid's presses by
// their times: one past 500 ms, or on another cell, counts 1 again.
void TestAGridsPressesAreCountedByTheirTimes() {
  GridFixture fixture(8, 8);
  const std::uint32_t grid = fixture.node->Id();
  fixture.dispatch.Handle(CellPress(grid, 3, 2, 0));
  fixture.dispatch.Handle(CellPress(grid, 3, 2, 600));
  Expect(fixture.events.grid_events.size() == 1);
  fixture.dispatch.Handle(CellPress(grid, 4, 2, 700));
  fixture.dispatch.Handle(CellPress(grid, 4, 2, 800));
  Expect(fixture.events.grid_events.size() == 3);
}

// jscpd:ignore-start (a test names what it sets up)
void TestAnAnswerToAnOutstandingGroupIsGivenToTheNode() {
  GridFixture fixture(10, 10);
  Expect(fixture.node->Grid()
             ->Set({.row = 0, .column = 0}, "a", CellKind::kStart)
             .has_value());
  Expect(fixture.node->Grid()->TakeGroup().has_value());

  fixture.dispatch.Handle(
      app::CellsSet{.window = 1, .node = fixture.node->Id()});

  Expect(fixture.events.grid_answers == std::vector<bool>{false});
  Expect(!fixture.node->Grid()->HasUnsent());
}
// jscpd:ignore-end

// jscpd:ignore-start (a test names what it sets up)
void TestARefusalMarksTheGroupsCellsChangedAndIsGivenToTheNode() {
  GridFixture fixture(10, 10);
  Expect(fixture.node->Grid()
             ->Set({.row = 0, .column = 0}, "a", CellKind::kStart)
             .has_value());
  Expect(fixture.node->Grid()->TakeGroup().has_value());

  fixture.dispatch.Handle(
      app::CellsRefused{.window = 1, .node = fixture.node->Id()});

  Expect(fixture.events.grid_answers == std::vector<bool>{true});
  Expect(fixture.node->Grid()->HasUnsent());
}
// jscpd:ignore-end

void TestAnAnswerNoGroupWaitsForTellsTheNodeNothing() {
  GridFixture fixture(10, 10);

  fixture.dispatch.Handle(
      app::CellsSet{.window = 1, .node = fixture.node->Id()});
  fixture.dispatch.Handle(
      app::CellsRefused{.window = 1, .node = fixture.node->Id()});
  fixture.dispatch.Handle(app::CellsSet{.window = 1, .node = 77});

  Expect(fixture.events.grid_answers.empty());
}

void TestOnlyAGridHoldsACopyOfCells() {
  Fixture field;
  Expect(field.node->Grid() == nullptr);
  GridFixture grid(2, 2);
  Expect(grid.node->Grid() != nullptr);
}

// Covers: toolkit-parts R51: a text field losing keyboard focus drops its
// Typing steps; gaining it, or any other kind of node, drops nothing.
void TestATextFieldLosingFocusIsForgottenByItsStack() {
  Fixture fixture;
  FakeStack stack;
  fixture.stacks.SetStack(1, &stack);
  fixture.dispatch.Handle(app::FieldFocus{
      .window = 1, .node = fixture.node->Id(), .focused = true});
  Expect(stack.steps.empty());
  fixture.dispatch.Handle(app::FieldFocus{
      .window = 1, .node = fixture.node->Id(), .focused = false});
  Expect(stack.steps.size() == 1 &&
         stack.steps.at(0) == "forget 1/" + std::to_string(fixture.node->Id()));
}

// Covers: toolkit-parts R50: the window that gains keyboard focus is the
// active stack's, a window that is unknown is not.
void TestAWindowGainingFocusMakesItsStackActive() {
  Fixture fixture;
  int app_stack = 0;
  int own = 0;
  fixture.stacks.SetStack(1, &own);
  Expect(fixture.stacks.Pick(&app_stack) == &app_stack);
  fixture.dispatch.Handle(app::Focus{.window = 9, .focused = true});
  Expect(fixture.stacks.Pick(&app_stack) == &app_stack);
  fixture.dispatch.Handle(app::Focus{.window = 1, .focused = true});
  Expect(fixture.stacks.Pick(&app_stack) == &own);
}

// What the text input heard, as lines; it takes the keys it is told to.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
class FakeText final : public solibre::toolkit::detail::TextEvents {
 public:
  bool Key(const solibre::toolkit::detail::FieldKey &field,
           const app::Key &key) override {
    heard.push_back("key " + Name(field) + " " + std::to_string(key.keysym) +
                    " " + std::to_string(key.time));
    return takes;
  }
  void Pointer(const solibre::toolkit::detail::FieldKey &field,
               const app::TextPointer &pointer) override {
    heard.push_back("pointer " + Name(field) + " " +
                    std::to_string(static_cast<int>(pointer.kind)) + " " +
                    std::to_string(pointer.paragraph));
  }
  void Focus(const solibre::toolkit::detail::FieldKey &field,
             bool focused) override {
    heard.push_back("focus " + Name(field) + (focused ? " on" : " off"));
  }
  void Viewport(const solibre::toolkit::detail::FieldKey &field,
                const app::TextViewport &viewport) override {
    heard.push_back("viewport " + Name(field) + " " +
                    std::to_string(viewport.width));
  }
  void AreaSet(const solibre::toolkit::detail::FieldKey &area,
               std::uint32_t serial) override {
    heard.push_back("set " + Name(area) + " " + std::to_string(serial));
  }
  void AreaRefused(const solibre::toolkit::detail::FieldKey &area,
                   std::uint32_t serial) override {
    heard.push_back("refused " + Name(area) + " " + std::to_string(serial));
  }

  bool takes = true;
  std::vector<std::string> heard;

 private:
  static std::string Name(const solibre::toolkit::detail::FieldKey &field) {
    return std::to_string(field.window) + "/" + std::to_string(field.node);
  }
};

// NOLINTEND(misc-non-private-member-variables-in-classes)

constexpr std::uint8_t kNoModifiers = 0;

// The key `keysym`, which types `text`, first pressed in window 1 with no
// modifier while the focus is on `focus`, at `time` ms.
app::Key KeyPress(std::uint32_t keysym, const std::string &text,
                  std::int32_t focus, std::uint64_t time) {
  return app::Key{.window = 1,
                  .keysym = keysym,
                  .text = text,
                  .pressed = true,
                  .repeat = false,
                  .modifiers = kNoModifiers,
                  .focus = focus,
                  .time = time};
}

// The release of the key `KeyPress` gives with the same arguments.
app::Key KeyRelease(std::uint32_t keysym, const std::string &text,
                    std::int32_t focus, std::uint64_t time) {
  app::Key key = KeyPress(keysym, text, focus, time);
  key.pressed = false;
  return key;
}

// A fixture whose dispatch hears of the node's text input.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
struct TextFixture : Fixture {
  explicit TextFixture(Kind kind = Kind::kField)
      : Fixture(kind), id(node->Id()), name("1/" + std::to_string(node->Id())) {
    dispatch.SetTextEvents(&text);
  }
  FakeText text;
  std::uint32_t id;
  std::string name;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

// Covers: file-tracking R40, toolkit-parts R51: until the toolkit takes the
// typing, a message ends no run and no text input hears anything.
void TestNothingBreaksARunBeforeTheTextInputIsSet() {
  Fixture fixture(Kind::kRegion);
  FakeStack stack;
  fixture.stacks.SetStack(1, &stack);
  fixture.ClickNode();
  Expect(stack.steps.empty());
}

// Covers: toolkit-parts R51: a click, a flip, a submit and the rest R51 lists
// end the runs of their window's stack before the app hears them; the
// messages it names as the typing's own, and another window's, do not.
void TestEachMessageR51ListsBreaksTheRunsFirst() {
  Fixture fixture(Kind::kRegion);
  FakeText text;
  fixture.dispatch.SetTextEvents(&text);
  FakeStack stack;
  fixture.stacks.SetStack(1, &stack);
  const std::uint32_t id = fixture.node->Id();
  fixture.dispatch.Handle(app::Region{.window = 1,
                                      .region = id,
                                      .kind = app::RegionKind::kClicked,
                                      .count = 1});
  fixture.dispatch.Handle(app::Close{1});
  fixture.dispatch.Handle(app::TextPointer{.window = 1,
                                           .node = id,
                                           .kind = app::TextPointerKind::kPress,
                                           .paragraph = 0,
                                           .x = 5,
                                           .y = 5,
                                           .serial = 0,
                                           .count = 1,
                                           .modifiers = kNoModifiers,
                                           .time = 10});
  Expect(stack.steps == (std::vector<std::string>(3, "break")));
  stack.steps.clear();

  fixture.dispatch.Handle(
      app::Hovered{.window = 1, .node = id, .inside = true});
  fixture.dispatch.Handle(
      app::Resized{.window = 1, .width = 500, .height = 400});
  fixture.dispatch.Handle(app::Focus{.window = 1, .focused = false});
  fixture.dispatch.Handle(
      app::RowsWanted{.window = 1, .node = id, .first = 0, .last = 3});
  fixture.dispatch.Handle(
      app::FieldFocus{.window = 1, .node = id, .focused = true});
  fixture.dispatch.Handle(
      app::TextFocus{.window = 1, .node = id, .focused = true});
  fixture.dispatch.Handle(app::TextViewport{.window = 1,
                                            .node = id,
                                            .width = 100,
                                            .height = 50,
                                            .top_paragraph = 0,
                                            .top_y = 0,
                                            .serial = 0});
  fixture.dispatch.Handle(app::Region{.window = 2,
                                      .region = id,
                                      .kind = app::RegionKind::kClicked,
                                      .count = 1});
  Expect(stack.steps.empty());
}

// Covers: toolkit-parts R51: a key ends the runs, unless it is a modifier key
// alone, or a release or repeat of a key a field took.
void TestAKeyBreaksTheRunsUnlessItIsAModifierOrTheRepeatOfATakenKey() {
  Fixture fixture;
  FakeText text;
  fixture.dispatch.SetTextEvents(&text);
  FakeStack stack;
  fixture.stacks.SetStack(1, &stack);
  const auto id = static_cast<std::int32_t>(fixture.node->Id());
  constexpr std::uint32_t kShiftL = 0xffe1;
  fixture.dispatch.Handle(KeyPress(kShiftL, "", id, 5));
  Expect(stack.steps.empty());
  // A key the field takes, its repeat and its release end no run.
  fixture.dispatch.Handle(KeyPress(65, "a", id, 6));
  fixture.dispatch.Handle(app::Key{.window = 1,
                                   .keysym = 65,
                                   .text = "a",
                                   .pressed = true,
                                   .repeat = true,
                                   .modifiers = kNoModifiers,
                                   .focus = id,
                                   .time = 7});
  fixture.dispatch.Handle(KeyRelease(65, "a", id, 8));
  Expect(stack.steps.empty());
  // A key nothing took, and its release, each do.
  text.takes = false;
  fixture.dispatch.Handle(KeyPress(66, "b", id, 9));
  fixture.dispatch.Handle(KeyRelease(66, "b", id, 10));
  Expect(stack.steps == (std::vector<std::string>{"break", "break"}));
}

// A focusable box whose events take the keys they are given, with a text input
// and a stack to hear what else does.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
struct KeyBoxFixture : TextFixture {
  KeyBoxFixture() : TextFixture(Kind::kBox) {
    Expect(TakeFocus(*node).has_value());
    stacks.SetStack(1, &stack);
    events.takes_box_keys = true;
  }
  [[nodiscard]] std::int32_t Focus() const {
    return static_cast<std::int32_t>(node->Id());
  }
  FakeStack stack;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

// Covers: canvas-slider R16: a press or repeat that a focused box takes, and
// its release, reach nothing else, wherever the focus is by then.
void TestAKeyAFocusedBoxTakesReachesNothingElse() {
  KeyBoxFixture fixture;
  fixture.dispatch.Handle(KeyPress(65, "a", fixture.Focus(), 1));
  app::Key repeat = KeyPress(65, "a", fixture.Focus(), 2);
  repeat.repeat = true;
  fixture.dispatch.Handle(repeat);
  fixture.dispatch.Handle(KeyRelease(65, "a", -1, 3));

  Expect((fixture.events.box_keys == std::vector<std::uint32_t>{65, 65}));
  Expect(fixture.text.heard.empty());
  Expect(fixture.window_events.keys.empty());
  Expect((fixture.stack.steps == std::vector<std::string>{"break", "break"}));
}

// Covers: canvas-slider R16: a key the box does not take goes on, and so does
// its release, even after a release of one it took that never came.
void TestAKeyAFocusedBoxDoesNotTakeGoesOn() {
  KeyBoxFixture fixture;
  fixture.text.takes = false;
  fixture.dispatch.Handle(KeyPress(65, "a", fixture.Focus(), 1));
  fixture.events.takes_box_keys = false;
  fixture.dispatch.Handle(KeyPress(65, "a", fixture.Focus(), 2));
  fixture.dispatch.Handle(KeyRelease(65, "a", fixture.Focus(), 3));

  Expect(fixture.window_events.keys.size() == 2);
}

// Covers: canvas-slider R16, R18: only an enabled box that takes the focus is
// given keys.
void TestABoxThatIsDisabledOrTakesNoFocusIsGivenNoKey() {
  KeyBoxFixture disabled;
  Expect(edit::SetEnabled(*disabled.node, false).has_value());
  disabled.dispatch.Handle(KeyPress(65, "a", disabled.Focus(), 1));
  Expect(disabled.events.box_keys.empty());
  KeyBoxFixture plain;
  Expect(TakeFocus(*plain.node, false).has_value());
  plain.dispatch.Handle(KeyPress(65, "a", plain.Focus(), 1));
  plain.dispatch.Handle(KeyPress(66, "b", -1, 2));
  Expect(plain.events.box_keys.empty());
}

// Covers: canvas-slider R16: a box's key handler may destroy the window,
// whether it takes the key or leaves it.
void TestABoxsKeyHandlerMayDestroyTheWindow() {
  for (const bool takes : {true, false}) {
    std::set<std::uint32_t> closing;
    PendingChanges pending;
    FakeWindowEvents window_events;
    auto window = std::make_unique<WindowModel>(1, TitledWindow(),
                                                &window_events, pending);
    std::map<std::uint32_t, WindowModel *> windows{{1, window.get()}};
    ActiveStack stacks;
    BoxPresses presses;
    Dispatch dispatch{windows, closing, stacks, presses};
    FakeNodeEvents events;
    std::unique_ptr<NodeState> box = MakeNode(Kind::kBox, &events);
    Expect(window->Root().Adopt(*box).has_value());
    Expect(TakeFocus(*box).has_value());
    events.takes_box_keys = takes;
    events.during_box_key = [&] {
      windows.erase(1);
      box.reset();
      window.reset();
    };

    dispatch.Handle(KeyPress(65, "a", static_cast<std::int32_t>(box->Id()), 1));

    Expect(events.box_keys.size() == 1);
    Expect(window_events.keys.empty());
  }
}

// Covers: file-tracking R40: a key with a focused control goes to the text
// input with its time; the window's key handler hears it only when the input
// did not take it.
void TestAKeyGoesToTheTextInputAndTheWindowHearsItOnlyWhenNotTaken() {
  Fixture fixture;
  FakeText text;
  fixture.dispatch.SetTextEvents(&text);
  const auto id = static_cast<std::int32_t>(fixture.node->Id());
  const std::string name = "1/" + std::to_string(id);
  fixture.dispatch.Handle(KeyPress(65, "a", id, 42));
  Expect(text.heard == (std::vector<std::string>{"key " + name + " 65 42"}));
  Expect(fixture.window_events.keys.empty());
  text.takes = false;
  fixture.dispatch.Handle(KeyPress(66, "b", id, 43));
  fixture.dispatch.Handle(KeyPress(67, "c", -1, 44));
  Expect(text.heard.size() == 2);
  Expect(fixture.window_events.keys.size() == 2);
}

// Covers: file-tracking R39, R40, R45: a press, a focus change and a shown
// size reach the text input with the field they name; a message for another
// window or an unknown node reaches none.
void TestPointerFocusAndViewportReachTheTextInput() {
  TextFixture fixture;
  FakeText &text = fixture.text;
  const std::uint32_t id = fixture.id;
  const std::string &name = fixture.name;
  fixture.dispatch.Handle(app::TextPointer{.window = 1,
                                           .node = id,
                                           .kind = app::TextPointerKind::kDrag,
                                           .paragraph = 7,
                                           .x = 5,
                                           .y = 5,
                                           .serial = 0,
                                           .count = 1,
                                           .modifiers = kNoModifiers,
                                           .time = 10});
  fixture.dispatch.Handle(
      app::TextFocus{.window = 1, .node = id, .focused = false});
  fixture.dispatch.Handle(app::TextViewport{.window = 1,
                                            .node = id,
                                            .width = 120,
                                            .height = 50,
                                            .top_paragraph = 0,
                                            .top_y = 0,
                                            .serial = 0});
  Expect(text.heard == (std::vector<std::string>{"pointer " + name + " 1 7",
                                                 "focus " + name + " off",
                                                 "viewport " + name + " 120"}));
  text.heard.clear();
  fixture.dispatch.Handle(
      app::TextFocus{.window = 9, .node = id, .focused = true});
  Expect(text.heard.empty());
}

// Covers: file-tracking R40: an area's `area-set` and `area-refused` carry
// the serial to the text input, and the app is told as before; a zero serial
// is the old reading and goes to none.
void TestAnAreaAnswerCarriesItsSerialToTheTextInput() {
  TextFixture fixture(Kind::kTextArea);
  const FakeText &text = fixture.text;
  const std::uint32_t id = fixture.id;
  const std::string &name = fixture.name;
  fixture.dispatch.Handle(app::AreaSet{.window = 1, .node = id, .serial = 4});
  fixture.dispatch.Handle(app::AreaRefused{.window = 1,
                                           .node = id,
                                           .reason = app::AreaRefusal::kMemory,
                                           .serial = 5});
  fixture.dispatch.Handle(app::AreaSet{.window = 1, .node = id, .serial = 0});
  fixture.dispatch.Handle(app::AreaRefused{.window = 1,
                                           .node = id,
                                           .reason = app::AreaRefusal::kMemory,
                                           .serial = 0});
  Expect(text.heard == (std::vector<std::string>{"set " + name + " 4",
                                                 "refused " + name + " 5"}));
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestARegionReachesTheNodeItNames();
  TestAButtonsClickReachesItThroughARegion();
  TestAMessageForAnUnknownWindowOrNodeIsIgnored();
  TestANodeWithNoEventsIsIgnored();
  TestRowsWantedGivesTheRowsToBuildAndToDrop();
  TestRowsWantedForRowsAlreadyHeldCallsNothing();
  TestRowsWantedNeverReachesPastTheListsRows();
  TestRowsWantedForAListWithNoRowsCallsNothing();
  TestAResizeIsRecordedAndHeardByTheWindow();
  TestACloseTheWindowAllowsIsKeptToBeClosed();
  TestACloseTheWindowRefusesKeepsTheWindow();
  TestAWindowWithNoEventsIsClosedAndResizedAllTheSame();
  TestAHoverReachesTheButtonItNames();
  TestAKeyAndAFocusReachTheWindowTheyName();
  TestAKeyCarriesTheNodeTheWorkersFocusIsOn();
  TestAKeyAndAClickCarryTheModifiersTheWorkerSent();
  TestAWindowWithNoEventsHearsNoKeyOrFocus();
  TestTheSessionsOwnMessagesAreLeftAlone();
  TestAnAreaAnswerForANodeThatIsNoAreaIsIgnored();
  TestAnAreaSetMakesTheSetTextTheCopyAndCallsNoEditHandler();
  TestARefusedSetKeepsTheCopyAndTellsTheAppWhy();
  TestAnAnswerNoSetWaitsForTellsTheAppNothing();
  TestARefusalOfAnOlderSetIsNotToldAndSendsTheWaitingSet();
  TestAFlipThatChangesASwitchIsKeptAndToldToItsNode();
  TestAFlipToTheStateTheSwitchHasIsRecordedAndNotToldToItsNode();
  TestAFlipForAnUnknownNodeOrANodeThatIsNoSwitchIsIgnored();
  TestADragIsKeptWithItsSerialAndToldToTheDividersNode();
  TestADragForAnUnknownNodeOrANodeThatIsNoDividerIsIgnored();
  TestABoxSizeIsToldToItsNode();
  TestABoxsPressIsToldToItsNode();
  TestAFieldFocusIsKeptAndToldToItsNodeWhenItChanges();
  TestAFieldFocusForAnUnknownNodeOrANodeThatIsNoFieldIsIgnored();
  TestAKeyOnTheFocusedGridGoesToItsInputAndIsTaken();
  TestAKeyTheGridDoesNotTakeIsTheWindows();
  TestAGridPointerGoesToTheInput();
  TestAGridsPressesAreCountedByTheirTimes();
  TestAnAnswerToAnOutstandingGroupIsGivenToTheNode();
  TestARefusalMarksTheGroupsCellsChangedAndIsGivenToTheNode();
  TestAnAnswerNoGroupWaitsForTellsTheNodeNothing();
  TestOnlyAGridHoldsACopyOfCells();
  TestATextFieldLosingFocusIsForgottenByItsStack();
  TestAWindowGainingFocusMakesItsStackActive();
  TestNothingBreaksARunBeforeTheTextInputIsSet();
  TestEachMessageR51ListsBreaksTheRunsFirst();
  TestAKeyBreaksTheRunsUnlessItIsAModifierOrTheRepeatOfATakenKey();
  TestAKeyGoesToTheTextInputAndTheWindowHearsItOnlyWhenNotTaken();
  TestAKeyAFocusedBoxTakesReachesNothingElse();
  TestAKeyAFocusedBoxDoesNotTakeGoesOn();
  TestABoxThatIsDisabledOrTakesNoFocusIsGivenNoKey();
  TestABoxsKeyHandlerMayDestroyTheWindow();
  TestPointerFocusAndViewportReachTheTextInput();
  TestAnAreaAnswerCarriesItsSerialToTheTextInput();
  return check_status();
}
