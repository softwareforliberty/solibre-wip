// Covers: image-editor R24, R25, R27, R28, R29, Definitions
//
// The drawing geometry: Bresenham, stroke coverage, Shift's constraints and
// the ellipse's distance.
#include "core/raster.h"

#include <cmath>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"

// The numbers are the spec's own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::imageeditor::CenterOf;
using solibre::imageeditor::ConstrainLine;
using solibre::imageeditor::ConstrainSquare;
using solibre::imageeditor::DistanceToSegment;
using solibre::imageeditor::EllipseOf;
using solibre::imageeditor::ForEachLinePixel;
using solibre::imageeditor::LayDown;
using solibre::imageeditor::PixelPoint;
using solibre::imageeditor::Rgb;
using solibre::imageeditor::Rgba;
using solibre::imageeditor::SignedDistanceToEllipse;
using solibre::imageeditor::StrokeCoverage;
using solibre::testing::Expect;

void TestALineVisitsItsEndsAndIsEightConnected() {
  std::vector<PixelPoint> seen;
  ForEachLinePixel({2, 3}, {9, 5}, [&](int x, int y) { seen.push_back({x, y}); });
  Expect(seen.front() == PixelPoint{2, 3});
  Expect(seen.back() == PixelPoint{9, 5});
  Expect(seen.size() == 8);
  for (std::size_t i = 1; i < seen.size(); ++i) {
    Expect(std::abs(seen[i].x - seen[i - 1].x) <= 1);
    Expect(std::abs(seen[i].y - seen[i - 1].y) <= 1);
  }
}

void TestALineOfOnePointVisitsThatPointOnce() {
  int count = 0;
  ForEachLinePixel({4, 4}, {4, 4}, [&](int, int) { ++count; });
  Expect(count == 1);
}

void TestALineRunsBackwardsToo() {
  std::vector<PixelPoint> seen;
  ForEachLinePixel({5, 5}, {0, 0}, [&](int x, int y) { seen.push_back({x, y}); });
  Expect(seen.size() == 6);
  Expect(seen.front() == PixelPoint{5, 5});
  Expect(seen.back() == PixelPoint{0, 0});
}

void TestCoverageIsOneWithinTheRadiusAndZeroBeyondItsEdge() {
  Expect(StrokeCoverage(1, 0) == 1);
  Expect(StrokeCoverage(1, 1) == 0);
  Expect(StrokeCoverage(9, 4) == 1);
  Expect(StrokeCoverage(9, 5) == 0);
  Expect(std::abs(StrokeCoverage(9, 4.5) - 0.5) < 1e-9);
  Expect(StrokeCoverage(9, 6) == 0);
}

void TestTheDistanceToASegmentIsToItsNearestPoint() {
  Expect(DistanceToSegment({5, 5}, {0, 0}, {10, 0}) == 5);
  Expect(DistanceToSegment({-3, 4}, {0, 0}, {10, 0}) == 5);
  Expect(DistanceToSegment({3, 4}, {0, 0}, {0, 0}) == 5);
}

void TestShiftOnALineSnapsToTheNearestOfEightDirections() {
  Expect(ConstrainLine({10, 10}, {20, 11}) == PixelPoint{20, 10});
  Expect(ConstrainLine({10, 10}, {11, 20}) == PixelPoint{10, 20});
  Expect(ConstrainLine({10, 10}, {20, 18}) == PixelPoint{20, 20});
  Expect(ConstrainLine({10, 10}, {2, 18}) == PixelPoint{2, 18});
  Expect(ConstrainLine({10, 10}, {4, 17}) == PixelPoint{3, 17});
  Expect(ConstrainLine({10, 10}, {10, 10}) == PixelPoint{10, 10});
}

void TestShiftOnABoxMakesItASquare() {
  Expect(ConstrainSquare({10, 10}, {20, 14}) == PixelPoint{20, 20});
  Expect(ConstrainSquare({10, 10}, {4, 7}) == PixelPoint{4, 4});
  Expect(ConstrainSquare({10, 10}, {10, 15}) == PixelPoint{15, 15});
  Expect(ConstrainSquare({10, 10}, {10, 10}) == PixelPoint{10, 10});
}

void TestTheEllipseGoesThroughTheEdgeMidpoints() {
  const auto e = EllipseOf({0, 0}, {20, 10});
  Expect(e.center.x == 10.5 && e.center.y == 5.5);
  Expect(e.a == 10 && e.b == 5);
  Expect(std::abs(SignedDistanceToEllipse(e, {20.5, 5.5})) < 1e-9);
  Expect(std::abs(SignedDistanceToEllipse(e, {10.5, 0.5})) < 1e-9);
}

void TestTheEllipseDistanceIsSignedAndExact() {
  const auto e = EllipseOf({0, 0}, {20, 20});
  // A circle of radius 10 about (10.5, 10.5).
  Expect(std::abs(SignedDistanceToEllipse(e, {10.5, 10.5}) + 10) < 1e-6);
  Expect(std::abs(SignedDistanceToEllipse(e, {10.5 + 13, 10.5}) - 3) < 1e-6);
  Expect(std::abs(SignedDistanceToEllipse(e, {10.5 + 3, 10.5 + 4}) + 5) < 1e-6);
  const auto flat = EllipseOf({0, 0}, {20, 0});
  Expect(std::abs(SignedDistanceToEllipse(flat, {10.5, 3.5}) - 3) < 1e-9);
}

void TestAnEllipseOfOneAxisIsAFlatOne() {
  const auto e = EllipseOf({4, 4}, {4, 14});
  Expect(std::abs(SignedDistanceToEllipse(e, {7.5, 9.5}) - 3) < 1e-9);
}

void TestLayingDownRoundsEachChannel() {
  const Rgba under{100, 100, 100, 0};
  const Rgba half = LayDown(Rgb{200, 0, 255}, 0.5, under);
  Expect(half.r == 150 && half.g == 50 && half.b == 178 && half.a == 128);
  Expect((LayDown(Rgb{1, 2, 3}, 1, under) == Rgba{1, 2, 3, 255}));
  Expect((LayDown(Rgb{1, 2, 3}, 0, under) == Rgba{100, 100, 100, 0}));
  Expect(CenterOf({3, 4}).x == 3.5);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestALineVisitsItsEndsAndIsEightConnected();
  TestALineOfOnePointVisitsThatPointOnce();
  TestALineRunsBackwardsToo();
  TestCoverageIsOneWithinTheRadiusAndZeroBeyondItsEdge();
  TestTheDistanceToASegmentIsToItsNearestPoint();
  TestShiftOnALineSnapsToTheNearestOfEightDirections();
  TestShiftOnABoxMakesItASquare();
  TestTheEllipseGoesThroughTheEdgeMidpoints();
  TestTheEllipseDistanceIsSignedAndExact();
  TestAnEllipseOfOneAxisIsAFlatOne();
  TestLayingDownRoundsEachChannel();
  return check_status();
}
