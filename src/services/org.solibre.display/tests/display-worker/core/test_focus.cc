// Covers: toolkit-demo R22, R23; spreadsheet R21, R34; files-app R42
//
// Which control takes the focus: an enabled button or field, in tree order,
// Tab to the next and Shift+Tab to the previous, each wrapping round, from no
// focus (or a control that is gone) to the first or the last, and the first
// field.
#include "core/focus.h"

#include <optional>

#include "../../../../../../tests/support/check.h"
#include "../../../../../../tests/support/cxx/expect.h"
#include "core/frame.h"
#include "core/scene_tree.h"
#include "protocol/app.h"

// The numbers are the cases' node ids.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::FirstField;
using solibre::display::Focusable;
using solibre::display::NextFocusable;
using solibre::display::NodeId;
using solibre::display::PreviousFocusable;
using solibre::display::ResolvedFrame;
using solibre::display::ResolvedNode;
using solibre::display::StillFocusable;
using solibre::display::protocol::app::NodeKind;
using solibre::testing::Expect;

ResolvedNode Node(NodeId id, NodeKind kind, bool enabled = true) {
  ResolvedNode node;
  node.id = id;
  node.kind = kind;
  node.enabled = enabled;
  return node;
}

// Node 0 the window, region 1, button 2, a disabled field 3, field 4, a box 5,
// a disabled button 6 and button 7.
ResolvedFrame Frame() {
  ResolvedFrame frame;
  frame.nodes = {
      Node(0, NodeKind::kBox),           Node(1, NodeKind::kRegion),
      Node(2, NodeKind::kButton),        Node(3, NodeKind::kField, false),
      Node(4, NodeKind::kField),         Node(5, NodeKind::kBox),
      Node(6, NodeKind::kButton, false), Node(7, NodeKind::kButton)};
  return frame;
}

void TestOnlyAnEnabledButtonOrFieldIsFocusable() {
  const ResolvedFrame frame = Frame();
  Expect(!Focusable(frame.nodes.at(0)));
  Expect(!Focusable(frame.nodes.at(1)));
  Expect(Focusable(frame.nodes.at(2)));
  Expect(!Focusable(frame.nodes.at(3)));
  Expect(Focusable(frame.nodes.at(4)));
  Expect(!Focusable(frame.nodes.at(6)));
}

// Covers: toolkit-showcase R22
void TestAnEnabledChoiceIsFocusableAndADisabledOneIsNot() {
  ResolvedFrame frame;
  frame.nodes = {Node(0, NodeKind::kBox), Node(1, NodeKind::kChoice),
                 Node(2, NodeKind::kChoice, false)};
  Expect(Focusable(frame.nodes.at(1)));
  Expect(!Focusable(frame.nodes.at(2)));
  Expect(NextFocusable(frame, std::nullopt) == 1);
}

// Covers: canvas-slider R17
void TestAnEnabledFocusableBoxTakesTheFocusAndADisabledOneDoesNot() {
  ResolvedFrame frame = Frame();
  frame.nodes.at(5).focusable = true;
  Expect(Focusable(frame.nodes.at(5)));
  Expect(NextFocusable(frame, 4) == 5);
  frame.nodes.at(5).enabled = false;
  Expect(!Focusable(frame.nodes.at(5)));
}

// Covers: toolkit-showcase R4
void TestAControlInABoxWithAFocusStopIsFocusableOnlyAsTheStop() {
  ResolvedFrame frame = Frame();
  frame.nodes.at(2).tab_stop = 7;
  frame.nodes.at(4).tab_stop = 7;
  frame.nodes.at(7).tab_stop = 7;
  Expect(!Focusable(frame.nodes.at(2)));
  Expect(!Focusable(frame.nodes.at(4)));
  Expect(Focusable(frame.nodes.at(7)));
  Expect(NextFocusable(frame, std::nullopt) == 7);
  // Focus inside the box follows the stop: Tab from a control in it goes on
  // to the next stop, and a press has put the focus there.
  Expect(NextFocusable(frame, 2) == 7);
  Expect(PreviousFocusable(frame, 7) == 7);
}

void TestNextGoesToTheNextFocusableInTreeOrderAndWraps() {
  const ResolvedFrame frame = Frame();
  Expect(NextFocusable(frame, 2) == 4);
  Expect(NextFocusable(frame, 4) == 7);
  Expect(NextFocusable(frame, 7) == 2);
}

void TestPreviousGoesToThePreviousFocusableAndWraps() {
  const ResolvedFrame frame = Frame();
  Expect(PreviousFocusable(frame, 7) == 4);
  Expect(PreviousFocusable(frame, 4) == 2);
  Expect(PreviousFocusable(frame, 2) == 7);
}

void TestFromNoFocusTabGoesToTheFirstAndShiftTabToTheLast() {
  const ResolvedFrame frame = Frame();
  Expect(NextFocusable(frame, std::nullopt) == 2);
  Expect(PreviousFocusable(frame, std::nullopt) == 7);
}

void TestAFocusThatIsGoneCountsAsNoFocusAndADisabledOneKeepsItsPlace() {
  const ResolvedFrame frame = Frame();
  Expect(NextFocusable(frame, 99) == 2);
  Expect(PreviousFocusable(frame, 6) == 4);
  Expect(NextFocusable(frame, 6) == 7);
}

void TestAFrameWithNothingFocusableGivesNothing() {
  ResolvedFrame frame;
  frame.nodes = {Node(0, NodeKind::kBox), Node(1, NodeKind::kButton, false)};
  Expect(!NextFocusable(frame, std::nullopt).has_value());
  Expect(!PreviousFocusable(frame, 1).has_value());
  Expect(!FirstField(frame).has_value());
}

void TestTheOnlyFocusableStaysTheFocusWhenTabbed() {
  ResolvedFrame frame;
  frame.nodes = {Node(0, NodeKind::kBox), Node(3, NodeKind::kButton)};
  Expect(NextFocusable(frame, 3) == 3);
  Expect(PreviousFocusable(frame, 3) == 3);
}

void TestTheFirstFieldSkipsButtonsAndDisabledFields() {
  Expect(FirstField(Frame()) == 4);
}

void TestTheFirstFieldPassesOverAFieldThatStaysOutOfFirstFocus() {
  ResolvedFrame frame = Frame();
  frame.nodes.at(4).first_focus = false;
  frame.nodes.push_back(Node(8, NodeKind::kField));
  Expect(FirstField(frame) == 8);
  frame.nodes.at(8).first_focus = false;
  Expect(!FirstField(frame).has_value());
  // Tab and a press still reach it.
  Expect(Focusable(frame.nodes.at(4)));
  Expect(NextFocusable(frame, 2) == 4);
  Expect(StillFocusable(frame, 4));
}

void TestAControlIsStillFocusableWhileItIsThereAndEnabled() {
  const ResolvedFrame frame = Frame();
  Expect(StillFocusable(frame, 4));
  Expect(!StillFocusable(frame, 3));
  Expect(!StillFocusable(frame, 99));
  Expect(!StillFocusable(frame, 5));
}

// Covers: spreadsheet R34: an enabled grid takes the focus and the first
// focus, before a field that comes ahead of it.
void TestAnEnabledGridTakesTheFocusAndTheFirstFocus() {
  ResolvedFrame frame;
  frame.nodes = {Node(0, NodeKind::kBox), Node(1, NodeKind::kField),
                 Node(2, NodeKind::kGrid), Node(3, NodeKind::kGrid, false)};
  Expect(Focusable(frame.nodes.at(2)));
  Expect(!Focusable(frame.nodes.at(3)));
  Expect(FirstField(frame) == 2);
  Expect(NextFocusable(frame, 1) == 2);
  Expect(StillFocusable(frame, 2));
  frame.nodes.at(2).enabled = false;
  Expect(FirstField(frame) == 1);
}

// Covers: spreadsheet R21, Tree rules: the hidden edit field takes no
// traversal focus and is no first field, though a focus on it stays while the
// frame that shows it open is awaited.
void TestAGridsHiddenCellEditorTakesNoTraversalFocus() {
  ResolvedFrame frame;
  frame.nodes = {Node(0, NodeKind::kBox), Node(1, NodeKind::kField),
                 Node(2, NodeKind::kGrid), Node(3, NodeKind::kField)};
  frame.nodes.at(1).hidden = true;
  Expect(!Focusable(frame.nodes.at(1)));
  Expect(FirstField(frame) == 2);
  Expect(NextFocusable(frame, 2) == 3);
  Expect(PreviousFocusable(frame, 3) == 2);
  Expect(PreviousFocusable(frame, 2) == 3);
  Expect(StillFocusable(frame, 1));
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestOnlyAnEnabledButtonOrFieldIsFocusable();
  TestAnEnabledChoiceIsFocusableAndADisabledOneIsNot();
  TestAControlInABoxWithAFocusStopIsFocusableOnlyAsTheStop();
  TestAnEnabledFocusableBoxTakesTheFocusAndADisabledOneDoesNot();
  TestNextGoesToTheNextFocusableInTreeOrderAndWraps();
  TestPreviousGoesToThePreviousFocusableAndWraps();
  TestFromNoFocusTabGoesToTheFirstAndShiftTabToTheLast();
  TestAFocusThatIsGoneCountsAsNoFocusAndADisabledOneKeepsItsPlace();
  TestAFrameWithNothingFocusableGivesNothing();
  TestTheOnlyFocusableStaysTheFocusWhenTabbed();
  TestTheFirstFieldSkipsButtonsAndDisabledFields();
  TestTheFirstFieldPassesOverAFieldThatStaysOutOfFirstFocus();
  TestAControlIsStillFocusableWhileItIsThereAndEnabled();
  TestAnEnabledGridTakesTheFocusAndTheFirstFocus();
  TestAGridsHiddenCellEditorTakesNoTraversalFocus();
  return check_status();
}
