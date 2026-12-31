// Covers: canvas-slider R5, R6, R7, R8, R14
//
// A window's one box press: what each event of it reports, from the box as it
// is shown, and which events it ignores.
#include "core/box_press.h"

#include <cstdint>
#include <optional>

#include "../../../../../../tests/support/check.h"
#include "../../../../../../tests/support/cxx/expect.h"

#include "core/frame.h"
#include "protocol/app.h"
#include "protocol/worker.h"

// The numbers are places in units and in 1/256 of one, and times in
// microseconds and milliseconds.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::BoxPress;
using solibre::display::ResolvedNode;
using solibre::testing::Expect;
namespace app = solibre::display::protocol::app;
namespace worker = solibre::display::protocol::worker;

constexpr int kUnit = 256;
// The most a place may be from the box's corner (R7).
constexpr std::int32_t kFarthest = 1048576 * kUnit;

// Node 4, a box at (10, 20) of 100 by 50 units that takes every button.
ResolvedNode Box(std::uint8_t buttons = 7) {
  ResolvedNode box;
  box.id = 4;
  box.box = {.x = 10, .y = 20, .width = 100, .height = 50};
  box.device = {.x = 20, .y = 40, .width = 200, .height = 100};
  box.pointer_buttons = buttons;
  return box;
}

// A pointer event at (x, y) in 1/256 units of the window.
worker::Pointer Event(worker::PointerKind kind, std::int32_t x, std::int32_t y,
                      worker::Button button = worker::Button::kLeft) {
  return {.window = 1,
          .kind = kind,
          .button = button,
          .x = x,
          .y = y,
          .time = 7003000,
          .modifiers = 5};
}

worker::Pointer Press(std::int32_t x, std::int32_t y,
                      worker::Button button = worker::Button::kLeft) {
  return Event(worker::PointerKind::kPress, x, y, button);
}

worker::Pointer Motion(std::int32_t x, std::int32_t y) {
  return Event(worker::PointerKind::kMotion, x, y, worker::Button::kNone);
}

worker::Pointer Release(std::int32_t x, std::int32_t y,
                        worker::Button button = worker::Button::kLeft) {
  return Event(worker::PointerKind::kRelease, x, y, button);
}

void TestAPressGivesThePlaceFromTheBoxAndItsSizeModifiersAndTime() {
  BoxPress press(3);
  const std::optional<app::BoxPointer> sent =
      press.Press(Box(), Press(15 * kUnit + 1, 22 * kUnit));
  const app::BoxPointer got = sent.value_or(app::BoxPointer{});
  Expect(got.window == 3 && got.node == 4);
  Expect(got.kind == app::BoxPointerKind::kPress);
  Expect(got.button == app::BoxButton::kLeft);
  Expect(got.x == 5 * kUnit + 1 && got.y == 2 * kUnit);
  Expect(got.width == 100 * kUnit && got.height == 50 * kUnit);
  Expect(got.modifiers == 5 && got.time == 7003);
  Expect(press.Node() == 4U);
}

void TestEachButtonIsReportedAsItself() {
  BoxPress right(1);
  const auto first = right.Press(Box(), Press(0, 0, worker::Button::kRight));
  Expect(first && first->button == app::BoxButton::kRight);
  BoxPress middle(1);
  const auto second = middle.Press(Box(), Press(0, 0, worker::Button::kMiddle));
  Expect(second && second->button == app::BoxButton::kMiddle);
}

void TestADragAndAReleaseReportPlacesOutsideTheBoxAsTheyAre() {
  BoxPress press(1);
  (void)press.Press(Box(), Press(15 * kUnit, 22 * kUnit));
  const auto drag = press.Drag(Box(), Motion(0, 200 * kUnit));
  Expect(drag && drag->kind == app::BoxPointerKind::kDrag);
  Expect(drag && drag->x == -10 * kUnit && drag->y == 180 * kUnit);
  Expect(drag && drag->button == app::BoxButton::kLeft);
  const auto release = press.Release(Box(), Release(120 * kUnit, 0));
  Expect(release && release->kind == app::BoxPointerKind::kRelease);
  Expect(release && release->x == 110 * kUnit && release->y == -20 * kUnit);
  Expect(!press.Node().has_value());
  Expect(!press.Drag(Box(), Motion(0, 0)).has_value());
  Expect(!press.Release(Box(), Release(0, 0)).has_value());
}

void TestThePlaceIsMeasuredFromTheBoxAsItIsShownNow() {
  BoxPress press(1);
  (void)press.Press(Box(), Press(15 * kUnit, 22 * kUnit));
  ResolvedNode scrolled = Box();
  scrolled.box.y = -5.5;
  const auto drag = press.Drag(scrolled, Motion(15 * kUnit, 22 * kUnit));
  Expect(drag && drag->x == 5 * kUnit && drag->y == 27 * kUnit + kUnit / 2);
}

void TestAPlaceIsHeldWithinItsRangeOnEachAxis() {
  BoxPress press(1);
  ResolvedNode box = Box();
  box.box.x = -2e6;
  box.box.y = 2e6;
  const auto sent = press.Press(box, Press(0, 0));
  Expect(sent && sent->x == kFarthest && sent->y == -kFarthest);
}

void TestWhileAPressHoldsOtherButtonsGiveNothing() {
  BoxPress press(1);
  (void)press.Press(Box(), Press(0, 0));
  Expect(!press.Press(Box(), Press(0, 0, worker::Button::kRight)));
  Expect(!press.Release(Box(), Release(0, 0, worker::Button::kRight)));
  const auto drag = press.Drag(Box(), Motion(0, 0));
  Expect(drag && drag->button == app::BoxButton::kLeft);
}

void TestABoxThatIsDisabledOrDoesNotTakeTheButtonHearsNothing() {
  BoxPress press(1);
  ResolvedNode off = Box();
  off.enabled = false;
  Expect(!press.Press(off, Press(0, 0)));
  Expect(!press.Press(Box(1), Press(0, 0, worker::Button::kRight)));
  Expect(!press.Press(Box(3), Press(0, 0, worker::Button::kMiddle)));
  Expect(!press.Press(Box(), Press(0, 0, worker::Button::kNone)));
  Expect(!press.Node().has_value());
}

// Covers: canvas-slider R9: a press ended without a release is cancelled once,
// at the last place given.
void TestAnEndedPressIsCancelledOnceAtTheLastPlace() {
  BoxPress press(1);
  Expect(!press.End().has_value());
  (void)press.Press(Box(), Press(15 * kUnit, 22 * kUnit));
  (void)press.Drag(Box(), Motion(0, 200 * kUnit));
  const auto cancel = press.End();
  Expect(cancel && cancel->kind == app::BoxPointerKind::kCancel);
  Expect(cancel && cancel->x == -10 * kUnit && cancel->y == 180 * kUnit);
  Expect(cancel && cancel->node == 4 && cancel->time == 7003);
  Expect(!press.Node().has_value());
  Expect(!press.End().has_value());
  Expect(!press.Release(Box(), Release(0, 0)).has_value());
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestAPressGivesThePlaceFromTheBoxAndItsSizeModifiersAndTime();
  TestEachButtonIsReportedAsItself();
  TestADragAndAReleaseReportPlacesOutsideTheBoxAsTheyAre();
  TestThePlaceIsMeasuredFromTheBoxAsItIsShownNow();
  TestAPlaceIsHeldWithinItsRangeOnEachAxis();
  TestWhileAPressHoldsOtherButtonsGiveNothing();
  TestABoxThatIsDisabledOrDoesNotTakeTheButtonHearsNothing();
  TestAnEndedPressIsCancelledOnceAtTheLastPlace();
  return check_status();
}
