// Covers: controls-state-in-app-part-1 R12
//
// The move a window asks of the focus when a group's selection changes: when
// it is sent, what it says and what leaves it out.
#include <cstddef>
#include <cstdint>
#include <memory>
#include <utility>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../support.h"
#include "core/node_state.h"
#include "core/ports.h"
#include "core/window_model.h"
#include "protocol/app.h"
#include "scene/limits.h"
#include "scene/rules.h"

// jscpd:ignore-start (each file names the symbols it uses)
namespace {

namespace app = solibre::display::protocol::app;
namespace scene = solibre::display::scene;
using scene::Kind;
using solibre::testing::Expect;
using solibre::toolkit::detail::NodeState;
using solibre::toolkit::detail::Outbound;
using solibre::toolkit::detail::PendingChanges;
using solibre::toolkit::detail::Properties;
using solibre::toolkit::detail::WindowModel;
using solibre::toolkit::testing::As;
using solibre::toolkit::testing::FakeWindowEvents;
using solibre::toolkit::testing::Is;
using solibre::toolkit::testing::MakeNode;
using solibre::toolkit::testing::TitledSpec;
using Node = std::unique_ptr<NodeState>;

// A window of one box holding two choices, sent.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
struct GroupWindow {
  PendingChanges pending;
  FakeWindowEvents events;
  WindowModel model{1, TitledSpec(), &events, pending};
  Node group = MakeNode(Kind::kBox);
  Node first = MakeNode(Kind::kChoice);
  Node second = MakeNode(Kind::kChoice);

  // Sends what is pending, as the loop does at the end of a turn.
  std::vector<Outbound> Send() {
    auto out = model.Flush();
    pending.Reset();
    return out;
  }

  GroupWindow() {
    Expect(model.Root().Adopt(*group).has_value());
    Expect(group->Adopt(*first).has_value());
    Expect(group->Adopt(*second).has_value());
    (void)Send();
  }
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

void TestAMoveIsSentAfterTheTurnsOtherMessages() {
  GroupWindow window;
  window.model.MoveFocusWithin(*window.group, *window.second, true);
  Expect(window.model.Dirty());
  window.second->Choose(app::ChoiceState::kOn);

  const auto out = window.Send();

  Expect(out.size() == 2);
  if (out.size() != 2) {
    return;
  }
  Expect(Is<app::SetChoice>(out.at(0)) && Is<app::FocusField>(out.at(1)));
  const auto &move = As<app::FocusField>(out.at(1));
  Expect(move.window == 1 && move.node == window.second->Id());
  Expect(std::cmp_equal(move.within, window.group->Id()));
  Expect(move.reveal);
  Expect(!window.model.Dirty());
}

// The node of each focus move in `out`, in order.
std::vector<std::uint32_t> MovedTo(const std::vector<Outbound> &out) {
  std::vector<std::uint32_t> nodes;
  for (const Outbound &each : out) {
    if (Is<app::FocusField>(each) && As<app::FocusField>(each).within >= 0) {
      nodes.push_back(As<app::FocusField>(each).node);
    }
  }
  return nodes;
}

void TestAnAppsFocusRequestOrClearLeavesTheMoveOut() {
  GroupWindow window;
  const Node field = MakeNode(Kind::kField);
  Expect(window.model.Root().Adopt(*field).has_value());
  (void)window.Send();

  window.model.MoveFocusWithin(*window.group, *window.second, true);
  field->RequestFocus();
  Expect(MovedTo(window.Send()).empty());

  window.model.RequestClearFocus();
  window.model.MoveFocusWithin(*window.group, *window.second, true);
  Expect(MovedTo(window.Send()).empty());
}

void TestAFocusRequestThatCannotBeSentLeavesTheMoveIn() {
  GroupWindow window;
  const Node field = MakeNode(Kind::kField);
  Expect(window.model.Root().Adopt(*field).has_value());
  (void)window.Send();

  window.model.MoveFocusWithin(*window.group, *window.second, true);
  field->RequestFocus();
  Expect(
      field->Edit([](Properties &p) { p.item.enabled = false; }).has_value());
  Expect(MovedTo(window.Send()) ==
         std::vector<std::uint32_t>{window.second->Id()});

  window.model.MoveFocusWithin(*window.group, *window.first, true);
  field->RequestFocus();
  window.model.Root().Release(*field);
  Expect(MovedTo(window.Send()) ==
         std::vector<std::uint32_t>{window.first->Id()});
}

void TestAGroupThatLeftTheWindowSendsNoMove() {
  GroupWindow window;
  window.model.MoveFocusWithin(*window.group, *window.second, true);
  window.model.Root().Release(*window.group);

  Expect(MovedTo(window.Send()).empty());
}

void TestAMoveToAnOptionThatLeftIsNotSent() {
  GroupWindow window;
  window.model.MoveFocusWithin(*window.group, *window.second, true);
  window.group->Release(*window.second);

  Expect(MovedTo(window.Send()).empty());
}

void TestAMoveCountsOnceForItsGroupInTheTurnsMessages() {
  GroupWindow window;
  const std::size_t before = window.pending.Count();
  window.model.MoveFocusWithin(*window.group, *window.first, false);
  window.model.MoveFocusWithin(*window.group, *window.second, true);
  Expect(window.pending.Count() == before + 1);
}

void TestAMoveToAnOptionThatLeftIsNotCounted() {
  GroupWindow window;
  const std::size_t before = window.pending.Count();
  window.model.MoveFocusWithin(*window.group, *window.second, true);
  window.group->Release(*window.second);
  // The option's removal is the one message left.
  Expect(window.pending.Count() == before + 1);
}

void TestAMoveOfAGroupThatLeftIsNotCounted() {
  GroupWindow window;
  const std::size_t before = window.pending.Count();
  window.model.MoveFocusWithin(*window.group, *window.second, true);
  window.model.Root().Release(*window.group);
  // The group's removal is the one message left.
  Expect(window.pending.Count() == before + 1);
}

void TestATurnOutOfRoomStillSendsTheMove() {
  GroupWindow window;
  window.pending.Add(scene::kMaxChanges);
  window.model.MoveFocusWithin(*window.group, *window.second, true);

  Expect(MovedTo(window.Send()) ==
         std::vector<std::uint32_t>{window.second->Id()});
}

}  // namespace
// jscpd:ignore-end

int main() {
  TestATurnOutOfRoomStillSendsTheMove();
  TestAMoveCountsOnceForItsGroupInTheTurnsMessages();
  TestAMoveToAnOptionThatLeftIsNotSent();
  TestAMoveToAnOptionThatLeftIsNotCounted();
  TestAMoveOfAGroupThatLeftIsNotCounted();
  TestAFocusRequestThatCannotBeSentLeavesTheMoveIn();
  TestAGroupThatLeftTheWindowSendsNoMove();
  TestAMoveIsSentAfterTheTurnsOtherMessages();
  TestAnAppsFocusRequestOrClearLeavesTheMoveOut();
  return check_status();
}
