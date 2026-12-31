// Covers: canvas-slider R5, R9
//
// Each window's one press on a box: which of the worker's messages reach the
// box's events.
#include "core/box_presses.h"

#include <cstdint>
#include <memory>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "../support.h"
#include "core/edits.h"
#include "core/node_state.h"
#include "protocol/app.h"
#include "scene/rules.h"

// The numbers are ids, places and sizes of one test each.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
namespace {

namespace app = solibre::display::protocol::app;
namespace edit = solibre::toolkit::detail::edit;
using solibre::display::scene::Kind;
using solibre::testing::Expect;
using solibre::toolkit::detail::BoxPresses;
using solibre::toolkit::detail::NodeState;
using solibre::toolkit::testing::FakeNodeEvents;
using solibre::toolkit::testing::MakeNode;

// A box with events, and what the worker says of its presses.
struct Box {
  FakeNodeEvents events;
  std::unique_ptr<NodeState> node = MakeNode(Kind::kBox, &events);
  BoxPresses presses;

  // Gives the presses a `kind` of window 1's `node_id`, at `x`.
  void Send(app::BoxPointerKind kind, std::int32_t x = 0) {
    presses.Handle(
        node.get(),
        app::BoxPointer{.window = 1, .node = node->Id(), .kind = kind, .x = x});
  }
};

void TestAPressReachesTheBoxsEvents() {
  Box box;
  box.Send(app::BoxPointerKind::kPress, 256);
  Expect(box.events.pointers.size() == 1);
  Expect(box.events.pointers.empty() || box.events.pointers.at(0).x == 256);
}

void TestADragAndAReleaseReachThePressedBoxAndEndThePress() {
  Box box;
  box.Send(app::BoxPointerKind::kPress);
  box.Send(app::BoxPointerKind::kDrag, 512);
  box.Send(app::BoxPointerKind::kRelease, 768);
  Expect(box.events.pointers.size() == 3);
  box.Send(app::BoxPointerKind::kDrag);
  box.Send(app::BoxPointerKind::kRelease);
  box.Send(app::BoxPointerKind::kCancel);
  Expect(box.events.pointers.size() == 3);
}

void TestAnEventWithNoPressIsDropped() {
  Box box;
  box.Send(app::BoxPointerKind::kDrag);
  box.Send(app::BoxPointerKind::kRelease);
  box.Send(app::BoxPointerKind::kCancel);
  Expect(box.events.pointers.empty());
}

void TestACancelEndsThePress() {
  Box box;
  box.Send(app::BoxPointerKind::kPress);
  box.Send(app::BoxPointerKind::kCancel);
  box.Send(app::BoxPointerKind::kDrag);
  Expect(box.events.pointers.size() == 2);
}

void TestAPressOnABoxThatIsDisabledOrHiddenIsDropped() {
  Box disabled;
  Expect(edit::SetEnabled(*disabled.node, false).has_value());
  disabled.Send(app::BoxPointerKind::kPress);
  Expect(disabled.events.pointers.empty());
  Box hidden;
  Expect(edit::SetHidden(*hidden.node, true).has_value());
  hidden.Send(app::BoxPointerKind::kPress);
  Expect(hidden.events.pointers.empty());
}

void TestADragOnABoxSinceDisabledIsDropped() {
  Box box;
  box.Send(app::BoxPointerKind::kPress);
  Expect(edit::SetEnabled(*box.node, false).has_value());
  box.Send(app::BoxPointerKind::kDrag);
  box.Send(app::BoxPointerKind::kRelease);
  Expect(box.events.pointers.size() == 1);
}

// A box since removed is found no more by its id.
void TestAnEventForABoxThatIsGoneIsDropped() {
  Box box;
  box.Send(app::BoxPointerKind::kPress);
  box.presses.Handle(
      nullptr,
      app::BoxPointer{.window = 1, .kind = app::BoxPointerKind::kRelease});
  Expect(box.events.pointers.size() == 1);
}

void TestADragForNewEventsUnderThePressedIdIsDropped() {
  Box box;
  box.Send(app::BoxPointerKind::kPress);
  box.events.life = std::make_shared<int>();
  box.Send(app::BoxPointerKind::kDrag);
  Expect(box.events.pointers.size() == 1);
}

}  // namespace
// NOLINTEND(misc-non-private-member-variables-in-classes)
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestAPressReachesTheBoxsEvents();
  TestADragAndAReleaseReachThePressedBoxAndEndThePress();
  TestAnEventWithNoPressIsDropped();
  TestACancelEndsThePress();
  TestAPressOnABoxThatIsDisabledOrHiddenIsDropped();
  TestADragOnABoxSinceDisabledIsDropped();
  TestAnEventForABoxThatIsGoneIsDropped();
  TestADragForNewEventsUnderThePressedIdIsDropped();
  return check_status();
}
