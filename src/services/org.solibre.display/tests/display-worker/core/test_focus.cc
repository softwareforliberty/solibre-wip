// Covers: toolkit-demo R22, R23; files-app R42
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

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestOnlyAnEnabledButtonOrFieldIsFocusable();
  TestNextGoesToTheNextFocusableInTreeOrderAndWraps();
  TestPreviousGoesToThePreviousFocusableAndWraps();
  TestFromNoFocusTabGoesToTheFirstAndShiftTabToTheLast();
  TestAFocusThatIsGoneCountsAsNoFocusAndADisabledOneKeepsItsPlace();
  TestAFrameWithNothingFocusableGivesNothing();
  TestTheOnlyFocusableStaysTheFocusWhenTabbed();
  TestTheFirstFieldSkipsButtonsAndDisabledFields();
  TestTheFirstFieldPassesOverAFieldThatStaysOutOfFirstFocus();
  TestAControlIsStillFocusableWhileItIsThereAndEnabled();
  return check_status();
}
