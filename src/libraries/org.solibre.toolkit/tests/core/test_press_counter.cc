// Covers: text-editor R6, toolkit-demo R32
//
// The press count: within 500 ms by event time and 4 units in both axes of
// the last press, its count plus one; any other press counts 1.
#include "core/press_counter.h"

#include <cstdint>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"

// The numbers are the cases' places and times.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::PressCounter;
using solibre::testing::Expect;

constexpr std::int64_t kMs = 1000;

void TestTheFirstPressCountsOne() {
  PressCounter counter;
  Expect(counter.Press({.x = 10, .y = 10}, 0, 1) == 1);
}

void TestPressesWithinHalfASecondAndFourUnitsCountUp() {
  PressCounter counter;
  Expect(counter.Press({.x = 10, .y = 10}, 0, 1) == 1);
  Expect(counter.Press({.x = 12, .y = 13}, 500 * kMs, 1) == 2);
  Expect(counter.Press({.x = 14, .y = 10}, 1000 * kMs, 1) == 3);
  Expect(counter.Press({.x = 14, .y = 10}, 1100 * kMs, 1) == 4);
}

void TestAPressTooLateCountsOne() {
  PressCounter counter;
  Expect(counter.Press({.x = 10, .y = 10}, 0, 1) == 1);
  Expect(counter.Press({.x = 10, .y = 10}, 500 * kMs + 1, 1) == 1);
}

void TestAPressTooFarInEitherAxisCountsOne() {
  PressCounter counter;
  Expect(counter.Press({.x = 10, .y = 10}, 0, 1) == 1);
  Expect(counter.Press({.x = 14.5, .y = 10}, 10 * kMs, 1) == 1);
  Expect(counter.Press({.x = 14.5, .y = 14.6}, 20 * kMs, 1) == 1);
  Expect(counter.Press({.x = 14.5, .y = 10}, 30 * kMs, 1) == 1);
}

void TestTheDistanceIsInUnitsSoItScalesWithThePixels() {
  PressCounter counter;
  Expect(counter.Press({.x = 10, .y = 10}, 0, 2) == 1);
  Expect(counter.Press({.x = 18, .y = 10}, 10 * kMs, 2) == 2);
  Expect(counter.Press({.x = 27, .y = 10}, 20 * kMs, 2) == 1);
}

void TestEachPressIsMeasuredFromTheLastNotTheFirst() {
  PressCounter counter;
  Expect(counter.Press({.x = 0, .y = 0}, 0, 1) == 1);
  Expect(counter.Press({.x = 3, .y = 0}, 400 * kMs, 1) == 2);
  Expect(counter.Press({.x = 6, .y = 0}, 800 * kMs, 1) == 3);
}

void TestResetMakesTheNextPressCountOne() {
  PressCounter counter;
  Expect(counter.Press({.x = 0, .y = 0}, 0, 1) == 1);
  counter.Reset();
  Expect(counter.Press({.x = 0, .y = 0}, 10 * kMs, 1) == 1);
}

void TestTheCountStopsAt255() {
  PressCounter counter;
  std::uint8_t count = 0;
  for (int i = 0; i < 300; ++i) {
    count = counter.Press({.x = 0, .y = 0}, i * kMs, 1);
  }
  Expect(count == 255);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestTheFirstPressCountsOne();
  TestPressesWithinHalfASecondAndFourUnitsCountUp();
  TestAPressTooLateCountsOne();
  TestAPressTooFarInEitherAxisCountsOne();
  TestTheDistanceIsInUnitsSoItScalesWithThePixels();
  TestEachPressIsMeasuredFromTheLastNotTheFirst();
  TestResetMakesTheNextPressCountOne();
  TestTheCountStopsAt255();
  return check_status();
}
