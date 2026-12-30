// Covers: toolkit-demo R51, R54, R56, system-settings R14
//
// One node's record and its place among its parent's children: the limits of
// its text, placeholder and label at their edges, where a child goes, a list's
// rows, what leaving takes away, the motions that stand, and what a node in a
// window adds to the window's counts.
#include "core/node_state.h"

#include <cstddef>
#include <cstdint>
#include <expected>
#include <initializer_list>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../support.h"
#include "core/grid_editor.h"
#include "core/window_model.h"
#include "protocol/app.h"
#include "scene/grid_keys.h"
#include "scene/rules.h"
#include "solibre/toolkit/error.h"
#include "solibre/toolkit/types.h"

// The numbers are the spec's limits and rows.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

// jscpd:ignore-start (each file names the symbols it uses)
namespace app = solibre::display::protocol::app;
namespace scene = solibre::display::scene;
using scene::Kind;
using solibre::testing::Expect;
using solibre::toolkit::Cell;
using solibre::toolkit::Error;
using solibre::toolkit::detail::CheckRecord;
using solibre::toolkit::detail::NodeState;
using solibre::toolkit::detail::PendingChanges;
using solibre::toolkit::detail::Placement;
using solibre::toolkit::detail::Properties;
using solibre::toolkit::detail::TextBytesOf;
using solibre::toolkit::detail::WindowModel;
using solibre::toolkit::detail::WindowSpec;
using solibre::toolkit::testing::FakeNodeEvents;
using solibre::toolkit::testing::FakeWindowEvents;
using Node = std::unique_ptr<NodeState>;
// jscpd:ignore-end

bool Refused(const std::expected<void, Error> &result, Error error) {
  return !result.has_value() && result.error() == error;
}

// A window model with its events and its shared change count.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
struct Window {
  PendingChanges pending;
  FakeWindowEvents events;
  WindowModel model{1,
                    WindowSpec{.title = "Title",
                               .size = {.width = 400, .height = 300},
                               .minimum = {.width = 200, .height = 100},
                               .resizable = true},
                    &events, pending};

  // Sends what is pending, as the loop does at the end of a turn.
  void Settle() {
    (void)model.Flush();
    pending.Reset();
  }
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

// A node of the kind with `properties`, under `parent`.
Node AddWith(NodeState &parent, Kind kind, Properties properties,
             Placement placement = {}) {
  Node node = std::make_unique<NodeState>(kind, std::move(properties), nullptr);
  Expect(parent.Adopt(*node, placement).has_value());
  return node;
}

Node Add(NodeState &parent, Kind kind) {
  return AddWith(parent, kind, Properties{});
}

// A kilobyte, which the window counts its text in.
constexpr std::size_t kKilobyte = 1024;

Properties ListOf(std::uint32_t rows) {
  Properties properties;
  properties.rows = rows;
  return properties;
}

void TestAFieldsTextAndPlaceholderAndALabelAreHeldToTheirLimitsExactly() {
  Properties field;
  field.text = std::string(1024, 'a');
  field.placeholder = std::string(256, 'p');
  field.item.label = std::string(256, 'l');
  Expect(CheckRecord(Kind::kField, field).has_value());

  Properties long_text = field;
  long_text.text.push_back('a');
  Expect(
      Refused(CheckRecord(Kind::kField, long_text), Error::kFieldTextTooLong));
  Properties long_placeholder = field;
  long_placeholder.placeholder.push_back('p');
  Expect(Refused(CheckRecord(Kind::kField, long_placeholder),
                 Error::kTextTooLong));
  Properties long_label = field;
  long_label.item.label.push_back('l');
  Expect(Refused(CheckRecord(Kind::kField, long_label), Error::kTextTooLong));
  Expect(Refused(CheckRecord(Kind::kBox, long_label), Error::kTextTooLong));
}

void TestTheBytesOfTextANodeHoldsDependOnItsKind() {
  Properties properties;
  properties.text = "abcd";
  properties.placeholder = "xy";
  Expect(TextBytesOf(Kind::kText, properties) == 4);
  Expect(TextBytesOf(Kind::kField, properties) == 6);
  Expect(TextBytesOf(Kind::kBox, properties) == 0);
  Expect(TextBytesOf(Kind::kButton, properties) == 0);
}

void TestAChildGoesLastOrBeforeAChildOfTheSameParent() {
  NodeState parent(Kind::kBox, Properties{}, nullptr);
  const Node first = Add(parent, Kind::kBox);
  const Node second = Add(parent, Kind::kBox);
  Expect(parent.Children().size() == 2);
  Expect(parent.Children().at(0) == first.get());
  Expect(parent.Children().at(1) == second.get());
  Expect(first->Parent() == &parent);

  const Node before_second =
      AddWith(parent, Kind::kBox, Properties{},
              Placement{.before = second.get(), .row = 0});
  Expect(parent.Children().size() == 3);
  Expect(parent.Children().at(0) == first.get());
  Expect(parent.Children().at(1) == before_second.get());
  Expect(parent.Children().at(2) == second.get());

  // A node that is not a child of the parent is no place to go before.
  const NodeState stranger(Kind::kBox, Properties{}, nullptr);
  NodeState extra(Kind::kBox, Properties{}, nullptr);
  Expect(Refused(parent.Adopt(extra, Placement{.before = &stranger, .row = 0}),
                 Error::kBeforeNotAChild));
  Expect(parent.Children().size() == 3);
  Expect(extra.Parent() == nullptr);
}

void TestAListPlacesItsChildrenByRow() {
  NodeState list(Kind::kList, ListOf(5), nullptr);
  const Node at_two = AddWith(list, Kind::kBox, Properties{},
                              Placement{.before = nullptr, .row = 2});
  Expect(at_two->Row() == 2);
  const Node at_three = AddWith(list, Kind::kBox, Properties{},
                                Placement{.before = nullptr, .row = 3});
  Expect(at_three->Row() == 3);

  NodeState held(Kind::kBox, Properties{}, nullptr);
  Expect(Refused(list.Adopt(held, Placement{.before = nullptr, .row = 2}),
                 Error::kRowHeld));
  NodeState past(Kind::kBox, Properties{}, nullptr);
  Expect(Refused(list.Adopt(past, Placement{.before = nullptr, .row = 5}),
                 Error::kRowOutOfRange));
  // A row below the others' is free, and no `before` is given under a list.
  NodeState lowest(Kind::kBox, Properties{}, nullptr);
  Expect(
      Refused(list.Adopt(lowest, Placement{.before = at_two.get(), .row = 0}),
              Error::kBeforeUnderList));
  Expect(
      list.Adopt(lowest, Placement{.before = nullptr, .row = 0}).has_value());
  Expect(lowest.Row() == 0);
  Expect(list.Children().size() == 3);
}

void TestARowIsOnlyAListChildsAndGoesWhenTheChildLeaves() {
  NodeState box(Kind::kBox, Properties{}, nullptr);
  const Node child = AddWith(box, Kind::kBox, Properties{},
                             Placement{.before = nullptr, .row = 3});
  Expect(child->Row() == 0);

  NodeState list(Kind::kList, ListOf(5), nullptr);
  NodeState row(Kind::kBox, Properties{}, nullptr);
  Expect(list.Adopt(row, Placement{.before = nullptr, .row = 4}).has_value());
  Expect(row.Row() == 4);
  list.Release(row);
  Expect(row.Row() == 0);
  Expect(row.Parent() == nullptr);
  Expect(list.Children().empty());
  // The row is free for another child.
  NodeState again(Kind::kBox, Properties{}, nullptr);
  Expect(list.Adopt(again, Placement{.before = nullptr, .row = 4}).has_value());
}

void TestAListsRowCountStaysAboveTheHighestRowAChildHolds() {
  NodeState list(Kind::kList, ListOf(5), nullptr);
  const Node at_three = AddWith(list, Kind::kBox, Properties{},
                                Placement{.before = nullptr, .row = 3});
  Expect(Refused(list.Edit([](Properties &p) { p.rows = 3; }),
                 Error::kRowsBelowChild));
  Expect(list.Props().rows == 5);
  Expect(list.Edit([](Properties &p) { p.rows = 4; }).has_value());
  Expect(list.Props().rows == 4);
  Expect(at_three->Row() == 3);
  // A list with no child has no row to keep above.
  NodeState empty(Kind::kList, ListOf(5), nullptr);
  Expect(empty.Edit([](Properties &p) { p.rows = 0; }).has_value());
  // A box has no rows to keep.
  NodeState box(Kind::kBox, Properties{}, nullptr);
  const Node child = Add(box, Kind::kBox);
  Expect(box.Edit([](Properties &p) { p.rows = 0; }).has_value());
}

void TestAChangeThatBreaksARuleChangesNothing() {
  NodeState field(Kind::kField, Properties{}, nullptr);
  Expect(field.Edit([](Properties &p) { p.text = "kept"; }).has_value());
  Expect(Refused(field.Edit([](Properties &p) {
    p.text = std::string(1025, 'x');
    p.gap = "changed";
  }),
                 Error::kFieldTextTooLong));
  Expect(field.Props().text == "kept");
  Expect(field.Props().gap.empty());
}

void TestReleasingANodeThatIsNotAChildDoesNothing() {
  NodeState box(Kind::kBox, Properties{}, nullptr);
  const Node child = Add(box, Kind::kBox);
  NodeState other(Kind::kBox, Properties{}, nullptr);
  other.Release(*child);
  Expect(child->Parent() == &box);
  Expect(box.Children().size() == 1);
  box.Release(*child);
  Expect(child->Parent() == nullptr);
  Expect(box.Children().empty());
}

void TestASubtreeIsEachNodeBeforeItsChildren() {
  NodeState root(Kind::kBox, Properties{}, nullptr);
  const Node first = Add(root, Kind::kBox);
  const Node inner = Add(*first, Kind::kBox);
  const Node second = Add(root, Kind::kBox);
  const std::vector<NodeState *> order = root.Subtree();
  Expect(order.size() == 4);
  Expect(order.at(0) == &root);
  Expect(order.at(1) == first.get());
  Expect(order.at(2) == inner.get());
  Expect(order.at(3) == second.get());
  const NodeState &view = root;
  Expect(view.Subtree().size() == 4);
  Expect(view.Subtree().at(2) == inner.get());
}

void TestANodeThatJoinsAWindowTakesItsIdAndLeavesWithItsParent() {
  Window window;
  NodeState &root = window.model.Root();
  const Node box = Add(root, Kind::kBox);
  const Node inner = Add(*box, Kind::kBox);
  Expect(box->Window() == &window.model);
  Expect(inner->Window() == &window.model);
  Expect(box->Id() != 0);
  Expect(inner->Id() != 0 && inner->Id() != box->Id());
  Expect(window.model.NodeCount() == 3);

  root.Release(*box);
  Expect(box->Window() == nullptr);
  Expect(inner->Window() == nullptr);
  Expect(window.model.NodeCount() == 1);
}

void TestAWindowCountsTheTextOfItsNodesAndRefusesMoreThanItsLimit() {
  Window window;
  NodeState &root = window.model.Root();
  Properties full;
  full.text = std::string(1024, 'a');
  std::vector<Node> fields;
  fields.reserve(255);
  for (int index = 0; index < 255; ++index) {
    fields.push_back(AddWith(root, Kind::kField, full));
  }
  Expect(window.model.Counts().text_bytes == kKilobyte * 255);
  // The last kilobyte is the field's text and its placeholder together.
  Properties last;
  last.text = std::string(1000, 'a');
  last.placeholder = std::string(24, 'p');
  const Node final_field = AddWith(root, Kind::kField, last);
  Expect(window.model.Counts().text_bytes == kKilobyte * 256);
  Expect(Refused(final_field->Edit([](Properties &p) { p.placeholder += 'p'; }),
                 Error::kWindowTextTooLong));
  Expect(final_field->Props().placeholder.size() == 24);
  Expect(final_field->Edit([](Properties &p) { p.placeholder.pop_back(); })
             .has_value());
  Expect(window.model.Counts().text_bytes == kKilobyte * 256 - 1);
}

void TestAFollowedModelIsKeptAndCounted() {
  Window window;
  const Node field = Add(window.model.Root(), Kind::kField);
  field->Model()->text = "abcdef";
  Expect(field->FollowModel());
  Expect(field->Props().text == "abcdef");
  Expect(window.model.Counts().text_bytes == 6);
  // A field in no window counts for no window.
  NodeState detached_field(Kind::kField, Properties{}, nullptr);
  detached_field.Model()->text = "xy";
  Expect(detached_field.FollowModel());
  Expect(detached_field.Props().text == "xy");
}

void TestAFlipIsKeptWithItsSerialAndNotSentBack() {
  Window window;
  const Node flipper = Add(window.model.Root(), Kind::kSwitch);
  (void)window.model.Flush();
  Expect(!flipper->Props().on);
  flipper->Flip(true, 5);
  Expect(flipper->Props().on);
  Expect(flipper->Props().seen == 5);
  Expect(window.model.Flush().empty());
  flipper->Flip(false, 6);
  Expect(!flipper->Props().on);
  Expect(flipper->Props().seen == 6);
  Expect(window.model.Flush().empty());
}

void TestAnAmendmentIsAnEditUnlessItIsTheTextThereIsOrBreaksARule() {
  NodeState field(Kind::kField, Properties{}, nullptr);
  Expect(field.Edit([](Properties &p) { p.text = "same"; }).has_value());
  Expect(field.Amend("same"));
  Expect(field.Amend("other"));
  Expect(field.Props().text == "other");
  Expect(!field.Amend(std::string(1025, 'x')));
  Expect(field.Props().text == "other");
}

app::Animate AnimateOf(app::Property property) {
  app::Animate animate;
  animate.property = property;
  animate.from = "0";
  animate.to = "255";
  animate.duration = "100";
  animate.repeat = 1;
  return animate;
}

app::SetTransition TransitionOf(app::Property property,
                                const std::string &duration) {
  app::SetTransition transition;
  transition.property = property;
  transition.duration = duration;
  return transition;
}

void TestAMotionOfAPropertyReplacesTheOneItHadAndEachKindStandsApart() {
  Window window;
  const Node box = Add(window.model.Root(), Kind::kBox);
  Expect(box->AddMotion(TransitionOf(app::Property::kFill, "100")).has_value());
  Expect(box->AddMotion(AnimateOf(app::Property::kFill)).has_value());
  // A transition and an animation of one property are two.
  Expect(window.model.Counts().motions == 2);
  Expect(box->AddMotion(TransitionOf(app::Property::kFill, "200")).has_value());
  Expect(window.model.Counts().motions == 2);
  Expect(box->AddMotion(AnimateOf(app::Property::kFill)).has_value());
  Expect(window.model.Counts().motions == 2);
  Expect(
      box->AddMotion(TransitionOf(app::Property::kOpacity, "100")).has_value());
  Expect(window.model.Counts().motions == 3);
  // A transition of duration 0 takes the transition away, and a stop the
  // animation, and neither takes the other kind's.
  Expect(box->AddMotion(TransitionOf(app::Property::kFill, "0")).has_value());
  Expect(window.model.Counts().motions == 2);
  app::StopAnimation stop;
  stop.property = app::Property::kFill;
  Expect(box->AddMotion(stop).has_value());
  Expect(window.model.Counts().motions == 1);
  Expect(box->AddMotion(stop).has_value());
  Expect(window.model.Counts().motions == 1);
}

void TestAMotionOfANodeInNoWindowIsKeptForTheWindowItJoins() {
  NodeState box(Kind::kBox, Properties{}, nullptr);
  Expect(box.AddMotion(AnimateOf(app::Property::kOpacity)).has_value());
  Expect(box.AddMotion(TransitionOf(app::Property::kFill, "100")).has_value());
  Window window;
  Expect(window.model.Root().Adopt(box).has_value());
  Expect(window.model.Counts().motions == 2);
}

// Covers: files-app R37, R42: only a field that is in a window asks it for the
// focus.
void TestOnlyAFieldInAWindowAsksItForTheFocus() {
  NodeState free(Kind::kField, Properties{}, nullptr);
  free.RequestFocus();

  Window window;
  Node list = AddWith(window.model.Root(), Kind::kList, ListOf(3));
  Node field = Add(window.model.Root(), Kind::kField);
  window.Settle();
  list->RequestFocus();
  Expect(!window.model.Dirty());
  field->RequestFocus();
  Expect(window.model.Dirty());
}

// Covers: toolkit-showcase R4: a button moves the focus when a key moves a
// sidebar list's ring onto it.
void TestAButtonInAWindowAsksItForTheFocusToo() {
  NodeState free(Kind::kButton, Properties{}, nullptr);
  free.RequestFocus();

  Window window;
  Node text = Add(window.model.Root(), Kind::kText);
  Node button = Add(window.model.Root(), Kind::kButton);
  window.Settle();
  text->RequestFocus();
  Expect(!window.model.Dirty());
  button->RequestFocus();
  Expect(window.model.Dirty());
}

// Covers: toolkit-showcase R20: a box whose one Tab stop is a button asks for
// the focus on that stop, and a box with none asks for none.
void TestABoxAsksForTheFocusOnItsTabStop() {
  Window window;
  Node bare = Add(window.model.Root(), Kind::kBox);
  const Node button = Add(window.model.Root(), Kind::kButton);
  Properties stopped;
  stopped.focus_stop = button.get();
  Node box = AddWith(window.model.Root(), Kind::kBox, stopped);
  window.Settle();

  bare->RequestFocus();
  Expect(!window.model.Dirty());
  box->RequestFocus();
  Expect(window.model.Dirty());
}

// Covers: files-app R38: a scroll to a row of the list asks its window, and a
// row past the list's end is refused.
void TestAScrollToARowAsksTheWindowAndOneBeyondTheListIsRefused() {
  NodeState free(Kind::kList, ListOf(3), nullptr);
  Expect(free.ScrollTo(2).has_value());
  Expect(Refused(free.ScrollTo(3), Error::kOutOfRange));

  Window window;
  Node list = AddWith(window.model.Root(), Kind::kList, ListOf(3));
  window.Settle();
  Expect(!window.model.Dirty());
  Expect(list->ScrollTo(2).has_value());
  Expect(window.model.Dirty());
  Expect(Refused(list->ScrollTo(3), Error::kOutOfRange));
}

void TestSettingTheFocusSaysWhetherItChanged() {
  NodeState field(Kind::kField, Properties{}, nullptr);

  Expect(field.SetFocused(true));
  Expect(!field.SetFocused(true));
  Expect(field.SetFocused(false));
  Expect(!field.SetFocused(false));
}

// Covers: spreadsheet R16, file tracking R39: a grid holds the input that
// keeps its selection, as large as its record says, and no other node does.
void TestAGridNodeHoldsItsInputAndNoOtherNodeDoes() {
  Properties record;
  record.rows = 3;
  record.columns = 4;
  const NodeState grid(Kind::kGrid, record, nullptr);
  Expect(grid.Input() != nullptr);
  for (int i = 0; i < 5; ++i) {
    (void)grid.Input()->Editor().Key(solibre::display::GridKey::kDown, "",
                                     SIZE_MAX);
  }
  Expect(grid.Input()->Editor().Selected().row == 2);

  const NodeState box(Kind::kBox, Properties{}, nullptr);
  Expect(box.Input() == nullptr);
}

// Covers: spreadsheet R34: what a grid's input did is heard by the node's
// events in order, each with its serial, and the latest serial and cell are
// kept for the app's next `Select`.
void TestAGridsEffectsAreHeardInOrderAndTheLatestSerialIsKept() {
  FakeNodeEvents events;
  Properties record;
  record.rows = 10;
  record.columns = 10;
  NodeState grid(Kind::kGrid, record, &events);
  solibre::display::GridEffects effects;
  effects.events.push_back({.serial = 4,
                            .kind = solibre::display::GridEventKind::kSelected,
                            .cell = {.row = 2, .column = 3},
                            .in_linked_field = false,
                            .after_input = false,
                            .text = {}});
  effects.events.push_back({.serial = 5,
                            .kind = solibre::display::GridEventKind::kStartEdit,
                            .cell = {.row = 2, .column = 3},
                            .in_linked_field = false,
                            .after_input = true,
                            .text = {}});

  grid.HearGrid(effects);

  Expect(events.grid_events.size() == 2);
  Expect(events.grid_events.at(0).kind ==
         solibre::display::GridEventKind::kSelected);
  Expect(events.grid_events.at(1).kind ==
         solibre::display::GridEventKind::kStartEdit);
  Expect(events.grid_events.at(1).after_input);
  Expect(grid.Heard().serial == 5);
  Expect(grid.Heard().selected.row == 2 && grid.Heard().selected.column == 3);
}

solibre::display::GridEffects EffectsOf(
    std::initializer_list<solibre::display::GridEvent> events) {
  solibre::display::GridEffects effects;
  effects.events.assign(events.begin(), events.end());
  return effects;
}

// Covers: spreadsheet R34: the serial is recorded before the app hears of the
// event, and the selection is the cell of the latest event heard.
void TestTheSerialIsRecordedBeforeTheAppHearsAndTheSelectionIsTheLatestCell() {
  using solibre::display::GridEventKind;
  FakeNodeEvents events;
  Properties record;
  record.rows = 10;
  record.columns = 10;
  NodeState grid(Kind::kGrid, record, &events);
  std::uint32_t serial_heard = 0;
  events.during_grid_event = [&] { serial_heard = grid.Heard().serial; };

  grid.HearGrid(EffectsOf({{.serial = 7,
                            .kind = GridEventKind::kSelected,
                            .cell = {.row = 4, .column = 5},
                            .in_linked_field = false,
                            .after_input = false,
                            .text = {}},
                           {.serial = 8,
                            .kind = GridEventKind::kCommitted,
                            .cell = {.row = 8, .column = 9},
                            .in_linked_field = false,
                            .after_input = false,
                            .text = {}}}));

  Expect(serial_heard == 8);
  Expect(grid.Heard().selected == Cell{.row = 8, .column = 9});
}

// Covers: spreadsheet R34: an event outside the grid's size is not heard by
// the app but counts as had, and the last row and column are inside.
void TestAnEventOutsideTheGridsSizeIsDroppedAfterItsSerialIsRecorded() {
  using solibre::display::GridEventKind;
  FakeNodeEvents events;
  Properties record;
  record.rows = 5;
  record.columns = 3;
  NodeState grid(Kind::kGrid, record, &events);

  grid.HearGrid(EffectsOf({{.serial = 1,
                            .kind = GridEventKind::kSelected,
                            .cell = {.row = 4, .column = 2},
                            .in_linked_field = false,
                            .after_input = false,
                            .text = {}},
                           {.serial = 2,
                            .kind = GridEventKind::kSelected,
                            .cell = {.row = 5, .column = 0},
                            .in_linked_field = false,
                            .after_input = false,
                            .text = {}},
                           {.serial = 3,
                            .kind = GridEventKind::kCommitted,
                            .cell = {.row = 0, .column = 3},
                            .in_linked_field = false,
                            .after_input = false,
                            .text = {}},
                           {.serial = 4,
                            .kind = GridEventKind::kPending,
                            .cell = {.row = 9, .column = 9},
                            .in_linked_field = false,
                            .after_input = false,
                            .text = {}}}));

  Expect(events.grid_events.size() == 1);
  Expect(grid.Heard().serial == 4);
  Expect(grid.Heard().selected == Cell{.row = 4, .column = 2});
}

}  // namespace

int main() {
  TestAGridsEffectsAreHeardInOrderAndTheLatestSerialIsKept();
  TestTheSerialIsRecordedBeforeTheAppHearsAndTheSelectionIsTheLatestCell();
  TestAnEventOutsideTheGridsSizeIsDroppedAfterItsSerialIsRecorded();
  TestAGridNodeHoldsItsInputAndNoOtherNodeDoes();
  TestAButtonInAWindowAsksItForTheFocusToo();
  TestABoxAsksForTheFocusOnItsTabStop();
  TestAFieldsTextAndPlaceholderAndALabelAreHeldToTheirLimitsExactly();
  TestTheBytesOfTextANodeHoldsDependOnItsKind();
  TestAChildGoesLastOrBeforeAChildOfTheSameParent();
  TestAListPlacesItsChildrenByRow();
  TestARowIsOnlyAListChildsAndGoesWhenTheChildLeaves();
  TestAListsRowCountStaysAboveTheHighestRowAChildHolds();
  TestAChangeThatBreaksARuleChangesNothing();
  TestReleasingANodeThatIsNotAChildDoesNothing();
  TestASubtreeIsEachNodeBeforeItsChildren();
  TestANodeThatJoinsAWindowTakesItsIdAndLeavesWithItsParent();
  TestAWindowCountsTheTextOfItsNodesAndRefusesMoreThanItsLimit();
  TestAFollowedModelIsKeptAndCounted();
  TestAFlipIsKeptWithItsSerialAndNotSentBack();
  TestAnAmendmentIsAnEditUnlessItIsTheTextThereIsOrBreaksARule();
  TestAMotionOfAPropertyReplacesTheOneItHadAndEachKindStandsApart();
  TestAMotionOfANodeInNoWindowIsKeptForTheWindowItJoins();
  TestOnlyAFieldInAWindowAsksItForTheFocus();
  TestAScrollToARowAsksTheWindowAndOneBeyondTheListIsRefused();
  TestSettingTheFocusSaysWhetherItChanged();
  return check_status();
}
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
