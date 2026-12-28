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
// jscpd:ignore-start (each file names the symbols it uses)
using solibre::toolkit::detail::ActiveStack;
using solibre::toolkit::detail::Dispatch;
using solibre::toolkit::detail::NodeState;
using solibre::toolkit::detail::PendingChanges;
using solibre::toolkit::detail::Placement;
using solibre::toolkit::detail::Properties;
using solibre::toolkit::detail::WindowModel;
// jscpd:ignore-end
using solibre::toolkit::detail::WindowSpec;
using solibre::toolkit::testing::As;
using solibre::toolkit::testing::FakeNodeEvents;
using solibre::toolkit::testing::FakeStack;
using solibre::toolkit::testing::FakeTextMemory;
using solibre::toolkit::testing::FakeWindowEvents;
using solibre::toolkit::testing::Is;
using solibre::toolkit::testing::MakeNode;
using Kind = scene::Kind;

// One window with a node of the kind the dispatch addresses; the tests read
// and set its parts.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
struct Fixture {
  PendingChanges pending;
  FakeWindowEvents window_events;
  WindowModel model{1, WindowSpec{"Title", {400, 300}, {200, 100}, true},
                    &window_events, pending};
  std::map<std::uint32_t, WindowModel *> windows{{1, &model}};
  std::set<std::uint32_t> closing;
  FakeTextMemory memory;
  ActiveStack stacks;
  Dispatch dispatch{windows, closing, memory, stacks};
  FakeNodeEvents events;
  std::unique_ptr<NodeState> node;

  explicit Fixture(Kind kind = Kind::kField) : node(MakeNode(kind, &events)) {
    Expect(model.Root().Adopt(*node).has_value());
    (void)model.Flush();
    pending.Reset();
  }
};

// One window with no events, which the dispatch addresses.
struct Bare {
  std::set<std::uint32_t> closing;
  FakeTextMemory memory;
  PendingChanges pending;
  WindowModel model{1, WindowSpec{"Title", {400, 300}, {200, 100}, true},
                    nullptr, pending};
  std::map<std::uint32_t, WindowModel *> windows{{1, &model}};
  ActiveStack stacks;
  Dispatch dispatch{windows, closing, memory, stacks};
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

void TestARegionReachesTheNodeItNames() {
  Fixture fixture(Kind::kRegion);
  fixture.dispatch.Handle(
      app::Region{1, fixture.node->Id(), app::RegionKind::kPressed, 0});
  fixture.dispatch.Handle(
      app::Region{1, fixture.node->Id(), app::RegionKind::kClicked, 2});

  Expect(fixture.events.regions.size() == 2);
  Expect(fixture.events.regions.at(0) == app::RegionKind::kPressed);
  Expect(fixture.events.regions.at(1) == app::RegionKind::kClicked);
  // Covers: desktop R73: the node is given the click's count.
  Expect(fixture.events.counts.at(0) == 0);
  Expect(fixture.events.counts.at(1) == 2);
}

void TestAButtonsClickReachesItThroughARegion() {
  Fixture fixture(Kind::kButton);
  fixture.dispatch.Handle(
      app::Region{1, fixture.node->Id(), app::RegionKind::kClicked, 1});

  Expect(fixture.events.regions.size() == 1);
}

void TestAMessageForAnUnknownWindowOrNodeIsIgnored() {
  Fixture fixture;
  fixture.dispatch.Handle(
      app::Region{9, fixture.node->Id(), app::RegionKind::kClicked, 1});
  fixture.dispatch.Handle(app::Region{1, 77, app::RegionKind::kClicked, 1});
  fixture.dispatch.Handle(app::Edited{9, fixture.node->Id(), 1, "x"});
  fixture.dispatch.Handle(app::Submitted{1, 77});
  fixture.dispatch.Handle(app::RowsWanted{9, 1, 0, 3});
  fixture.dispatch.Handle(app::Resized{9, 500, 400});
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

  fixture.dispatch.Handle(app::Edited{1, bare->Id(), 1, "x"});
  fixture.dispatch.Handle(
      app::Region{1, bare->Id(), app::RegionKind::kClicked, 1});

  Expect(bare->Props().text.empty());
}

void TestAnAcceptedEditIsKeptWithItsSerialAndSendsNothing() {
  Fixture fixture;
  fixture.dispatch.Handle(app::Edited{1, fixture.node->Id(), 4, "abc"});

  Expect(fixture.events.edits.size() == 1);
  Expect(fixture.events.edits.at(0) == "abc");
  Expect(fixture.node->Props().text == "abc");
  Expect(fixture.node->Props().seen == 4);
  Expect(fixture.model.Flush().empty());
}

void TestAnAmendedEditIsSentAsASetFieldWithThatEditsSerial() {
  Fixture fixture;
  fixture.events.amended = "ABC";
  fixture.dispatch.Handle(app::Edited{1, fixture.node->Id(), 4, "abc"});

  Expect(fixture.node->Props().text == "ABC");
  const auto out = fixture.model.Flush();
  Expect(out.size() == 2);
  Expect(As<app::SetField>(out.at(0)).text == "ABC");
  Expect(As<app::SetField>(out.at(0)).seen == 4);
  Expect(As<app::SetFieldText>(out.at(1)).text == "ABC");
}

void TestAnAmendmentEqualToTheEditSendsNothing() {
  Fixture fixture;
  fixture.events.amended = "abc";
  fixture.dispatch.Handle(app::Edited{1, fixture.node->Id(), 4, "abc"});

  Expect(fixture.model.Flush().empty());
  Expect(fixture.node->Props().seen == 4);
}

void TestAnAmendmentThatBreaksARuleIsDroppedAndTheEditStands() {
  Fixture fixture;
  Expect(
      fixture.node->Edit([](Properties &p) { p.max_length = 3; }).has_value());
  (void)fixture.model.Flush();
  fixture.events.amended = "toolong";
  fixture.dispatch.Handle(app::Edited{1, fixture.node->Id(), 5, "abc"});

  Expect(fixture.node->Props().text == "abc");
  Expect(fixture.node->Props().seen == 5);
  Expect(fixture.model.Flush().empty());
}

void TestAFieldThatRemovesItselfInItsHandlerIsNotAmended() {
  Fixture fixture;
  const std::uint32_t id = fixture.node->Id();
  fixture.events.amended = "ABC";
  fixture.events.during_edit = [&fixture] { fixture.node.reset(); };
  fixture.dispatch.Handle(app::Edited{1, id, 4, "abc"});

  Expect(fixture.events.edits.size() == 1);
  for (const auto &out : fixture.model.Flush()) {
    Expect(!Is<app::SetField>(out));
  }
}

void TestAWindowThatClosesInAnEditHandlerIsNotAmended() {
  Fixture fixture;
  const std::uint32_t id = fixture.node->Id();
  fixture.events.amended = "ABC";
  fixture.events.during_edit = [&fixture] { fixture.windows.clear(); };
  fixture.dispatch.Handle(app::Edited{1, id, 4, "abc"});

  Expect(fixture.node->Props().text == "abc");
  Expect(fixture.model.Flush().empty());
}

void TestALaterSetTextCarriesTheLatestSerial() {
  Fixture fixture;
  fixture.dispatch.Handle(app::Edited{1, fixture.node->Id(), 8, "abc"});
  Expect(
      fixture.node->Edit([](Properties &p) { p.text = "reset"; }).has_value());

  const auto out = fixture.model.Flush();
  Expect(As<app::SetField>(out.at(0)).seen == 8);
}

void TestASubmitReachesTheField() {
  Fixture fixture;
  fixture.dispatch.Handle(app::Submitted{1, fixture.node->Id()});
  fixture.dispatch.Handle(app::Submitted{1, fixture.node->Id()});

  Expect(fixture.events.submits == 2);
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
      Expect(fixture.node->Adopt(*rows.back(), Placement{nullptr, row})
                 .has_value());
    }
    (void)fixture.model.Flush();
  }
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

void TestRowsWantedGivesTheRowsToBuildAndToDrop() {
  ListFixture list({0, 1, 2, 3});
  list.fixture.dispatch.Handle(
      app::RowsWanted{1, list.fixture.node->Id(), 2, 5});

  Expect(list.fixture.events.wanted.size() == 1);
  Expect(list.fixture.events.wanted.at(0).build ==
         (std::vector<std::uint32_t>{4, 5}));
  Expect(list.fixture.events.wanted.at(0).drop ==
         (std::vector<std::uint32_t>{0, 1}));
}

void TestRowsWantedForRowsAlreadyHeldCallsNothing() {
  ListFixture list({2, 3, 4, 5});
  list.fixture.dispatch.Handle(
      app::RowsWanted{1, list.fixture.node->Id(), 2, 5});

  Expect(list.fixture.events.wanted.empty());
}

void TestRowsWantedNeverReachesPastTheListsRows() {
  ListFixture list({});
  list.fixture.dispatch.Handle(
      app::RowsWanted{1, list.fixture.node->Id(), 98, 150});

  Expect(list.fixture.events.wanted.size() == 1);
  Expect(list.fixture.events.wanted.at(0).build ==
         (std::vector<std::uint32_t>{98, 99}));
}

void TestRowsWantedForAListWithNoRowsCallsNothing() {
  ListFixture list({});
  Expect(
      list.fixture.node->Edit([](Properties &p) { p.rows = 0; }).has_value());
  list.fixture.dispatch.Handle(
      app::RowsWanted{1, list.fixture.node->Id(), 0, 5});

  Expect(list.fixture.events.wanted.empty());
}

void TestAResizeIsRecordedAndHeardByTheWindow() {
  Fixture fixture;
  fixture.dispatch.Handle(app::Resized{1, 640, 480});

  Expect(fixture.model.CurrentSize() == (Size{640, 480}));
  Expect(fixture.window_events.resized.size() == 1);
  Expect(fixture.window_events.resized.at(0) == (Size{640, 480}));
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
  bare.dispatch.Handle(app::Resized{1, 500, 400});
  bare.dispatch.Handle(app::Close{1});

  Expect(bare.model.CurrentSize() == (Size{500, 400}));
  Expect(bare.closing.contains(1));
}

// Covers: desktop R26, R67: the pointer coming onto a button and leaving it
// reach its events.
void TestAHoverReachesTheButtonItNames() {
  Fixture fixture(Kind::kButton);
  fixture.dispatch.Handle(app::Hovered{1, fixture.node->Id(), true});
  fixture.dispatch.Handle(app::Hovered{1, fixture.node->Id(), false});
  fixture.dispatch.Handle(app::Hovered{1, 99, true});
  fixture.dispatch.Handle(app::Hovered{2, fixture.node->Id(), true});

  Expect(fixture.events.hovers == (std::vector<bool>{true, false}));
}

// Covers: desktop R68: a key and a change of focus reach the window they
// name, and one for another window reaches none.
void TestAKeyAndAFocusReachTheWindowTheyName() {
  Fixture fixture;
  fixture.dispatch.Handle(app::Key{1, 65, "a", true, false});
  fixture.dispatch.Handle(app::Key{1, 65, "a", true, true});
  fixture.dispatch.Handle(app::Key{2, 66, "b", true, false});
  fixture.dispatch.Handle(app::Focus{1, true});
  fixture.dispatch.Handle(app::Focus{1, false});
  fixture.dispatch.Handle(app::Focus{2, true});

  Expect(fixture.window_events.keys ==
         (std::vector<Key>{{65, "a", true, false}, {65, "a", true, true}}));
  Expect(fixture.window_events.focus == (std::vector<bool>{true, false}));
}

// Covers: toolkit-parts R3, R4: the worker's modifier bits become the key's
// and the click's `Modifiers`.
void TestAKeyAndAClickCarryTheModifiersTheWorkerSent() {
  Fixture fixture(Kind::kButton);
  constexpr std::uint8_t kShiftAndCtrl = 2 | 8;
  fixture.dispatch.Handle(app::Key{1, 65, "A", true, false, kShiftAndCtrl});
  fixture.dispatch.Handle(
      app::Region{1, fixture.node->Id(), app::RegionKind::kClicked, 2, 1});

  const Modifiers expected =
      Modifiers::None().With(Modifier::kShift).With(Modifier::kCtrl);
  Expect(fixture.window_events.keys.size() == 1);
  Expect(fixture.window_events.keys.front().modifiers == expected);
  Expect(fixture.events.clicks.size() == 1);
  Expect(fixture.events.clicks.front() ==
         (Click{2, Modifiers::None().With(Modifier::kSuper)}));
}

// Covers: toolkit-showcase R4: a key carries the node the worker's focus is on,
// or -1.
void TestAKeyCarriesTheNodeTheWorkersFocusIsOn() {
  Fixture fixture;
  fixture.dispatch.Handle(app::Key{1, 65, "a", true, false, 0, 7});
  fixture.dispatch.Handle(app::Key{1, 65, "a", true, false});

  Expect(fixture.window_events.key_focuses ==
         (std::vector<std::int32_t>{7, -1}));
}

void TestAWindowWithNoEventsHearsNoKeyOrFocus() {
  Bare bare;
  bare.dispatch.Handle(app::Key{1, 65, "a", true, false});
  bare.dispatch.Handle(app::Focus{1, true});

  Expect(bare.closing.empty());
}

void TestTheSessionsOwnMessagesAreLeftAlone() {
  Fixture fixture;
  fixture.dispatch.Handle(app::Hello{6, 6});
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

app::AreaEdited AreaEdit(const Fixture &fixture, std::uint32_t serial,
                         std::uint64_t start, std::uint64_t end,
                         std::string text) {
  app::AreaEdited edited;
  edited.window = 1;
  edited.node = fixture.node->Id();
  edited.serial = serial;
  edited.start = start;
  edited.end = end;
  edited.text = std::move(text);
  return edited;
}

void TestAnAreaEditFollowsTheCopyBeforeTheAppHearsOfIt() {
  Fixture fixture(Kind::kTextArea);

  Expect(fixture.dispatch.Handle(
      app::FromWorker(AreaEdit(fixture, 1, 0, 0, "hello"))));
  Expect(fixture.dispatch.Handle(
      app::FromWorker(AreaEdit(fixture, 2, 1, 3, "ipp"))));

  Expect(AreaText(fixture) == "hipplo");
  Expect(fixture.node->Area()->Serial() == 2);
  Expect(fixture.events.area_edits.size() == 2);
  const auto &second = fixture.events.area_edits.at(1);
  Expect(second.start == 1 && second.end == 3);
  Expect(second.inserted->Copy(0, 3).value() == "ipp");
}

void TestAnAreaEditFromAMemfdIsMappedThroughTheMemory() {
  Fixture fixture(Kind::kTextArea);
  app::AreaEdited edited = AreaEdit(fixture, 1, 0, 0, "");
  edited.text_memfd = fixture.memory.Provide("from the memfd");

  Expect(fixture.dispatch.Handle(app::FromWorker(std::move(edited))));

  Expect(AreaText(fixture) == "from the memfd");
  Expect(fixture.memory.maps == 1);
}

void TestAnAreaEditTheCopyCannotHoldIsReportedAndChangesNothing() {
  Fixture fixture(Kind::kTextArea);
  Expect(fixture.dispatch.Handle(
      app::FromWorker(AreaEdit(fixture, 1, 0, 0, "kept"))));
  app::AreaEdited edited = AreaEdit(fixture, 2, 0, 4, "");
  edited.text_memfd = fixture.memory.Provide("replacement");
  fixture.memory.fail_map = true;

  Expect(!fixture.dispatch.Handle(app::FromWorker(std::move(edited))));

  Expect(AreaText(fixture) == "kept");
  Expect(fixture.events.area_edits.size() == 1);
}

void TestAnAreaEditForANodeThatIsNoAreaIsIgnored() {
  Fixture fixture(Kind::kField);

  Expect(fixture.dispatch.Handle(
      app::FromWorker(AreaEdit(fixture, 1, 0, 0, "x"))));
  fixture.dispatch.Handle(app::AreaSet{1, fixture.node->Id()});
  fixture.dispatch.Handle(
      app::AreaRefused{1, fixture.node->Id(), app::AreaRefusal::kStale});

  Expect(fixture.events.area_edits.empty());
  Expect(fixture.events.area_refusals.empty());
}

void TestAnAreaSetMakesTheSetTextTheCopyAndCallsNoEditHandler() {
  Fixture fixture(Kind::kTextArea);
  Expect(fixture.node->Area()->Set("the set text", fixture.memory).has_value());
  Expect(fixture.node->Area()->TakeToSend().has_value());

  fixture.dispatch.Handle(app::AreaSet{1, fixture.node->Id()});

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
  Expect(fixture.dispatch.Handle(
      app::FromWorker(AreaEdit(fixture, 1, 0, 0, "old"))));
  Expect(fixture.node->Area()->Set("new", fixture.memory).has_value());
  Expect(fixture.node->Area()->TakeToSend().has_value());

  fixture.dispatch.Handle(
      app::AreaRefused{1, fixture.node->Id(), app::AreaRefusal::kStale});

  Expect(AreaText(fixture) == "old");
  Expect(fixture.events.area_refusals.size() == 1);
  Expect(fixture.events.area_refusals.at(0) == AreaRefusal::kStale);
}

void TestAnAnswerNoSetWaitsForTellsTheAppNothing() {
  Fixture fixture(Kind::kTextArea);

  fixture.dispatch.Handle(app::AreaSet{1, fixture.node->Id()});
  fixture.dispatch.Handle(
      app::AreaRefused{1, fixture.node->Id(), app::AreaRefusal::kMemory});

  Expect(fixture.events.area_refusals.empty());
  Expect(AreaText(fixture).empty());
}

// Covers: file-tracking R33
void TestARefusalOfAnOlderSetIsNotToldAndSendsTheWaitingSet() {
  Fixture fixture(Kind::kTextArea);
  Expect(fixture.node->Area()->Set("first", fixture.memory).has_value());
  Expect(fixture.node->Area()->TakeToSend().has_value());
  Expect(fixture.node->Area()->Set("second", fixture.memory).has_value());

  fixture.dispatch.Handle(
      app::AreaRefused{1, fixture.node->Id(), app::AreaRefusal::kMemory});

  Expect(fixture.events.area_refusals.empty());
  const auto out = fixture.model.Flush();
  Expect(out.size() == 1);
  Expect(Is<app::SetAreaTextOut>(out.at(0)));
  Expect(As<app::SetAreaTextOut>(out.at(0)).text.bytes == 6);
}

void TestAFlipThatChangesASwitchIsKeptAndToldToItsNode() {
  Fixture fixture(Kind::kSwitch);
  fixture.dispatch.Handle(app::Flipped{1, fixture.node->Id(), 1, true});

  Expect(fixture.events.flips == std::vector<bool>{true});
  Expect(fixture.node->Props().on);
  Expect(fixture.node->Props().seen == 1);
  Expect(fixture.model.Flush().empty());
}

void TestAFlipToTheStateTheSwitchHasIsRecordedAndNotToldToItsNode() {
  Fixture fixture(Kind::kSwitch);
  fixture.dispatch.Handle(app::Flipped{1, fixture.node->Id(), 1, false});

  Expect(fixture.events.flips.empty());
  Expect(fixture.node->Props().seen == 1);
  Expect(!fixture.node->Props().on);
}

void TestAFlipForAnUnknownNodeOrANodeThatIsNoSwitchIsIgnored() {
  Fixture fixture;
  fixture.dispatch.Handle(app::Flipped{1, fixture.node->Id(), 1, true});
  fixture.dispatch.Handle(app::Flipped{1, 77, 1, true});
  fixture.dispatch.Handle(app::Flipped{9, fixture.node->Id(), 1, true});

  Expect(fixture.events.flips.empty());
  Expect(!fixture.node->Props().on);
  Expect(fixture.node->Props().seen == 0);
}

// Covers: toolkit-showcase R9: a `divided` is kept in the divider's state with
// its serial and told to its node.
void TestADragIsKeptWithItsSerialAndToldToTheDividersNode() {
  Fixture fixture(Kind::kDivider);
  fixture.dispatch.Handle(app::Divided{1, fixture.node->Id(), 5, 240});

  Expect(fixture.events.drags == std::vector<std::int32_t>{240});
  Expect(fixture.node->Props().divider_width == 240);
  Expect(fixture.node->Props().seen == 5);
}

void TestADragForAnUnknownNodeOrANodeThatIsNoDividerIsIgnored() {
  Fixture fixture;
  fixture.dispatch.Handle(app::Divided{1, fixture.node->Id(), 5, 240});
  fixture.dispatch.Handle(app::Divided{1, 77, 5, 240});

  Expect(fixture.events.drags.empty());
  Expect(fixture.node->Props().seen == 0);
}

// Covers: toolkit-showcase R21: a `box-sized` is told to the node it names.
void TestABoxSizeIsToldToItsNode() {
  Fixture fixture(Kind::kBox);
  fixture.dispatch.Handle(app::BoxSized{1, fixture.node->Id(), 700, 500});
  fixture.dispatch.Handle(app::BoxSized{1, 77, 700, 500});

  Expect((fixture.events.sizes ==
          std::vector<std::pair<std::int32_t, std::int32_t>>{{700, 500}}));
}

// Covers: files-app R44: a `field-focus` is kept in the field's state and told
// to its node when it differs from what the field had.
void TestAFieldFocusIsKeptAndToldToItsNodeWhenItChanges() {
  Fixture fixture;
  Expect(!fixture.node->Focused());
  fixture.dispatch.Handle(app::FieldFocus{1, fixture.node->Id(), true});
  Expect(fixture.node->Focused());
  Expect(fixture.events.focus_changes == std::vector<bool>{true});
  fixture.dispatch.Handle(app::FieldFocus{1, fixture.node->Id(), true});
  Expect(fixture.events.focus_changes == std::vector<bool>{true});
  fixture.dispatch.Handle(app::FieldFocus{1, fixture.node->Id(), false});
  Expect(!fixture.node->Focused());
  Expect((fixture.events.focus_changes == std::vector<bool>{true, false}));
  Expect(fixture.model.Flush().empty());
}

void TestAFieldFocusForAnUnknownNodeOrANodeThatIsNoFieldIsIgnored() {
  Fixture fixture(Kind::kButton);
  fixture.dispatch.Handle(app::FieldFocus{1, fixture.node->Id(), true});
  fixture.dispatch.Handle(app::FieldFocus{1, 77, true});
  fixture.dispatch.Handle(app::FieldFocus{9, fixture.node->Id(), true});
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

  [[nodiscard]] app::GridEvent Event(std::uint32_t serial,
                                     app::GridEventKind kind, std::uint32_t row,
                                     std::uint32_t column) const {
    return app::GridEvent{1,      node->Id(), serial, kind,         row,
                          column, false,      false,  std::string()};
  }
};

void TestAGridEventsAreGivenToTheNodeInOrderWithTheirSerials() {
  GridFixture fixture(10, 10);

  fixture.dispatch.Handle(
      fixture.Event(1, app::GridEventKind::kSelected, 2, 3));
  fixture.dispatch.Handle(
      fixture.Event(2, app::GridEventKind::kStartEdit, 2, 3));
  fixture.dispatch.Handle(fixture.Event(3, app::GridEventKind::kPending, 2, 3));
  fixture.dispatch.Handle(fixture.Event(4, app::GridEventKind::kCleared, 2, 3));

  Expect(fixture.events.grid_events.size() == 4);
  Expect(fixture.events.grid_events.at(0).kind ==
         app::GridEventKind::kSelected);
  Expect(fixture.events.grid_events.at(1).kind ==
         app::GridEventKind::kStartEdit);
  Expect(fixture.events.grid_events.at(2).kind == app::GridEventKind::kPending);
  Expect(fixture.events.grid_events.at(3).kind == app::GridEventKind::kCleared);
  Expect(fixture.events.grid_events.at(0).row == 2 &&
         fixture.events.grid_events.at(0).column == 3);
  Expect(fixture.node->Heard().serial == 4);
}

void TestTheSerialIsRecordedBeforeTheAppHearsOfTheEvent() {
  GridFixture fixture(10, 10);
  std::uint32_t serial_heard = 0;
  fixture.events.during_grid_event = [&] {
    serial_heard = fixture.node->Heard().serial;
  };

  fixture.dispatch.Handle(
      fixture.Event(7, app::GridEventKind::kSelected, 1, 1));

  Expect(serial_heard == 7);
}

void TestTheSelectionIsTheCellOfTheLatestEventHeard() {
  GridFixture fixture(10, 10);
  Expect(fixture.node->Heard().selected == Cell{0, 0});

  fixture.dispatch.Handle(
      fixture.Event(1, app::GridEventKind::kSelected, 4, 5));
  fixture.dispatch.Handle(fixture.Event(2, app::GridEventKind::kPending, 6, 7));
  fixture.dispatch.Handle(
      fixture.Event(3, app::GridEventKind::kCommitted, 8, 9));

  Expect(fixture.node->Heard().selected == Cell{8, 9});
}

void TestAnEventOutsideTheGridsSizeIsDroppedAfterItsSerialIsRecorded() {
  GridFixture fixture(5, 3);

  fixture.dispatch.Handle(
      fixture.Event(1, app::GridEventKind::kSelected, 2, 2));
  // The grid shrank since the worker sent these.
  fixture.dispatch.Handle(
      fixture.Event(2, app::GridEventKind::kSelected, 5, 0));
  fixture.dispatch.Handle(
      fixture.Event(3, app::GridEventKind::kCommitted, 0, 3));
  fixture.dispatch.Handle(fixture.Event(4, app::GridEventKind::kPending, 9, 9));

  Expect(fixture.events.grid_events.size() == 1);
  Expect(fixture.node->Heard().serial == 4);
  // An event outside the grid is not the selection.
  Expect(fixture.node->Heard().selected == Cell{2, 2});
}

void TestTheLastRowAndColumnAreInsideTheGrid() {
  GridFixture fixture(5, 3);

  fixture.dispatch.Handle(
      fixture.Event(1, app::GridEventKind::kSelected, 4, 2));

  Expect(fixture.events.grid_events.size() == 1);
}

// Covers: file-tracking R39: a key on the focused grid goes to its input,
// which moves the selection and tells the app and the worker, and is not the
// window's key; the key's release is not either.
void TestAKeyOnTheFocusedGridGoesToItsInputAndIsTaken() {
  GridFixture fixture(10, 10);
  const auto focus = static_cast<std::int32_t>(fixture.node->Id());
  constexpr std::uint32_t kDown = 0xff54;

  fixture.dispatch.Handle(app::Key{1, kDown, "", true, false, 0, focus, 0});
  fixture.dispatch.Handle(app::Key{1, kDown, "", false, false, 0, focus, 0});

  Expect(fixture.events.grid_events.size() == 1);
  Expect(fixture.events.grid_events.at(0).row == 1);
  Expect(fixture.node->Heard().selected == Cell{1, 0});
  Expect(fixture.window_events.keys.empty());
  Expect(fixture.node->Input()->Editor().Selected().row == 1);
}

// Covers: file-tracking R39: a key the grid takes none of, or one on another
// node, is the window's.
void TestAKeyTheGridDoesNotTakeIsTheWindows() {
  GridFixture fixture(10, 10);
  const auto focus = static_cast<std::int32_t>(fixture.node->Id());
  constexpr std::uint32_t kControlC = 'c';

  fixture.dispatch.Handle(
      app::Key{1, kControlC, "c", true, false, 8, focus, 0});
  fixture.dispatch.Handle(app::Key{1, 0xff54, "", true, false, 0, -1, 0});

  Expect(fixture.window_events.keys.size() == 2);
  Expect(fixture.events.grid_events.empty());
}

// Covers: file-tracking R39: a press the worker names by cell is the input's:
// a press on another cell selects it, and a press on a header, or outside the
// grid, selects nothing.
void TestAGridPointerGoesToTheInput() {
  GridFixture fixture(10, 10);
  const std::uint32_t grid = fixture.node->Id();

  fixture.dispatch.Handle(app::GridPointer{1, grid, 3, 2, false, 1, 0, 0});
  Expect(fixture.events.grid_events.size() == 1);
  Expect(fixture.node->Heard().selected == Cell{3, 2});

  fixture.dispatch.Handle(app::GridPointer{1, grid, 0, 0, true, 1, 0, 0});
  fixture.dispatch.Handle(app::GridPointer{1, grid, 10, 0, false, 1, 0, 0});
  fixture.dispatch.Handle(app::GridPointer{1, 77, 0, 0, false, 1, 0, 0});
  Expect(fixture.events.grid_events.size() == 1);

  // A double press on the selected cell starts an edit.
  fixture.dispatch.Handle(app::GridPointer{1, grid, 3, 2, false, 2, 0, 0});
  Expect(fixture.events.grid_events.size() == 2);
  Expect(fixture.events.grid_events.at(1).kind ==
         app::GridEventKind::kStartEdit);
}

void TestAGridEventForAnotherNodeOrAnUnknownOneIsIgnored() {
  Fixture field;
  field.dispatch.Handle(app::GridEvent{1, field.node->Id(), 1,
                                       app::GridEventKind::kSelected, 0, 0,
                                       false, false, std::string()});
  field.dispatch.Handle(app::GridEvent{1, 77, 1, app::GridEventKind::kSelected,
                                       0, 0, false, false, std::string()});
  field.dispatch.Handle(app::GridEvent{9, field.node->Id(), 1,
                                       app::GridEventKind::kSelected, 0, 0,
                                       false, false, std::string()});

  Expect(field.events.grid_events.empty());
  Expect(field.node->Heard().serial == 0);
}

// jscpd:ignore-start (a test names what it sets up)
void TestAnAnswerToAnOutstandingGroupIsGivenToTheNode() {
  GridFixture fixture(10, 10);
  Expect(fixture.node->Grid()->Set({0, 0}, "a", CellKind::kStart).has_value());
  Expect(fixture.node->Grid()->TakeGroup().has_value());

  fixture.dispatch.Handle(app::CellsSet{1, fixture.node->Id()});

  Expect(fixture.events.grid_answers == std::vector<bool>{false});
  Expect(!fixture.node->Grid()->HasUnsent());
}
// jscpd:ignore-end

// jscpd:ignore-start (a test names what it sets up)
void TestARefusalMarksTheGroupsCellsChangedAndIsGivenToTheNode() {
  GridFixture fixture(10, 10);
  Expect(fixture.node->Grid()->Set({0, 0}, "a", CellKind::kStart).has_value());
  Expect(fixture.node->Grid()->TakeGroup().has_value());

  fixture.dispatch.Handle(app::CellsRefused{1, fixture.node->Id()});

  Expect(fixture.events.grid_answers == std::vector<bool>{true});
  Expect(fixture.node->Grid()->HasUnsent());
}
// jscpd:ignore-end

void TestAnAnswerNoGroupWaitsForTellsTheNodeNothing() {
  GridFixture fixture(10, 10);

  fixture.dispatch.Handle(app::CellsSet{1, fixture.node->Id()});
  fixture.dispatch.Handle(app::CellsRefused{1, fixture.node->Id()});
  fixture.dispatch.Handle(app::CellsSet{1, 77});

  Expect(fixture.events.grid_answers.empty());
}

void TestOnlyAGridHoldsACopyOfCells() {
  Fixture field;
  Expect(field.node->Grid() == nullptr);
  GridFixture grid(2, 2);
  Expect(grid.node->Grid() != nullptr);
}

// Covers: toolkit-parts R51: a `text-step` goes to the stack of the field's
// window, keyed by the window and the node, and to no other.
void TestATextStepGoesToTheStackOfTheFieldsWindow() {
  Fixture fixture;
  FakeStack stack;
  fixture.stacks.SetStack(1, &stack);
  fixture.dispatch.Handle(
      app::TextStep{1, fixture.node->Id(), 7, app::UndoChange::kAdded});
  fixture.dispatch.Handle(
      app::TextStep{1, fixture.node->Id(), 7, app::UndoChange::kMerged});

  Expect(stack.steps.size() == 2);
  Expect(stack.steps.size() == 2 &&
         stack.steps.at(0) ==
             "1/" + std::to_string(fixture.node->Id()) + " 0 7");
  Expect(stack.steps.size() == 2 &&
         stack.steps.at(1) ==
             "1/" + std::to_string(fixture.node->Id()) + " 1 7");
}

void TestATextStepForAWindowWithNoStackIsIgnored() {
  Fixture fixture;
  fixture.dispatch.Handle(app::TextStep{1, 3, 7, app::UndoChange::kAdded});
  fixture.dispatch.Handle(app::TextStep{9, 3, 7, app::UndoChange::kAdded});
  Expect(fixture.stacks.Stack(1) == nullptr);
}

// Covers: toolkit-parts R51: a text field losing keyboard focus drops its
// Typing steps; gaining it, or any other kind of node, drops nothing.
void TestATextFieldLosingFocusIsForgottenByItsStack() {
  Fixture fixture;
  FakeStack stack;
  fixture.stacks.SetStack(1, &stack);
  fixture.dispatch.Handle(app::FieldFocus{1, fixture.node->Id(), true});
  Expect(stack.steps.empty());
  fixture.dispatch.Handle(app::FieldFocus{1, fixture.node->Id(), false});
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
  fixture.dispatch.Handle(app::Focus{9, true});
  Expect(fixture.stacks.Pick(&app_stack) == &app_stack);
  fixture.dispatch.Handle(app::Focus{1, true});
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
  fixture.dispatch.Handle(
      app::Region{1, fixture.node->Id(), app::RegionKind::kClicked, 1});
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
  fixture.dispatch.Handle(app::Region{1, id, app::RegionKind::kClicked, 1});
  fixture.dispatch.Handle(app::Submitted{1, id});
  fixture.dispatch.Handle(app::Close{1});
  fixture.dispatch.Handle(app::TextPointer{1, id, app::TextPointerKind::kPress,
                                           0, 5, 5, 0, 1, kNoModifiers, 10});
  Expect(stack.steps == (std::vector<std::string>(4, "break")));
  stack.steps.clear();

  fixture.dispatch.Handle(app::Hovered{1, id, true});
  fixture.dispatch.Handle(app::Resized{1, 500, 400});
  fixture.dispatch.Handle(app::Focus{1, false});
  fixture.dispatch.Handle(app::RowsWanted{1, id, 0, 3});
  fixture.dispatch.Handle(app::FieldFocus{1, id, true});
  fixture.dispatch.Handle(app::TextFocus{1, id, true});
  fixture.dispatch.Handle(app::TextViewport{1, id, 100, 50, 0, 0, 0});
  fixture.dispatch.Handle(app::Region{2, id, app::RegionKind::kClicked, 1});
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
  fixture.dispatch.Handle(
      app::Key{1, kShiftL, "", true, false, kNoModifiers, id, 5});
  Expect(stack.steps.empty());
  // A key the field takes, its repeat and its release end no run.
  fixture.dispatch.Handle(
      app::Key{1, 65, "a", true, false, kNoModifiers, id, 6});
  fixture.dispatch.Handle(
      app::Key{1, 65, "a", true, true, kNoModifiers, id, 7});
  fixture.dispatch.Handle(
      app::Key{1, 65, "a", false, false, kNoModifiers, id, 8});
  Expect(stack.steps.empty());
  // A key nothing took, and its release, each do.
  text.takes = false;
  fixture.dispatch.Handle(
      app::Key{1, 66, "b", true, false, kNoModifiers, id, 9});
  fixture.dispatch.Handle(
      app::Key{1, 66, "b", false, false, kNoModifiers, id, 10});
  Expect(stack.steps == (std::vector<std::string>{"break", "break"}));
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
  fixture.dispatch.Handle(
      app::Key{1, 65, "a", true, false, kNoModifiers, id, 42});
  Expect(text.heard == (std::vector<std::string>{"key " + name + " 65 42"}));
  Expect(fixture.window_events.keys.empty());
  text.takes = false;
  fixture.dispatch.Handle(
      app::Key{1, 66, "b", true, false, kNoModifiers, id, 43});
  fixture.dispatch.Handle(
      app::Key{1, 67, "c", true, false, kNoModifiers, -1, 44});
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
  fixture.dispatch.Handle(app::TextPointer{1, id, app::TextPointerKind::kDrag,
                                           7, 5, 5, 0, 1, kNoModifiers, 10});
  fixture.dispatch.Handle(app::TextFocus{1, id, false});
  fixture.dispatch.Handle(app::TextViewport{1, id, 120, 50, 0, 0, 0});
  Expect(text.heard == (std::vector<std::string>{"pointer " + name + " 1 7",
                                                 "focus " + name + " off",
                                                 "viewport " + name + " 120"}));
  text.heard.clear();
  fixture.dispatch.Handle(app::TextFocus{9, id, true});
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
  fixture.dispatch.Handle(app::AreaSet{1, id, 4});
  fixture.dispatch.Handle(
      app::AreaRefused{1, id, app::AreaRefusal::kMemory, 5});
  fixture.dispatch.Handle(app::AreaSet{1, id, 0});
  fixture.dispatch.Handle(
      app::AreaRefused{1, id, app::AreaRefusal::kMemory, 0});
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
  TestAnAcceptedEditIsKeptWithItsSerialAndSendsNothing();
  TestAnAmendedEditIsSentAsASetFieldWithThatEditsSerial();
  TestAnAmendmentEqualToTheEditSendsNothing();
  TestAnAmendmentThatBreaksARuleIsDroppedAndTheEditStands();
  TestAFieldThatRemovesItselfInItsHandlerIsNotAmended();
  TestAWindowThatClosesInAnEditHandlerIsNotAmended();
  TestALaterSetTextCarriesTheLatestSerial();
  TestASubmitReachesTheField();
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
  TestAnAreaEditFollowsTheCopyBeforeTheAppHearsOfIt();
  TestAnAreaEditFromAMemfdIsMappedThroughTheMemory();
  TestAnAreaEditTheCopyCannotHoldIsReportedAndChangesNothing();
  TestAnAreaEditForANodeThatIsNoAreaIsIgnored();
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
  TestAFieldFocusIsKeptAndToldToItsNodeWhenItChanges();
  TestAFieldFocusForAnUnknownNodeOrANodeThatIsNoFieldIsIgnored();
  TestAGridEventsAreGivenToTheNodeInOrderWithTheirSerials();
  TestTheSerialIsRecordedBeforeTheAppHearsOfTheEvent();
  TestTheSelectionIsTheCellOfTheLatestEventHeard();
  TestAnEventOutsideTheGridsSizeIsDroppedAfterItsSerialIsRecorded();
  TestTheLastRowAndColumnAreInsideTheGrid();
  TestAKeyOnTheFocusedGridGoesToItsInputAndIsTaken();
  TestAKeyTheGridDoesNotTakeIsTheWindows();
  TestAGridPointerGoesToTheInput();
  TestAGridEventForAnotherNodeOrAnUnknownOneIsIgnored();
  TestAnAnswerToAnOutstandingGroupIsGivenToTheNode();
  TestARefusalMarksTheGroupsCellsChangedAndIsGivenToTheNode();
  TestAnAnswerNoGroupWaitsForTellsTheNodeNothing();
  TestOnlyAGridHoldsACopyOfCells();
  TestATextStepGoesToTheStackOfTheFieldsWindow();
  TestATextStepForAWindowWithNoStackIsIgnored();
  TestATextFieldLosingFocusIsForgottenByItsStack();
  TestAWindowGainingFocusMakesItsStackActive();
  TestNothingBreaksARunBeforeTheTextInputIsSet();
  TestEachMessageR51ListsBreaksTheRunsFirst();
  TestAKeyBreaksTheRunsUnlessItIsAModifierOrTheRepeatOfATakenKey();
  TestAKeyGoesToTheTextInputAndTheWindowHearsItOnlyWhenNotTaken();
  TestPointerFocusAndViewportReachTheTextInput();
  TestAnAreaAnswerCarriesItsSerialToTheTextInput();
  return check_status();
}
