// Covers: display-core R27
//
// What each buffer and the kernel must be told: the whole screen at first,
// then each change since the buffer last held a frame.
#include "drawing/damage.h"

#include <cstdint>

#include "../../../../../tests/support/check.h"
#include "drawing/geometry.h"

// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::DamageTracker;
using solibre::display::PixelRect;
using solibre::display::Region;

constexpr PixelRect kScreen{.x = 0, .y = 0, .width = 100, .height = 80};

void TestEveryBufferAndTheKernelStartWithTheWholeScreen() {
  const DamageTracker tracker(2, kScreen);
  CHECK(tracker.ForBuffer(0).Covers(kScreen));
  CHECK(tracker.ForBuffer(1).Covers(kScreen));
  CHECK(tracker.ForKernel().Covers(kScreen));
}

void TestDrawnEmptiesTheBufferAndTheKernelOnly() {
  DamageTracker tracker(2, kScreen);
  tracker.Drawn(1);
  CHECK(tracker.ForBuffer(1).Empty());
  CHECK(tracker.ForKernel().Empty());
  CHECK(tracker.ForBuffer(0).Covers(kScreen));
}

void TestAChangeIsKeptForEveryBufferUntilItIsDrawn() {
  DamageTracker tracker(2, kScreen);
  tracker.Drawn(1);
  tracker.Drawn(0);
  tracker.Add(Region({.x = 10, .y = 10, .width = 5, .height = 5}));
  CHECK(tracker.ForBuffer(0).Rects().size() == 1);
  CHECK(tracker.ForBuffer(1).Rects().size() == 1);
  CHECK(tracker.ForKernel().Rects().size() == 1);
  tracker.Drawn(0);
  CHECK(tracker.ForBuffer(0).Empty());
  CHECK(tracker.ForKernel().Empty());
  CHECK(tracker.ForBuffer(1).Rects()[0] == (PixelRect{10, 10, 5, 5}));
  tracker.Add(Region({.x = 40, .y = 40, .width = 5, .height = 5}));
  CHECK(tracker.ForBuffer(1).Rects().size() == 2);
  CHECK(tracker.ForKernel().Rects().size() == 1);
}

void TestAFullScreenAddBecomesOneRectangle() {
  DamageTracker tracker(2, kScreen);
  tracker.Drawn(0);
  tracker.Drawn(1);
  tracker.Add(Region({.x = 10, .y = 10, .width = 5, .height = 5}));
  tracker.Add(Region({.x = 20, .y = 20, .width = 5, .height = 5}));
  tracker.Add(Region(kScreen));
  CHECK(tracker.ForBuffer(0).Rects().size() == 1);
  CHECK(tracker.ForKernel().Rects().size() == 1);
  CHECK(tracker.ForKernel().Area() == std::int64_t{100} * 80);
}

void TestALongBurstStaysWithinSixteenRectangles() {
  DamageTracker tracker(2, kScreen);
  tracker.Drawn(0);
  tracker.Drawn(1);
  for (int i = 0; i < 200; ++i) {
    tracker.Add(Region(
        {.x = (i * 7) % 90, .y = (i * 11) % 70, .width = 3, .height = 3}));
    CHECK(tracker.ForBuffer(0).Rects().size() <= Region::kMaxRects);
    CHECK(tracker.ForKernel().Rects().size() <= Region::kMaxRects);
  }
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestEveryBufferAndTheKernelStartWithTheWholeScreen();
  TestDrawnEmptiesTheBufferAndTheKernelOnly();
  TestAChangeIsKeptForEveryBufferUntilItIsDrawn();
  TestAFullScreenAddBecomesOneRectangle();
  TestALongBurstStaysWithinSixteenRectangles();
  return check_status();
}
