// Covers: display-core R25, R27; scene-workers R60
//
// Whole-pixel rectangles, rounding out, scaling, and the region of at most
// 16 rectangles that damage is kept in.
#include "drawing/geometry.h"

#include <cstdint>

#include "../../../../../tests/support/check.h"

// The numbers below are pixel coordinates of the cases.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::Bounding;
using solibre::display::DevicePixels;
using solibre::display::Intersect;
using solibre::display::PixelRect;
using solibre::display::RectF;
using solibre::display::Region;
using solibre::display::RoundOut;
using solibre::display::RoundScale;
using solibre::display::ToDevice;

void TestRoundOutHoldsTheWholeRectangle() {
  CHECK(RoundOut(RectF{1.5, 2.25, 3, 4}) == (PixelRect{1, 2, 4, 5}));
  CHECK(RoundOut(RectF{2, 3, 4, 5}) == (PixelRect{2, 3, 4, 5}));
  CHECK(RoundOut(RectF{-1.5, -0.5, 1, 1}) == (PixelRect{-2, -1, 2, 2}));
}

void TestToDeviceMultipliesEveryLength() {
  const RectF device =
      ToDevice(RectF{.x = 1, .y = 2, .width = 3, .height = 4}, 1.5);
  CHECK(device.x == 1.5);
  CHECK(device.y == 3);
  CHECK(device.width == 4.5);
  CHECK(device.height == 6);
}

void TestTheScaleIsRoundedToTheNearest256th() {
  CHECK(RoundScale(1) == 1);
  CHECK(RoundScale(1.5) == 1.5);
  CHECK(RoundScale(2.25) == 2.25);
  // A 256th is 0.00390625: below half of it rounds down, half and over up.
  CHECK(RoundScale(1.001) == 1);
  CHECK(RoundScale(1.0019) == 1);
  CHECK(RoundScale(1.0020) == 1 + (1.0 / 256));
}

void TestTheScaleRoundsToTheNearestStepWhateverItsWhole() {
  CHECK(RoundScale(1.0 + (1.0 / 256) + 0.0019) == 1 + (1.0 / 256));
  CHECK(RoundScale(1.0 + (1.0 / 256) + 0.0020) == 1 + (2.0 / 256));
  CHECK(RoundScale(1.3333333333) == 341.0 / 256);
}

void TestALengthInDevicePixelsIsItsUnitsTimesTheScale() {
  CHECK(DevicePixels(10, 1) == 10);
  CHECK(DevicePixels(10, 2) == 20);
  CHECK(DevicePixels(0, 3) == 0);
  CHECK(DevicePixels(4096, 2) == 8192);
}

void TestALengthInDevicePixelsIsRoundedToTheNearestPixelHalvesUp() {
  CHECK(DevicePixels(3, 1.5) == 5);   // 4.5
  CHECK(DevicePixels(5, 1.5) == 8);   // 7.5
  CHECK(DevicePixels(1, 0.5) == 1);   // 0.5
  CHECK(DevicePixels(3, 0.5) == 2);   // 1.5
  CHECK(DevicePixels(1, 0.25) == 0);  // 0.25
  CHECK(DevicePixels(3, 0.25) == 1);  // 0.75
}

void TestIntersectAndBounding() {
  CHECK(Intersect({0, 0, 10, 10}, {5, 5, 10, 10}) == (PixelRect{5, 5, 5, 5}));
  CHECK(Intersect({0, 0, 10, 10}, {10, 0, 5, 5}).Empty());
  CHECK(Intersect({0, 0, 10, 10}, {20, 20, 5, 5}).Empty());
  CHECK(Bounding({0, 0, 2, 2}, {5, 5, 2, 2}) == (PixelRect{0, 0, 7, 7}));
  CHECK(Bounding({}, {1, 1, 2, 2}) == (PixelRect{1, 1, 2, 2}));
  CHECK(Bounding({1, 1, 2, 2}, {}) == (PixelRect{1, 1, 2, 2}));
}

void TestContains() {
  const PixelRect rect{.x = 0, .y = 0, .width = 10, .height = 10};
  CHECK(rect.Contains({2, 2, 3, 3}));
  CHECK(rect.Contains(rect));
  CHECK(rect.Contains({}));
  CHECK(!rect.Contains({8, 8, 3, 3}));
  CHECK(!rect.Contains({-1, 0, 3, 3}));
  CHECK(!rect.Contains({0, -1, 3, 3}));
  CHECK(!rect.Contains({0, 8, 3, 3}));
}

void TestAddDropsWhatIsInsideAndReplacesWhatItHolds() {
  Region region;
  region.Add({.x = 0, .y = 0, .width = 10, .height = 10});
  region.Add({.x = 2, .y = 2, .width = 3, .height = 3});
  region.Add(PixelRect{});
  CHECK(region.Rects().size() == 1);
  region.Add({.x = 20, .y = 0, .width = 2, .height = 2});
  region.Add({.x = 21, .y = 0, .width = 1, .height = 1});
  CHECK(region.Rects().size() == 2);
  region.Add({.x = -1, .y = -1, .width = 30, .height = 30});
  CHECK(region.Rects().size() == 1);
  CHECK(region.Rects()[0] == (PixelRect{-1, -1, 30, 30}));
}

void TestOverlappingRectanglesAreKept() {
  Region region;
  region.Add({.x = 0, .y = 0, .width = 10, .height = 10});
  region.Add({.x = 5, .y = 5, .width = 10, .height = 10});
  CHECK(region.Rects().size() == 2);
}

void TestASeventeenthRectangleMakesOneBoundingRectangle() {
  Region region;
  for (int i = 0; i < 16; ++i) {
    region.Add({.x = i * 10, .y = 0, .width = 5, .height = 5});
  }
  CHECK(region.Rects().size() == 16);
  region.Add({.x = 0, .y = 100, .width = 5, .height = 5});
  CHECK(region.Rects().size() == 1);
  CHECK(region.Rects()[0] == (PixelRect{0, 0, 155, 105}));
}

void TestALongBurstOfMotionStaysWithinSixteenRectangles() {
  Region region;
  for (int i = 0; i < 1000; ++i) {
    region.Add(
        {.x = (i * 7) % 500, .y = (i * 13) % 300, .width = 13, .height = 20});
    CHECK(region.Rects().size() <= Region::kMaxRects);
  }
}

void TestAddingARegionAddsEachRectangle() {
  Region first;
  first.Add({.x = 0, .y = 0, .width = 2, .height = 2});
  Region second;
  second.Add({.x = 10, .y = 10, .width = 2, .height = 2});
  second.Add({.x = 0, .y = 0, .width = 1, .height = 1});
  first.Add(second);
  CHECK(first.Rects().size() == 2);
}

void TestIntersectCutsToTheBounds() {
  Region region;
  region.Add({.x = 0, .y = 0, .width = 10, .height = 10});
  region.Add({.x = 20, .y = 20, .width = 10, .height = 10});
  const Region cut =
      region.Intersect({.x = 5, .y = 5, .width = 20, .height = 20});
  CHECK(cut.Rects().size() == 2);
  CHECK(cut.Rects()[0] == (PixelRect{5, 5, 5, 5}));
  CHECK(cut.Rects()[1] == (PixelRect{20, 20, 5, 5}));
  CHECK(region.Intersect({100, 100, 1, 1}).Empty());
}

void TestCoversNeedsOneRectangleToHoldTheWhole() {
  Region region;
  region.Add({.x = 0, .y = 0, .width = 10, .height = 10});
  region.Add({.x = 10, .y = 0, .width = 10, .height = 10});
  CHECK(region.Covers({2, 2, 5, 5}));
  CHECK(!region.Covers({5, 0, 10, 10}));
  CHECK(!Region().Covers({0, 0, 1, 1}));
}

void TestAreaCountsAnOverlapOnce() {
  CHECK(Region().Area() == 0);
  Region region;
  region.Add({.x = 0, .y = 0, .width = 10, .height = 10});
  CHECK(region.Area() == 100);
  region.Add({.x = 5, .y = 5, .width = 10, .height = 10});
  CHECK(region.Area() == 175);
  region.Add({.x = 100, .y = 100, .width = 2, .height = 3});
  CHECK(region.Area() == 181);
}

void TestAreaOfARegionOfSeveralOverlapsIsTheUnion() {
  Region region;
  region.Add({.x = 0, .y = 0, .width = 10, .height = 4});
  region.Add({.x = 0, .y = 2, .width = 10, .height = 4});
  region.Add({.x = 0, .y = 8, .width = 10, .height = 2});
  region.Add({.x = 2, .y = 3, .width = 3, .height = 10});
  // Columns 0-2 and 5-10 hold rows 0-6 and 8-10; columns 2-5 hold 0-13.
  CHECK(region.Area() == 7 * 8 + 3 * 13);
}

void TestARegionOfOneFullScreenRectangle() {
  Region region({.x = 0, .y = 0, .width = 2560, .height = 1600});
  region.Add({.x = 10, .y = 10, .width = 5, .height = 5});
  CHECK(region.Rects().size() == 1);
  CHECK(region.Area() == std::int64_t{2560} * 1600);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestRoundOutHoldsTheWholeRectangle();
  TestToDeviceMultipliesEveryLength();
  TestTheScaleIsRoundedToTheNearest256th();
  TestTheScaleRoundsToTheNearestStepWhateverItsWhole();
  TestALengthInDevicePixelsIsItsUnitsTimesTheScale();
  TestALengthInDevicePixelsIsRoundedToTheNearestPixelHalvesUp();
  TestIntersectAndBounding();
  TestContains();
  TestAddDropsWhatIsInsideAndReplacesWhatItHolds();
  TestOverlappingRectanglesAreKept();
  TestASeventeenthRectangleMakesOneBoundingRectangle();
  TestALongBurstOfMotionStaysWithinSixteenRectangles();
  TestAddingARegionAddsEachRectangle();
  TestIntersectCutsToTheBounds();
  TestCoversNeedsOneRectangleToHoldTheWhole();
  TestAreaCountsAnOverlapOnce();
  TestAreaOfARegionOfSeveralOverlapsIsTheUnion();
  TestARegionOfOneFullScreenRectangle();
  return check_status();
}
