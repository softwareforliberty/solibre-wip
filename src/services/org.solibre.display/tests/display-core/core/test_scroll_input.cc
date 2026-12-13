// Covers: toolkit-demo R37
//
// libinput's scroll amounts as `Scroll` events: wheel values stay in 120ths of
// a notch, finger and continuous amounts become points, each rounded to the
// nearest and held in `i32`.
#include "core/scroll_input.h"

#include <cmath>
#include <cstdint>
#include <limits>

#include "../../../../../../tests/support/check.h"
#include "core/input_events.h"

// The amounts are the cases' own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::PointScroll;
using solibre::display::RoundedToI32;
using solibre::display::Scroll;
using solibre::display::ScrollSource;
using solibre::display::WheelScroll;

constexpr std::int32_t kMax = std::numeric_limits<std::int32_t>::max();
constexpr std::int32_t kMin = std::numeric_limits<std::int32_t>::min();

void TestAValueRoundsToTheNearestWholeNumberHalvesAwayFromZero() {
  CHECK(RoundedToI32(0.0) == 0);
  CHECK(RoundedToI32(0.49) == 0);
  CHECK(RoundedToI32(0.5) == 1);
  CHECK(RoundedToI32(-0.49) == 0);
  CHECK(RoundedToI32(-0.5) == -1);
  CHECK(RoundedToI32(119.6) == 120);
  CHECK(RoundedToI32(-119.6) == -120);
}

void TestAValuePastTheRangeIsHeldAtItsEndAndNanIsZero() {
  CHECK(RoundedToI32(3e9) == kMax);
  CHECK(RoundedToI32(-3e9) == kMin);
  CHECK(RoundedToI32(std::numeric_limits<double>::infinity()) == kMax);
  CHECK(RoundedToI32(-std::numeric_limits<double>::infinity()) == kMin);
  CHECK(RoundedToI32(2147483647.0) == kMax);
  CHECK(RoundedToI32(-2147483648.0) == kMin);
  CHECK(RoundedToI32(std::nan("")) == 0);
}

void TestAWheelKeepsItsTwelfthsOfANotch() {
  const Scroll one = WheelScroll(0, -120);
  CHECK(one.source == ScrollSource::kWheel);
  CHECK(one.dx == 0);
  CHECK(one.dy == -120);
  CHECK(!one.stop);
  const Scroll part = WheelScroll(59.7, 30.2);
  CHECK(part.dx == 60);
  CHECK(part.dy == 30);
  CHECK(WheelScroll(1e12, -1e12).dy == kMin);
  CHECK(WheelScroll(1e12, -1e12).dx == kMax);
}

void TestAWheelThatReadsZeroIsNotAStop() { CHECK(!WheelScroll(0, 0).stop); }

void TestAFingerAndAContinuousSourceGiveTheirAmountsInPoints() {
  const Scroll finger = PointScroll(ScrollSource::kFinger, 1.5, -2);
  CHECK(finger.source == ScrollSource::kFinger);
  CHECK(finger.dx == 384);
  CHECK(finger.dy == -512);
  CHECK(!finger.stop);
  const Scroll continuous = PointScroll(ScrollSource::kContinuous, 0.001, 10);
  CHECK(continuous.source == ScrollSource::kContinuous);
  CHECK(continuous.dx == 0);
  CHECK(continuous.dy == 2560);
  // 0.003 of a unit is 0.77 of a point, which is rounded up.
  CHECK(PointScroll(ScrollSource::kContinuous, 0.003, 0).dx == 1);
}

void TestAPointAmountPastTheRangeIsHeld() {
  CHECK(PointScroll(ScrollSource::kFinger, 1e300, -1e300).dx == kMax);
  CHECK(PointScroll(ScrollSource::kFinger, 1e300, -1e300).dy == kMin);
  CHECK(PointScroll(ScrollSource::kContinuous, std::nan(""), 1).dx == 0);
}

void TestAFingerWhoseAxesBothReadZeroHasLifted() {
  const Scroll lifted = PointScroll(ScrollSource::kFinger, 0, 0);
  CHECK(lifted.stop);
  CHECK(lifted.dx == 0);
  CHECK(lifted.dy == 0);
  CHECK(!PointScroll(ScrollSource::kFinger, 0, 0.001).stop);
  CHECK(!PointScroll(ScrollSource::kFinger, 3, 0).stop);
}

// A tiny amount rounds to zero points but the finger still moves.
void TestAFingerThatMovesLessThanAPointIsNotAStop() {
  const Scroll tiny = PointScroll(ScrollSource::kFinger, 0.0001, 0);
  CHECK(!tiny.stop);
  CHECK(tiny.dx == 0);
}

void TestAContinuousSourceThatReadsZeroIsNotAStop() {
  CHECK(!PointScroll(ScrollSource::kContinuous, 0, 0).stop);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestAValueRoundsToTheNearestWholeNumberHalvesAwayFromZero();
  TestAValuePastTheRangeIsHeldAtItsEndAndNanIsZero();
  TestAWheelKeepsItsTwelfthsOfANotch();
  TestAWheelThatReadsZeroIsNotAStop();
  TestAFingerAndAContinuousSourceGiveTheirAmountsInPoints();
  TestAPointAmountPastTheRangeIsHeld();
  TestAFingerWhoseAxesBothReadZeroHasLifted();
  TestAFingerThatMovesLessThanAPointIsNotAStop();
  TestAContinuousSourceThatReadsZeroIsNotAStop();
  return check_status();
}
