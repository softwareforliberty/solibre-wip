// Covers: display-core R15
//
// The pointer starts at the centre, moves by relative deltas, maps the
// absolute range onto the whole screen, and stays on the screen's pixels.
#include "core/pointer.h"

#include "../../../../../../tests/support/check.h"

// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::Pointer;

void TestItStartsAtTheCentre() {
  const Pointer pointer(1280, 800);
  CHECK(pointer.Position().x == 640);
  CHECK(pointer.Position().y == 400);
}

void TestRelativeMotionMovesByTheDelta() {
  Pointer pointer(1280, 800);
  pointer.MoveBy(10.5, -4.25);
  CHECK(pointer.Position().x == 650.5);
  CHECK(pointer.Position().y == 395.75);
  pointer.MoveBy(-0.5, 0.25);
  CHECK(pointer.Position().x == 650);
  CHECK(pointer.Position().y == 396);
}

void TestRelativeMotionStopsAtTheEdges() {
  Pointer pointer(1280, 800);
  pointer.MoveBy(-5000, -5000);
  CHECK(pointer.Position().x == 0);
  CHECK(pointer.Position().y == 0);
  pointer.MoveBy(5000, 5000);
  CHECK(pointer.Position().x == 1279);
  CHECK(pointer.Position().y == 799);
}

void TestAbsoluteMotionMapsZeroToOneOverTheWholeScreen() {
  Pointer pointer(1280, 800);
  pointer.MoveToFraction(0, 0);
  CHECK(pointer.Position().x == 0);
  CHECK(pointer.Position().y == 0);
  pointer.MoveToFraction(1, 1);
  CHECK(pointer.Position().x == 1279);
  CHECK(pointer.Position().y == 799);
  pointer.MoveToFraction(0.5, 0.25);
  CHECK(pointer.Position().x == 640);
  CHECK(pointer.Position().y == 200);
}

// libinput's fractions run over [0, 1), where pixel n of w covers n/w up to
// (n+1)/w: 320 of 1280 lands on pixel 320, and the last value on the last.
void TestAFractionOfThePixelsLandsOnThatPixel() {
  Pointer pointer(1280, 800);
  pointer.MoveToFraction(320.0 / 1280, 200.0 / 800);
  CHECK(pointer.Position().x == 320);
  CHECK(pointer.Position().y == 200);
  pointer.MoveToFraction(32767.0 / 32768, 32767.0 / 32768);
  CHECK(static_cast<int>(pointer.Position().x) == 1279);
  CHECK(static_cast<int>(pointer.Position().y) == 799);
}

void TestAbsoluteMotionOutsideTheRangeStopsAtTheEdges() {
  Pointer pointer(1280, 800);
  pointer.MoveToFraction(-0.5, 1.5);
  CHECK(pointer.Position().x == 0);
  CHECK(pointer.Position().y == 799);
}

void TestAbsoluteMotionReplacesThePosition() {
  Pointer pointer(100, 100);
  pointer.MoveBy(30, 30);
  pointer.MoveToFraction(0, 0);
  pointer.MoveBy(2, 3);
  CHECK(pointer.Position().x == 2);
  CHECK(pointer.Position().y == 3);
}

void TestAOnePixelScreenHoldsThePointerStill() {
  Pointer pointer(1, 1);
  pointer.MoveBy(10, 10);
  CHECK(pointer.Position().x == 0);
  pointer.MoveToFraction(0.7, 0.7);
  CHECK(pointer.Position().y == 0);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestItStartsAtTheCentre();
  TestRelativeMotionMovesByTheDelta();
  TestRelativeMotionStopsAtTheEdges();
  TestAbsoluteMotionMapsZeroToOneOverTheWholeScreen();
  TestAFractionOfThePixelsLandsOnThatPixel();
  TestAbsoluteMotionOutsideTheRangeStopsAtTheEdges();
  TestAbsoluteMotionReplacesThePosition();
  TestAOnePixelScreenHoldsThePointerStill();
  return check_status();
}
