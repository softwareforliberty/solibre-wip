// Covers: toolkit-demo R51, R56
//
// The edits a widget makes to its node that take more than one change: the
// child that takes another's place, which is put back when its successor
// cannot join, and the content that fills its parent.
#include "core/edits.h"

#include <memory>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../support.h"
#include "core/node_state.h"
#include "scene/rules.h"
#include "solibre/toolkit/error.h"

namespace {

namespace scene = solibre::display::scene;
using solibre::testing::Expect;
using solibre::toolkit::Error;
using solibre::toolkit::detail::NodeState;
using solibre::toolkit::detail::Properties;
using solibre::toolkit::detail::edit::FillParent;
using solibre::toolkit::detail::edit::ReplaceChild;
using solibre::toolkit::detail::edit::SetAreaText;
using solibre::toolkit::testing::FakeTextMemory;
using Kind = scene::Kind;

std::unique_ptr<NodeState> MakeNode(Kind kind) {
  return std::make_unique<NodeState>(kind, Properties{}, nullptr);
}

void TestAChildWithNoPredecessorIsAdopted() {
  NodeState parent(Kind::kBox, Properties{}, nullptr);
  const auto next = MakeNode(Kind::kBox);
  Expect(ReplaceChild(parent, nullptr, *next).has_value());
  Expect(parent.Children().size() == 1);
  Expect(parent.Children().front() == next.get());
}

void TestAChildTakesThePlaceOfThePredecessorWhichLeaves() {
  NodeState parent(Kind::kBox, Properties{}, nullptr);
  const auto old_child = MakeNode(Kind::kBox);
  Expect(parent.Adopt(*old_child).has_value());
  const auto next = MakeNode(Kind::kText);
  Expect(ReplaceChild(parent, old_child.get(), *next).has_value());
  Expect(parent.Children().size() == 1);
  Expect(parent.Children().front() == next.get());
  Expect(old_child->Parent() == nullptr);
}

void TestAPredecessorIsPutBackWhenItsSuccessorCannotJoin() {
  // A button holds no control, so the field is refused.
  NodeState parent(Kind::kButton, Properties{}, nullptr);
  const auto old_child = MakeNode(Kind::kBox);
  Expect(parent.Adopt(*old_child).has_value());
  const auto next = MakeNode(Kind::kField);
  const auto result = ReplaceChild(parent, old_child.get(), *next);
  Expect(!result.has_value());
  Expect(result.error() == Error::kControlUnderButton);
  Expect(parent.Children().size() == 1);
  Expect(parent.Children().front() == old_child.get());
  Expect(old_child->Parent() == &parent);
  Expect(next->Parent() == nullptr);
}

void TestARefusedChildWithNoPredecessorLeavesTheParentEmpty() {
  NodeState parent(Kind::kButton, Properties{}, nullptr);
  const auto next = MakeNode(Kind::kField);
  Expect(!ReplaceChild(parent, nullptr, *next).has_value());
  Expect(parent.Children().empty());
}

void TestContentThatFillsItsParentGrowsToTakeAllTheRoom() {
  NodeState content(Kind::kBox, Properties{}, nullptr);
  Expect(content.Props().item.grow == 0);
  Expect(FillParent(content).has_value());
  Expect(content.Props().item.grow == 1);
}

// Covers: text-editor R12
void TestTextSetInANodeThatIsNotATextAreaIsOutOfRange() {
  NodeState box(Kind::kBox, Properties{}, nullptr);
  FakeTextMemory memory;
  const auto body = SetAreaText(box, "text", memory);
  Expect(!body.has_value());
  Expect(body.error() == Error::kOutOfRange);
}

}  // namespace

int main() {
  TestTextSetInANodeThatIsNotATextAreaIsOutOfRange();
  TestAChildWithNoPredecessorIsAdopted();
  TestAChildTakesThePlaceOfThePredecessorWhichLeaves();
  TestAPredecessorIsPutBackWhenItsSuccessorCannotJoin();
  TestARefusedChildWithNoPredecessorLeavesTheParentEmpty();
  TestContentThatFillsItsParentGrowsToTakeAllTheRoom();
  return check_status();
}
