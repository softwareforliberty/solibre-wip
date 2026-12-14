// Covers: toolkit-demo R35, R42, R47, R57, text-editor R10, R12,
// system-settings R14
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
#include "core/node_state.h"
#include "core/window_model.h"
#include "protocol/app.h"
#include "scene/rules.h"
#include "solibre/toolkit/types.h"

// The numbers are ids, rows and serials.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

namespace app = solibre::display::protocol::app;
namespace scene = solibre::display::scene;
using solibre::testing::Expect;
using solibre::toolkit::AreaRefusal;
using solibre::toolkit::Key;
using solibre::toolkit::Size;
// jscpd:ignore-start (each file names the symbols it uses)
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
  Dispatch dispatch{windows, closing, memory};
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
  Dispatch dispatch{windows, closing, memory};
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
  Expect(out.size() == 1);
  Expect(As<app::SetField>(out.at(0)).text == "ABC");
  Expect(As<app::SetField>(out.at(0)).seen == 4);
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

void TestAMemoryRefusalIsNoMemoryAndAnAnswerSendsTheWaitingSet() {
  Fixture fixture(Kind::kTextArea);
  Expect(fixture.node->Area()->Set("first", fixture.memory).has_value());
  Expect(fixture.node->Area()->TakeToSend().has_value());
  Expect(fixture.node->Area()->Set("second", fixture.memory).has_value());

  fixture.dispatch.Handle(
      app::AreaRefused{1, fixture.node->Id(), app::AreaRefusal::kMemory});

  Expect(fixture.events.area_refusals.at(0) == AreaRefusal::kNoMemory);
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

// Covers: image-editor R2.
void TestAPointerReachesTheRegionItNamesWithItsPlaceAndShift() {
  Fixture fixture(Kind::kRegion);
  fixture.dispatch.Handle(app::Pointer{1, fixture.node->Id(),
                                       app::PointerKind::kMotion,
                                       app::PointerButton::kRight, -4, 900,
                                       true});
  fixture.dispatch.Handle(app::Pointer{1, 77, app::PointerKind::kPress,
                                       app::PointerButton::kLeft, 0, 0, false});

  Expect(fixture.events.pointers.size() == 1);
  const auto &event = fixture.events.pointers.at(0);
  Expect(event.kind == solibre::toolkit::PointerKind::kMotion);
  Expect(event.button == solibre::toolkit::PointerButton::kRight);
  Expect(event.place.x == -4 && event.place.y == 900 && event.shift);
}

// Covers: image-editor R8.
void TestASlidThatChangesASliderIsKeptAndToldToItsNode() {
  Fixture fixture(Kind::kSlider);
  fixture.dispatch.Handle(app::Slid{1, fixture.node->Id(), 2, 40});
  fixture.dispatch.Handle(app::Slid{1, fixture.node->Id(), 3, 40});

  Expect(fixture.events.slides == std::vector<int>{40});
  Expect(fixture.node->Props().slider_value == 40);
  Expect(fixture.node->Props().seen == 3);
  Expect(fixture.model.Flush().empty());
}

void TestASlidForANodeThatIsNoSliderIsIgnored() {
  Fixture fixture(Kind::kSwitch);
  fixture.dispatch.Handle(app::Slid{1, fixture.node->Id(), 1, 40});

  Expect(fixture.events.slides.empty());
  Expect(fixture.node->Props().seen == 0);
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
  TestAWindowWithNoEventsHearsNoKeyOrFocus();
  TestTheSessionsOwnMessagesAreLeftAlone();
  TestAnAreaEditFollowsTheCopyBeforeTheAppHearsOfIt();
  TestAnAreaEditFromAMemfdIsMappedThroughTheMemory();
  TestAnAreaEditTheCopyCannotHoldIsReportedAndChangesNothing();
  TestAnAreaEditForANodeThatIsNoAreaIsIgnored();
  TestAnAreaSetMakesTheSetTextTheCopyAndCallsNoEditHandler();
  TestARefusedSetKeepsTheCopyAndTellsTheAppWhy();
  TestAnAnswerNoSetWaitsForTellsTheAppNothing();
  TestAMemoryRefusalIsNoMemoryAndAnAnswerSendsTheWaitingSet();
  TestAFlipThatChangesASwitchIsKeptAndToldToItsNode();
  TestAFlipToTheStateTheSwitchHasIsRecordedAndNotToldToItsNode();
  TestAFlipForAnUnknownNodeOrANodeThatIsNoSwitchIsIgnored();
  TestAPointerReachesTheRegionItNamesWithItsPlaceAndShift();
  TestASlidThatChangesASliderIsKeptAndToldToItsNode();
  TestASlidForANodeThatIsNoSliderIsIgnored();
  return check_status();
}
