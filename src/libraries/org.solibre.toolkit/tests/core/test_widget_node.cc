// Covers: toolkit-demo R35, R42, R51, toolkit-parts R4
//
// A widget's node and the handlers its widget set: a click runs the click
// handler and a press or a release runs none, an edit gives the handler's
// answer, and a node whose handler is not set does nothing.
#include "core/widget_node.h"

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "core/edits.h"
#include "core/node_state.h"
#include "core/rows.h"
#include "protocol/app.h"
#include "scene/rules.h"
#include "solibre/toolkit/modifiers.h"
#include "solibre/toolkit/types.h"

namespace {

namespace app = solibre::display::protocol::app;
using solibre::testing::Expect;
using solibre::toolkit::Click;
using solibre::toolkit::Modifier;
using solibre::toolkit::Modifiers;
namespace edit = solibre::toolkit::detail::edit;
using solibre::toolkit::detail::NodeState;
using solibre::toolkit::detail::Properties;
using solibre::toolkit::detail::RowsChange;
using solibre::toolkit::detail::WidgetNode;
using Kind = solibre::display::scene::Kind;

void TestOnlyAClickRunsTheClickHandler() {
  WidgetNode node(Kind::kButton, Properties{});
  int clicks = 0;
  node.OnClicked([&] { ++clicks; });
  node.Region(app::RegionKind::kPressed, Click{0});
  node.Region(app::RegionKind::kReleased, Click{0});
  Expect(clicks == 0);
  node.Region(app::RegionKind::kClicked, Click{1});
  Expect(clicks == 1);
  node.Region(app::RegionKind::kClicked, Click{1});
  Expect(clicks == 2);
}

// Covers: desktop R73
void TestAHandlerThatTakesTheCountIsGivenEachClicksAndNoPressOrRelease() {
  WidgetNode node(Kind::kButton, Properties{});
  std::vector<std::uint32_t> counts;
  node.OnClicked([&counts](Click click) { counts.push_back(click.count); });
  node.Region(app::RegionKind::kPressed, Click{0});
  node.Region(app::RegionKind::kReleased, Click{0});
  Expect(counts.empty());
  node.Region(app::RegionKind::kClicked, Click{1});
  node.Region(app::RegionKind::kClicked, Click{2});
  Expect(counts == (std::vector<std::uint32_t>{1, 2}));
}

void TestThePlainHandlerRunsOncePerClickWhateverItsCount() {
  WidgetNode node(Kind::kButton, Properties{});
  int clicks = 0;
  node.OnClicked([&] { ++clicks; });
  node.Region(app::RegionKind::kClicked, Click{1});
  node.Region(app::RegionKind::kClicked, Click{2});
  Expect(clicks == 2);
}

void TestEitherFormOfHandlerReplacesTheOther() {
  WidgetNode node(Kind::kButton, Properties{});
  int plain = 0;
  int counted = 0;
  node.OnClicked([&] { ++plain; });
  node.OnClicked([&](Click /*click*/) { ++counted; });
  node.Region(app::RegionKind::kClicked, Click{1});
  Expect(plain == 0 && counted == 1);
  node.OnClicked([&] { ++plain; });
  node.Region(app::RegionKind::kClicked, Click{1});
  Expect(plain == 1 && counted == 1);
}

// Covers: desktop R73
void TestAnEmptyPlainHandlerClearsTheClickHandler() {
  WidgetNode node(Kind::kButton, Properties{});
  int clicks = 0;
  node.OnClicked([&] { ++clicks; });
  node.OnClicked(std::function<void()>{});
  node.Region(app::RegionKind::kClicked, Click{1});
  Expect(clicks == 0);
}

void TestANodeWithNoClickHandlerIgnoresEveryRegionEvent() {
  WidgetNode node(Kind::kButton, Properties{});
  node.Region(app::RegionKind::kPressed, Click{0});
  node.Region(app::RegionKind::kReleased, Click{0});
  node.Region(app::RegionKind::kClicked, Click{1});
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
  node.Region(app::RegionKind::kClicked, Click{1});
  Expect(first == 1);
  Expect(second == 0);
  node.Region(app::RegionKind::kClicked, Click{1});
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
  node.Region(app::RegionKind::kClicked, Click{1, shifted});
  node.Region(app::RegionKind::kClicked, Click{2, Modifiers::None()});
  Expect(clicks.size() == 2);
  Expect(clicks.at(0) == (Click{1, shifted}));
  Expect(clicks.at(1) == (Click{2, Modifiers::None()}));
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

  Expect(!result.has_value());
  Expect(!refused.has_value() && !result.has_value() &&
         result.error() == refused.error());
  Expect(node.HasFocusRing());
  Expect(node.State().Props().item.focus_ring);
  Expect(inner.State().Props().item.focus_ring);
  Expect(refusing.State().Props().item.focus_ring);
}

}  // namespace

int main() {
  TestTheFocusNodesAreTheInputNodeAndTheInnerNodesAdded();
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
  return check_status();
}
