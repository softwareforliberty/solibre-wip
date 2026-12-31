// Covers: toolkit-demo R35, R42, R51, toolkit-parts R4
//
// A widget's node and the handlers its widget set: a click runs the click
// handler and a press or a release runs none, an edit gives the handler's
// answer, and a node whose handler is not set does nothing.
#include "core/widget_node.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "core/edits.h"
#include "core/events.h"
#include "core/grid_editor.h"
#include "core/node_state.h"
#include "core/rows.h"
#include "protocol/app.h"
#include "scene/rules.h"
#include "solibre/toolkit/modifiers.h"
#include "solibre/toolkit/types.h"

namespace {

namespace app = solibre::display::protocol::app;
using solibre::testing::Expect;
using solibre::toolkit::Cell;
using solibre::toolkit::Click;
using solibre::toolkit::GridCommit;
using solibre::toolkit::Modifier;
using solibre::toolkit::Modifiers;
namespace edit = solibre::toolkit::detail::edit;
using solibre::display::scene::Kind;
using solibre::toolkit::detail::NodeState;
using solibre::toolkit::detail::PointerInput;
using solibre::toolkit::detail::Properties;
using solibre::toolkit::detail::RowsChange;
using solibre::toolkit::detail::WidgetNode;

void TestOnlyAClickRunsTheClickHandler() {
  WidgetNode node(Kind::kButton, Properties{});
  int clicks = 0;
  node.OnClicked([&] { ++clicks; });
  node.Region(app::RegionKind::kPressed, Click{.count = 0});
  node.Region(app::RegionKind::kReleased, Click{.count = 0});
  Expect(clicks == 0);
  node.Region(app::RegionKind::kClicked, Click{.count = 1});
  Expect(clicks == 1);
  node.Region(app::RegionKind::kClicked, Click{.count = 1});
  Expect(clicks == 2);
}

// Covers: desktop R73
void TestAHandlerThatTakesTheCountIsGivenEachClicksAndNoPressOrRelease() {
  WidgetNode node(Kind::kButton, Properties{});
  std::vector<std::uint32_t> counts;
  node.OnClicked([&counts](Click click) { counts.push_back(click.count); });
  node.Region(app::RegionKind::kPressed, Click{.count = 0});
  node.Region(app::RegionKind::kReleased, Click{.count = 0});
  Expect(counts.empty());
  node.Region(app::RegionKind::kClicked, Click{.count = 1});
  node.Region(app::RegionKind::kClicked, Click{.count = 2});
  Expect(counts == (std::vector<std::uint32_t>{1, 2}));
}

void TestThePlainHandlerRunsOncePerClickWhateverItsCount() {
  WidgetNode node(Kind::kButton, Properties{});
  int clicks = 0;
  node.OnClicked([&] { ++clicks; });
  node.Region(app::RegionKind::kClicked, Click{.count = 1});
  node.Region(app::RegionKind::kClicked, Click{.count = 2});
  Expect(clicks == 2);
}

void TestEitherFormOfHandlerReplacesTheOther() {
  WidgetNode node(Kind::kButton, Properties{});
  int plain = 0;
  int counted = 0;
  node.OnClicked([&] { ++plain; });
  node.OnClicked([&](Click /*click*/) { ++counted; });
  node.Region(app::RegionKind::kClicked, Click{.count = 1});
  Expect(plain == 0 && counted == 1);
  node.OnClicked([&] { ++plain; });
  node.Region(app::RegionKind::kClicked, Click{.count = 1});
  Expect(plain == 1 && counted == 1);
}

// Covers: desktop R73
void TestAnEmptyPlainHandlerClearsTheClickHandler() {
  WidgetNode node(Kind::kButton, Properties{});
  int clicks = 0;
  node.OnClicked([&] { ++clicks; });
  node.OnClicked(std::function<void()>{});
  node.Region(app::RegionKind::kClicked, Click{.count = 1});
  Expect(clicks == 0);
}

void TestANodeWithNoClickHandlerIgnoresEveryRegionEvent() {
  WidgetNode node(Kind::kButton, Properties{});
  node.Region(app::RegionKind::kPressed, Click{.count = 0});
  node.Region(app::RegionKind::kReleased, Click{.count = 0});
  node.Region(app::RegionKind::kClicked, Click{.count = 1});
  Expect(node.State().NodeKind() == Kind::kButton);
}

void TestAHandlerThatSetsItselfAnotherWhileItRunsRunsToItsEnd() {
  WidgetNode node(Kind::kButton, Properties{});
  int first = 0;
  int second = 0;
  node.OnClicked([&] {
    node.OnClicked([&] { ++second; });
    ++first;
  });
  node.Region(app::RegionKind::kClicked, Click{.count = 1});
  Expect(first == 1);
  Expect(second == 0);
  node.Region(app::RegionKind::kClicked, Click{.count = 1});
  Expect(second == 1);
}

void TestAnEditGivesTheHandlersAnswerOrNothing() {
  WidgetNode node(Kind::kField, Properties{});
  Expect(!node.Edited("abc").has_value());
  std::vector<std::string> heard;
  node.OnEdited([&](const std::string &text) -> std::optional<std::string> {
    heard.push_back(text);
    if (text == "no") {
      return std::nullopt;
    }
    return text + "!";
  });
  Expect(node.Edited("abc") == std::optional<std::string>("abc!"));
  Expect(!node.Edited("no").has_value());
  Expect(heard.size() == 2);
  Expect(heard.at(0) == "abc");
  Expect(heard.at(1) == "no");
}

void TestSubmittingRunsTheSubmitHandlerIfThereIsOne() {
  WidgetNode node(Kind::kField, Properties{});
  node.Submitted();
  int submits = 0;
  node.OnSubmitted([&] { ++submits; });
  node.Submitted();
  node.Submitted();
  Expect(submits == 2);
}

void TestTheRowsTheWorkerWantsAreGivenToTheRowsHandlerIfThereIsOne() {
  WidgetNode node(Kind::kList, Properties{});
  RowsChange change;
  change.build = {3, 4};
  change.drop = {1};
  node.RowsWanted(change);
  std::vector<RowsChange> heard;
  node.OnRowsWanted([&](const RowsChange &wanted) { heard.push_back(wanted); });
  node.RowsWanted(change);
  Expect(heard.size() == 1);
  Expect(heard.front().build == change.build);
  Expect(heard.front().drop == change.drop);
}

// Covers: toolkit-parts R4
void TestAClickHandlerIsGivenTheModifiersHeldAsTheClickWasMade() {
  WidgetNode node(Kind::kButton, Properties{});
  std::vector<Click> clicks;
  node.OnClicked([&clicks](Click click) { clicks.push_back(click); });
  const Modifiers shifted = Modifiers::None().With(Modifier::kShift);
  node.Region(app::RegionKind::kClicked,
              Click{.count = 1, .modifiers = shifted});
  node.Region(app::RegionKind::kClicked,
              Click{.count = 2, .modifiers = Modifiers::None()});
  Expect(clicks.size() == 2);
  Expect(clicks.at(0) == (Click{.count = 1, .modifiers = shifted}));
  Expect(clicks.at(1) == (Click{.count = 2, .modifiers = Modifiers::None()}));
}

// Covers: toolkit-polish R55: a widget's focus nodes are its input node and
// the inner nodes added; the node itself is the input node until another is
// set.
void TestTheFocusNodesAreTheInputNodeAndTheInnerNodesAdded() {
  WidgetNode node(Kind::kBox, Properties{});
  WidgetNode track(Kind::kSwitch, Properties{});
  WidgetNode option(Kind::kChoice, Properties{});
  Expect(&node.InputNode() == &node.State());
  Expect(node.FocusNodes() == std::vector<NodeState *>{&node.State()});
  node.SetInputNode(track.State());
  node.AddFocusNode(option.State());
  Expect(&node.InputNode() == &track.State());
  Expect((node.FocusNodes() ==
          std::vector<NodeState *>{&track.State(), &option.State()}));
  node.ClearFocusNodes();
  Expect(node.FocusNodes() == std::vector<NodeState *>{&track.State()});
}

// Covers: basic-widgets R29: the node the app's label names is the widget's
// own until another is set, and setting the input node does not move it.
void TestTheNameNodeIsTheWidgetsOwnUntilAnotherIsSet() {
  WidgetNode node(Kind::kBox, Properties{});
  WidgetNode field(Kind::kField, Properties{});
  node.SetInputNode(field.State());
  Expect(&node.NameNode() == &node.State());
  node.SetNameNode(field.State());
  Expect(&node.NameNode() == &field.State());
}

// Covers: toolkit-polish R55: the setting is on until turned off, covers
// every focus node, and one added after the call takes the setting as it is.
void TestAFocusNodeAddedLaterTakesTheCurrentRingSetting() {
  WidgetNode node(Kind::kBox, Properties{});
  WidgetNode early(Kind::kChoice, Properties{});
  WidgetNode late(Kind::kChoice, Properties{});
  WidgetNode later(Kind::kChoice, Properties{});
  Expect(node.HasFocusRing());
  node.AddFocusNode(early.State());
  Expect(early.State().Props().item.focus_ring);

  Expect(node.SetFocusRing(false).has_value());
  node.AddFocusNode(late.State());
  Expect(!node.HasFocusRing());
  Expect(!node.State().Props().item.focus_ring);
  Expect(!early.State().Props().item.focus_ring);
  Expect(!late.State().Props().item.focus_ring);

  Expect(node.SetFocusRing(true).has_value());
  node.AddFocusNode(later.State());
  Expect(node.HasFocusRing());
  Expect(early.State().Props().item.focus_ring);
  Expect(late.State().Props().item.focus_ring);
  Expect(later.State().Props().item.focus_ring);
}

// Covers: toolkit-polish-2 R16, R17: an edit that fails after two nodes were
// changed puts both back, gives the edit's error, and leaves the setting as
// it was. The failing node holds a record that breaks a rule, which refuses
// every edit of it.
void TestAFailedFocusRingEditPutsBackEveryNodeChanged() {
  WidgetNode node(Kind::kBox, Properties{});
  WidgetNode inner(Kind::kChoice, Properties{});
  Properties broken;
  broken.item.min_width = 100;
  broken.item.max_width = 10;
  WidgetNode refusing(Kind::kChoice, broken);
  node.AddFocusNode(inner.State());
  node.AddFocusNode(refusing.State());
  const auto refused = edit::SetFocusRing(refusing.State(), false);
  Expect(!refused.has_value());

  const auto result = node.SetFocusRing(false);

  Expect(!refused.has_value() && !result.has_value() &&
         result.error() == refused.error());
  Expect(node.HasFocusRing());
  Expect(node.State().Props().item.focus_ring);
  Expect(inner.State().Props().item.focus_ring);
  Expect(refusing.State().Props().item.focus_ring);
}

// Covers: spreadsheet R34: each handler is given the cell its event happened
// on, and the text and flags of the event that has them.
void TestEachGridHandlerIsGivenTheCellItsEventHappenedOn() {
  using solibre::display::GridEvent;
  using solibre::display::GridEventKind;
  using solibre::toolkit::EditPlace;
  using solibre::toolkit::detail::GridHandlers;
  WidgetNode node(Kind::kGrid, Properties{});
  const auto on = std::make_shared<GridHandlers>();
  std::string log;
  const auto name = [](Cell cell) {
    return std::to_string(cell.row) + "," + std::to_string(cell.column);
  };
  on->selected = [&](Cell cell) { log += "sel " + name(cell) + ";"; };
  on->start_edit = [&](Cell cell, EditPlace place) {
    log += "start " + name(cell) +
           (place == EditPlace::kLinkedField ? " linked;" : ";");
  };
  on->pending = [&](Cell cell, const std::string &text) {
    log += "pending " + name(cell) + " " + text + ";";
  };
  on->dropped = [&](Cell cell) { log += "drop " + name(cell) + ";"; };
  on->opened = [&](Cell cell, EditPlace place) {
    log += "open " + name(cell) +
           (place == EditPlace::kLinkedField ? " linked;" : ";");
  };
  on->commit = [&](Cell cell, const GridCommit &commit) {
    log += "commit " + name(cell) + " " + commit.text +
           (commit.after_input ? " after;" : ";");
  };
  on->cancel = [&](Cell cell) { log += "cancel " + name(cell) + ";"; };
  on->clear = [&](Cell cell) { log += "clear " + name(cell) + ";"; };
  node.SetGridHandlers(on);

  const auto event = [](GridEventKind kind, std::string text,
                        bool in_linked_field, bool after_input) {
    return GridEvent{.serial = 1,
                     .kind = kind,
                     .cell = {.row = 1, .column = 2},
                     .in_linked_field = in_linked_field,
                     .after_input = after_input,
                     .text = std::move(text)};
  };
  node.GridEvent(event(GridEventKind::kSelected, "", false, false));
  node.GridEvent(event(GridEventKind::kStartEdit, "", true, false));
  node.GridEvent(event(GridEventKind::kPending, "ab", false, false));
  node.GridEvent(event(GridEventKind::kDropped, "", false, false));
  node.GridEvent(event(GridEventKind::kOpened, "", true, false));
  node.GridEvent(event(GridEventKind::kCommitted, "z", false, true));
  node.GridEvent(event(GridEventKind::kCancelled, "", false, false));
  node.GridEvent(event(GridEventKind::kCleared, "", false, false));

  Expect(log ==
         "sel 1,2;start 1,2 linked;pending 1,2 ab;drop 1,2;open 1,2 linked;"
         "commit 1,2 z after;cancel 1,2;clear 1,2;");
}

// Covers: canvas-slider R5: a press is heard with its place and the box's
// size in logical units, with its button, modifiers and time.
void TestAPressIsHeardInLogicalUnits() {
  WidgetNode node(Kind::kBox, Properties{});
  std::vector<PointerInput> heard;
  node.OnPointer(
      [&heard](const PointerInput &input) { heard.push_back(input); });
  node.Pointer(app::BoxPointer{.window = 1,
                               .node = 2,
                               .kind = app::BoxPointerKind::kPress,
                               .button = app::BoxButton::kRight,
                               .x = 384,
                               .y = -128,
                               .width = 2560,
                               .height = 640,
                               .modifiers = 1,
                               .time = 9});

  Expect(heard.size() == 1);
  if (heard.size() == 1) {
    const PointerInput &input = heard.front();
    Expect(input.kind == app::BoxPointerKind::kPress);
    Expect(input.button == app::BoxButton::kRight);
    Expect(input.x == 1.5);
    Expect(input.y == -0.5);
    Expect(input.width == 10.0);
    Expect(input.height == 2.5);
    Expect(input.modifiers == Modifiers::FromBits(1));
    Expect(input.time == 9);
  }
}

// Covers: canvas-slider R9: a press holds its box by a reference that is empty
// once the box's node is destroyed.
void TestANodesWeakReferenceEndsWithTheNode() {
  auto node = std::make_unique<WidgetNode>(Kind::kBox, Properties{});
  const auto reference = node->Weak();
  Expect(reference.lock().get() == node.get());
  node.reset();
  Expect(reference.expired());
}

// Covers: canvas-slider R16: the box's key handler says whether it takes a
// key, and a node without one takes none.
void TestABoxKeyGoesToItsHandlerWhichSaysWhetherItTakesIt() {
  WidgetNode node(Kind::kBox, Properties{});
  const auto key = [](std::uint32_t keysym) {
    return solibre::toolkit::Key{.keysym = keysym,
                                 .text = "",
                                 .pressed = true,
                                 .repeat = false,
                                 .modifiers = Modifiers::None()};
  };
  Expect(!node.BoxKey(key(65)));
  std::vector<std::uint32_t> heard;
  node.OnBoxKey([&heard](const solibre::toolkit::Key &key) {
    heard.push_back(key.keysym);
    return key.keysym == 65;
  });

  Expect(node.BoxKey(key(65)));
  Expect(!node.BoxKey(key(66)));
  Expect((heard == std::vector<std::uint32_t>{65, 66}));
}

}  // namespace

int main() {
  TestABoxKeyGoesToItsHandlerWhichSaysWhetherItTakesIt();
  TestEachGridHandlerIsGivenTheCellItsEventHappenedOn();
  TestTheFocusNodesAreTheInputNodeAndTheInnerNodesAdded();
  TestTheNameNodeIsTheWidgetsOwnUntilAnotherIsSet();
  TestAFocusNodeAddedLaterTakesTheCurrentRingSetting();
  TestAFailedFocusRingEditPutsBackEveryNodeChanged();
  TestAClickHandlerIsGivenTheModifiersHeldAsTheClickWasMade();
  TestOnlyAClickRunsTheClickHandler();
  TestAHandlerThatTakesTheCountIsGivenEachClicksAndNoPressOrRelease();
  TestThePlainHandlerRunsOncePerClickWhateverItsCount();
  TestEitherFormOfHandlerReplacesTheOther();
  TestAnEmptyPlainHandlerClearsTheClickHandler();
  TestANodeWithNoClickHandlerIgnoresEveryRegionEvent();
  TestAHandlerThatSetsItselfAnotherWhileItRunsRunsToItsEnd();
  TestAnEditGivesTheHandlersAnswerOrNothing();
  TestSubmittingRunsTheSubmitHandlerIfThereIsOne();
  TestTheRowsTheWorkerWantsAreGivenToTheRowsHandlerIfThereIsOne();
  TestAPressIsHeardInLogicalUnits();
  TestANodesWeakReferenceEndsWithTheNode();
  return check_status();
}
