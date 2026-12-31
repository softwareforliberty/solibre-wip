// Covers: toolkit-demo R51, R56
//
// The edits a widget makes to its node that take more than one change: the
// child that takes another's place, which is put back when its successor
// cannot join, and the content that fills its parent.
#include "core/edits.h"

#include <array>
#include <memory>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../support.h"
#include "core/node_state.h"
#include "scene/rules.h"
#include "solibre/toolkit/error.h"

namespace {

namespace scene = solibre::display::scene;
using scene::Kind;
using solibre::testing::Expect;
using solibre::toolkit::Error;
using solibre::toolkit::detail::NodeState;
using solibre::toolkit::detail::Properties;
using solibre::toolkit::detail::edit::DividerShape;
using solibre::toolkit::detail::edit::FillParent;
using solibre::toolkit::detail::edit::GrowShare;
using solibre::toolkit::detail::edit::ReplaceChild;
using solibre::toolkit::detail::edit::SetAreaText;
using solibre::toolkit::detail::edit::SetDivider;
using solibre::toolkit::detail::edit::SetFocusStop;
using solibre::toolkit::detail::edit::SetGrowShares;
using solibre::toolkit::detail::edit::SetReportSize;
using solibre::toolkit::testing::FakeTextMemory;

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

// The widths of the divider the tests set, in units.
constexpr int kWidth = 200;
constexpr int kLeast = 160;
constexpr int kMost = 320;

// Covers: toolkit-showcase R9
void TestADividerKeepsItsPaneWidthLimitsAndEnabledState() {
  NodeState row(Kind::kBox, Properties{}, nullptr);
  const auto pane = MakeNode(Kind::kBox);
  const auto divider = MakeNode(Kind::kDivider);
  Expect(row.Adopt(*pane).has_value());
  Expect(row.Adopt(*divider).has_value());

  Expect(SetDivider(*divider, {.pane = pane.get(),
                               .width = kWidth,
                               .least = kLeast,
                               .most = kMost,
                               .enabled = false})
             .has_value());

  const Properties &record = divider->Props();
  Expect(record.divider_pane == pane.get() && record.divider_width == kWidth);
  Expect(record.divider_min == kLeast && record.divider_max == kMost);
  Expect(!record.item.enabled);
}

void TestADividerRefusesAPaneThatIsNotASiblingBoxAndLimitsTheWrongWayRound() {
  NodeState row(Kind::kBox, Properties{}, nullptr);
  const auto pane = MakeNode(Kind::kBox);
  const auto text = MakeNode(Kind::kText);
  const auto apart = MakeNode(Kind::kBox);
  const auto divider = MakeNode(Kind::kDivider);
  Expect(row.Adopt(*pane).has_value());
  Expect(row.Adopt(*text).has_value());
  Expect(row.Adopt(*divider).has_value());

  for (const DividerShape &shape : {DividerShape{.pane = text.get(),
                                                 .width = kWidth,
                                                 .least = kLeast,
                                                 .most = kMost,
                                                 .enabled = true},
                                    DividerShape{.pane = apart.get(),
                                                 .width = kWidth,
                                                 .least = kLeast,
                                                 .most = kMost,
                                                 .enabled = true},
                                    DividerShape{.pane = nullptr,
                                                 .width = kWidth,
                                                 .least = kLeast,
                                                 .most = kMost,
                                                 .enabled = true},
                                    DividerShape{.pane = pane.get(),
                                                 .width = kWidth,
                                                 .least = kMost,
                                                 .most = kLeast,
                                                 .enabled = true}}) {
    const auto refused = SetDivider(*divider, shape);
    Expect(!refused.has_value() && refused.error() == Error::kOutOfRange);
  }
  Expect(divider->Props().divider_pane == nullptr);
}

void TestABoxReportsItsSizeOnlyWhenAskedTo() {
  NodeState box(Kind::kBox, Properties{}, nullptr);
  Expect(!box.Props().report_size);
  Expect(SetReportSize(box, true).has_value());
  Expect(box.Props().report_size);
}

// Covers: canvas-slider R15
void TestAWidgetsShareOfItsRoomGoesPastTheAppsLimit() {
  NodeState box(Kind::kBox, Properties{}, nullptr);
  const std::array<GrowShare, 1> share{{{.node = &box, .grow = 65535}}};
  Expect(SetGrowShares(share).has_value());
  Expect(box.Props().item.grow == 65535);
}

// Covers: toolkit-showcase R4
void TestABoxKeepsTheControlInsideItThatIsItsTabStop() {
  NodeState box(Kind::kBox, Properties{}, nullptr);
  const auto row = MakeNode(Kind::kBox);
  const auto button = MakeNode(Kind::kButton);
  Expect(box.Adopt(*row).has_value());
  Expect(row->Adopt(*button).has_value());
  Expect(box.Props().focus_stop == nullptr);

  Expect(SetFocusStop(box, button.get()).has_value());
  Expect(box.Props().focus_stop == button.get());
  Expect(SetFocusStop(box, nullptr).has_value());
  Expect(box.Props().focus_stop == nullptr);
}

// Covers: toolkit-showcase R4
void TestATabStopOutsideTheBoxIsRefusedAndChangesNothing() {
  NodeState box(Kind::kBox, Properties{}, nullptr);
  const auto inside = MakeNode(Kind::kButton);
  const auto outside = MakeNode(Kind::kButton);
  Expect(box.Adopt(*inside).has_value());
  Expect(SetFocusStop(box, inside.get()).has_value());

  const auto refused = SetFocusStop(box, outside.get());
  Expect(!refused.has_value() && refused.error() == Error::kOutOfRange);
  const auto itself = SetFocusStop(box, &box);
  Expect(!itself.has_value() && itself.error() == Error::kOutOfRange);
  Expect(box.Props().focus_stop == inside.get());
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
  TestAWidgetsShareOfItsRoomGoesPastTheAppsLimit();
  TestTextSetInANodeThatIsNotATextAreaIsOutOfRange();
  TestAChildWithNoPredecessorIsAdopted();
  TestAChildTakesThePlaceOfThePredecessorWhichLeaves();
  TestAPredecessorIsPutBackWhenItsSuccessorCannotJoin();
  TestARefusedChildWithNoPredecessorLeavesTheParentEmpty();
  TestContentThatFillsItsParentGrowsToTakeAllTheRoom();
  TestADividerKeepsItsPaneWidthLimitsAndEnabledState();
  TestADividerRefusesAPaneThatIsNotASiblingBoxAndLimitsTheWrongWayRound();
  TestABoxReportsItsSizeOnlyWhenAskedTo();
  TestABoxKeepsTheControlInsideItThatIsItsTabStop();
  TestATabStopOutsideTheBoxIsRefusedAndChangesNothing();
  return check_status();
}
