// Covers: toolkit-demo R35, R42, R51
//
// A widget's node and the handlers its widget set: a click runs the click
// handler and a press or a release runs none, an edit gives the handler's
// answer, and a node whose handler is not set does nothing.
#include "core/widget_node.h"

#include <optional>
#include <string>
#include <vector>

#include "../../support/check.h"
#include "../../support/cxx/expect.h"
#include "core/node_state.h"
#include "core/rows.h"
#include "protocol/app.h"
#include "scene/rules.h"

namespace {

namespace app = solibre::display::protocol::app;
using solibre::testing::Expect;
using solibre::toolkit::detail::Properties;
using solibre::toolkit::detail::RowsChange;
using solibre::toolkit::detail::WidgetNode;
using Kind = solibre::display::scene::Kind;

void TestOnlyAClickRunsTheClickHandler() {
  WidgetNode node(Kind::kButton, Properties{});
  int clicks = 0;
  node.OnClicked([&] { ++clicks; });
  node.Region(app::RegionKind::kPressed);
  node.Region(app::RegionKind::kReleased);
  Expect(clicks == 0);
  node.Region(app::RegionKind::kClicked);
  Expect(clicks == 1);
  node.Region(app::RegionKind::kClicked);
  Expect(clicks == 2);
}

void TestANodeWithNoClickHandlerIgnoresEveryRegionEvent() {
  WidgetNode node(Kind::kButton, Properties{});
  node.Region(app::RegionKind::kPressed);
  node.Region(app::RegionKind::kReleased);
  node.Region(app::RegionKind::kClicked);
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
  node.Region(app::RegionKind::kClicked);
  Expect(first == 1);
  Expect(second == 0);
  node.Region(app::RegionKind::kClicked);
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

}  // namespace

int main() {
  TestOnlyAClickRunsTheClickHandler();
  TestANodeWithNoClickHandlerIgnoresEveryRegionEvent();
  TestAHandlerThatSetsItselfAnotherWhileItRunsRunsToItsEnd();
  TestAnEditGivesTheHandlersAnswerOrNothing();
  TestSubmittingRunsTheSubmitHandlerIfThereIsOne();
  TestTheRowsTheWorkerWantsAreGivenToTheRowsHandlerIfThereIsOne();
  return check_status();
}
