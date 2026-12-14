// Covers: image-editor R2
//
// The window's one tracked drag: a left or right press starts it, the motions
// and the release follow wherever the pointer is, and nothing else sends.
#include "core/pointer_drag.h"

#include "../../../../../../tests/support/check.h"
#include "../../../../../../tests/support/cxx/expect.h"
#include "core/scene_tree.h"
#include "protocol/app.h"
#include "protocol/worker.h"

// The numbers are the cases' places and ids.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::PointerDrag;
using solibre::testing::Expect;
namespace app = solibre::display::protocol::app;
namespace worker = solibre::display::protocol::worker;

constexpr solibre::display::WindowId kWindow = 7;
constexpr solibre::display::NodeId kRegion = 12;

void TestALeftPressStartsADragAndSendsPress() {
  PointerDrag drag(kWindow);
  const auto press =
      drag.Press(kRegion, worker::Button::kLeft, 3.5, 4.2, false);
  Expect(press.has_value());
  if (!press) {
    return;
  }
  Expect(press->window == kWindow);
  Expect(press->region == kRegion);
  Expect(press->kind == app::PointerKind::kPress);
  Expect(press->button == app::PointerButton::kLeft);
  Expect(press->x == 3);
  Expect(press->y == 4);
  Expect(!press->shift);
  Expect(drag.Region() == kRegion);
}

void TestARightPressStartsADragToo() {
  PointerDrag drag(kWindow);
  const auto press = drag.Press(kRegion, worker::Button::kRight, 0, 0, true);
  Expect(press.has_value());
  if (!press) {
    return;
  }
  Expect(press->button == app::PointerButton::kRight);
  Expect(press->shift);
}

void TestAMiddlePressOrNoButtonSendsNothing() {
  PointerDrag drag(kWindow);
  Expect(!drag.Press(kRegion, worker::Button::kMiddle, 1, 1, false));
  Expect(!drag.Press(kRegion, worker::Button::kNone, 1, 1, false));
  Expect(!drag.Region());
}

void TestMotionSendsOnlyWhileADragHolds() {
  PointerDrag drag(kWindow);
  Expect(!drag.Motion(5, 5, false));
  Expect(drag.Press(kRegion, worker::Button::kLeft, 1, 1, false).has_value());
  const auto motion = drag.Motion(9, 10, true);
  Expect(motion.has_value());
  if (!motion) {
    return;
  }
  Expect(motion->kind == app::PointerKind::kMotion);
  Expect(motion->button == app::PointerButton::kLeft);
  Expect(motion->x == 9 && motion->y == 10);
  Expect(motion->shift);
}

void TestAPlaceMayBeNegativeOrPastTheRegion() {
  PointerDrag drag(kWindow);
  Expect(drag.Press(kRegion, worker::Button::kLeft, 1, 1, false).has_value());
  const auto motion = drag.Motion(-12.5, 9000, false);
  Expect(motion.has_value());
  if (!motion) {
    return;
  }
  Expect(motion->x == -13);
  Expect(motion->y == 9000);
}

void TestAHugePlaceIsHeldToWhatTheMessageCarries() {
  PointerDrag drag(kWindow);
  Expect(drag.Press(kRegion, worker::Button::kLeft, 1, 1, false).has_value());
  const auto motion = drag.Motion(1e12, -1e12, false);
  Expect(motion.has_value());
  if (!motion) {
    return;
  }
  Expect(motion->x == 1048576);
  Expect(motion->y == -1048576);
}

void TestAPressOfAnotherButtonDuringADragSendsNothing() {
  PointerDrag drag(kWindow);
  Expect(drag.Press(kRegion, worker::Button::kLeft, 1, 1, false).has_value());
  Expect(!drag.Press(kRegion, worker::Button::kRight, 2, 2, false));
  Expect(!drag.Press(kRegion + 1, worker::Button::kLeft, 2, 2, false));
  Expect(drag.Region() == kRegion);
}

void TestOnlyTheDragsButtonReleasesIt() {
  PointerDrag drag(kWindow);
  Expect(drag.Press(kRegion, worker::Button::kRight, 1, 1, false).has_value());
  Expect(!drag.Release(worker::Button::kLeft, 2, 2, false));
  Expect(drag.Region() == kRegion);
  const auto release = drag.Release(worker::Button::kRight, 6, 7, false);
  Expect(release.has_value());
  if (!release) {
    return;
  }
  Expect(release->kind == app::PointerKind::kRelease);
  Expect(release->button == app::PointerButton::kRight);
  Expect(release->x == 6 && release->y == 7);
  Expect(!drag.Region());
}

void TestNothingSendsAfterTheRelease() {
  PointerDrag drag(kWindow);
  Expect(drag.Press(kRegion, worker::Button::kLeft, 1, 1, false).has_value());
  Expect(drag.Release(worker::Button::kLeft, 1, 1, false).has_value());
  Expect(!drag.Motion(2, 2, false));
  Expect(!drag.Release(worker::Button::kLeft, 2, 2, false));
}

void TestANewDragMayStartAfterTheRelease() {
  PointerDrag drag(kWindow);
  Expect(drag.Press(kRegion, worker::Button::kLeft, 1, 1, false).has_value());
  Expect(drag.Release(worker::Button::kLeft, 1, 1, false).has_value());
  Expect(
      drag.Press(kRegion + 1, worker::Button::kRight, 1, 1, false).has_value());
  Expect(drag.Region() == kRegion + 1);
}

void TestCancelEndsTheDragWithNothingSent() {
  PointerDrag drag(kWindow);
  Expect(drag.Press(kRegion, worker::Button::kLeft, 1, 1, false).has_value());
  drag.Cancel();
  Expect(!drag.Motion(2, 2, false));
  Expect(!drag.Release(worker::Button::kLeft, 2, 2, false));
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestALeftPressStartsADragAndSendsPress();
  TestARightPressStartsADragToo();
  TestAMiddlePressOrNoButtonSendsNothing();
  TestMotionSendsOnlyWhileADragHolds();
  TestAPlaceMayBeNegativeOrPastTheRegion();
  TestAHugePlaceIsHeldToWhatTheMessageCarries();
  TestAPressOfAnotherButtonDuringADragSendsNothing();
  TestOnlyTheDragsButtonReleasesIt();
  TestNothingSendsAfterTheRelease();
  TestANewDragMayStartAfterTheRelease();
  TestCancelEndsTheDragWithNothingSent();
  return check_status();
}
