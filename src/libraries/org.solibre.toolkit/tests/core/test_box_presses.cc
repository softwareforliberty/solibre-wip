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
  // Gives the presses a `kind` of window 1's `node_id`, at `x`.
  void Send(app::BoxPointerKind kind, std::int32_t x = 0) {
    presses.Handle(
        node.get(),
        app::BoxPointer{.window = 1, .node = node->Id(), .kind = kind, .x = x});
  }
  // Presses the box, as window 1's and as window 2's.
  void PressInTwoWindows() {
    Send(app::BoxPointerKind::kPress);
    presses.Handle(
        node.get(),
        app::BoxPointer{.window = 2, .kind = app::BoxPointerKind::kPress});
  }

  FakeNodeEvents events;
  std::unique_ptr<NodeState> node = MakeNode(Kind::kBox, &events);
  BoxPresses presses;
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

// The box the toolkit finds: `box`'s, whatever it is asked for.
BoxPresses::Find Finds(const Box &box) {
  return [&box](std::uint32_t, std::uint32_t) -> const NodeState * {
    return box.node.get();
  };
}

// The worker has ended a press whose release or cancel a disabled box can't
// hear, so the press ends even if the box is enabled again in the same turn.
void TestAnEndThatADisabledBoxCannotHearEndsThePressWithACancel() {
  for (const app::BoxPointerKind end :
       {app::BoxPointerKind::kRelease, app::BoxPointerKind::kCancel}) {
    Box box;
    box.Send(app::BoxPointerKind::kPress, 256);
    Expect(edit::SetEnabled(*box.node, false).has_value());
    box.Send(end, 512);
    Expect(edit::SetEnabled(*box.node, true).has_value());
    box.presses.EndLost(Finds(box));

    Expect(box.events.pointers.size() == 2);
    if (box.events.pointers.size() == 2) {
      Expect(box.events.pointers.back().kind == app::BoxPointerKind::kCancel);
      Expect(box.events.pointers.back().x == 256);
    }
  }
}

// Covers: canvas-slider R9, R18
void TestAPressWhoseBoxLeftEndsOnceWithACancelAtItsLastPlace() {
  Box box;
  box.Send(app::BoxPointerKind::kPress, 256);
  box.Send(app::BoxPointerKind::kDrag, 512);
  box.presses.Lose(1, box.node->Id());
  Expect(box.events.pointers.size() == 2);
  box.presses.EndLost(Finds(box));
  box.presses.EndLost(Finds(box));

  Expect(box.events.pointers.size() == 3);
  if (box.events.pointers.size() == 3) {
    Expect(box.events.pointers.back().kind == app::BoxPointerKind::kCancel);
    Expect(box.events.pointers.back().x == 512);
  }
}

void TestAPressOnABoxStillThereIsNotEnded() {
  Box box;
  box.Send(app::BoxPointerKind::kPress);
  box.presses.Lose(1, box.node->Id() + 1);
  box.presses.Lose(2, box.node->Id());
  box.presses.EndLost(Finds(box));
  Expect(box.events.pointers.size() == 1);
}

void TestADragOrAReleaseOfALostPressIsDropped() {
  Box box;
  box.Send(app::BoxPointerKind::kPress);
  box.presses.Lose(1, box.node->Id());
  box.Send(app::BoxPointerKind::kDrag);
  box.Send(app::BoxPointerKind::kRelease);
  Expect(box.events.pointers.size() == 1);
}

void TestAPressOnABoxSinceDisabledHiddenOrGoneEnds() {
  Box disabled;
  disabled.Send(app::BoxPointerKind::kPress);
  Expect(edit::SetEnabled(*disabled.node, false).has_value());
  disabled.presses.EndLost(Finds(disabled));
  Expect(disabled.events.pointers.size() == 2);
  Box hidden;
  hidden.Send(app::BoxPointerKind::kPress);
  Expect(edit::SetHidden(*hidden.node, true).has_value());
  hidden.presses.EndLost(Finds(hidden));
  Expect(hidden.events.pointers.size() == 2);
  Box gone;
  gone.Send(app::BoxPointerKind::kPress);
  gone.presses.EndLost([](std::uint32_t, std::uint32_t) -> const NodeState * {
    return nullptr;
  });
  Expect(gone.events.pointers.size() == 2);
}

void TestADestroyedBoxHearsNoCancel() {
  Box box;
  box.Send(app::BoxPointerKind::kPress);
  box.events.life.reset();
  box.presses.EndLost(Finds(box));
  box.presses.EndAll();
  Expect(box.events.pointers.size() == 1);
}

void TestANewPressEndsTheWindowsEarlierOneFirst() {
  Box box;
  box.Send(app::BoxPointerKind::kPress);
  box.presses.Lose(1, box.node->Id());
  box.Send(app::BoxPointerKind::kPress);

  Expect(box.events.pointers.size() == 3);
  if (box.events.pointers.size() == 3) {
    Expect(box.events.pointers.at(1).kind == app::BoxPointerKind::kCancel);
    Expect(box.events.pointers.at(2).kind == app::BoxPointerKind::kPress);
  }
}

// Covers: canvas-slider R9: the worker replaced.
void TestEveryPressEndsAtOnce() {
  Box box;
  box.PressInTwoWindows();
  box.presses.EndAll();
  box.presses.EndAll();
  Expect(box.events.pointers.size() == 4);
}

// The cancel's handler may destroy its own box, and with it the other press.
void TestACancelsHandlerMayDestroyItsBox() {
  Box box;
  box.PressInTwoWindows();
  box.events.during_pointer = [&box] { box.events.life.reset(); };
  box.presses.EndAll();
  Expect(box.events.pointers.size() == 3);
}

void TestABoxDestroyedByTheEarlierPresssCancelHearsNoNewPress() {
  Box box;
  box.Send(app::BoxPointerKind::kPress);
  box.events.during_pointer = [&box] { box.events.life.reset(); };
  box.Send(app::BoxPointerKind::kPress);
  Expect(box.events.pointers.size() == 2);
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
  TestAnEndThatADisabledBoxCannotHearEndsThePressWithACancel();
  TestAPressWhoseBoxLeftEndsOnceWithACancelAtItsLastPlace();
  TestAPressOnABoxStillThereIsNotEnded();
  TestADragOrAReleaseOfALostPressIsDropped();
  TestAPressOnABoxSinceDisabledHiddenOrGoneEnds();
  TestADestroyedBoxHearsNoCancel();
  TestANewPressEndsTheWindowsEarlierOneFirst();
  TestEveryPressEndsAtOnce();
  TestACancelsHandlerMayDestroyItsBox();
  TestABoxDestroyedByTheEarlierPresssCancelHearsNoNewPress();
  return check_status();
}
