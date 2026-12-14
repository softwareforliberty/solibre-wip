// Covers: image-editor R11, R13, R14
//
// The picker's color, the hue/saturation area and the palette's swatches.
#include "core/color_model.h"
#include "core/palette_layout.h"

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"

// The numbers are the spec's own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::testing::Expect;
using solibre::toolkit::detail::AreaPixels;
using solibre::toolkit::detail::GridSizeOf;
using solibre::toolkit::detail::HueSaturationAt;
using solibre::toolkit::detail::PickerColor;
using solibre::toolkit::detail::SwatchAt;

void TestTheAcceptanceExampleOfR14() {
  PickerColor c;
  c.SetRgb(255, 128, 0);
  Expect(c.H() == 30 && c.S() == 100 && c.V() == 100);
  c.SetHsv(c.H(), c.S(), 0);
  Expect(c.R() == 0 && c.G() == 0 && c.B() == 0);
  Expect(c.H() == 30 && c.S() == 100);
  c.SetHsv(c.H(), c.S(), 100);
  Expect(c.R() == 255 && c.G() == 128 && c.B() == 0);
}

void TestAnRgbChangeKeepsHueWhileSaturationOrValueIsZero() {
  PickerColor c;
  c.SetHsv(200, 50, 80);
  c.SetRgb(128, 128, 128);
  Expect(c.H() == 200 && c.S() == 0 && c.V() == 50);
  c.SetRgb(0, 0, 0);
  Expect(c.H() == 200 && c.V() == 0);
  c.SetHsv(200, 50, 80);
  c.SetRgb(0, 0, 0);
  Expect(c.S() == 50);
  c.SetRgb(255, 255, 255);
  Expect(c.H() == 200 && c.S() == 0 && c.V() == 100);
}

void TestPrimaryAndSecondaryColorsGiveTheStandardHsv() {
  PickerColor c;
  c.SetRgb(255, 0, 0);
  Expect(c.H() == 0 && c.S() == 100 && c.V() == 100);
  c.SetRgb(0, 255, 0);
  Expect(c.H() == 120);
  c.SetRgb(0, 0, 255);
  Expect(c.H() == 240);
  c.SetRgb(255, 255, 0);
  Expect(c.H() == 60);
  c.SetRgb(255, 0, 255);
  Expect(c.H() == 300);
  c.SetRgb(0, 255, 255);
  Expect(c.H() == 180);
  c.SetRgb(255, 0, 1);
  Expect(c.H() == 360);
}

void TestHsvGivesTheStandardRgbRounded() {
  PickerColor c;
  c.SetHsv(0, 100, 100);
  Expect(c.R() == 255 && c.G() == 0 && c.B() == 0);
  c.SetHsv(360, 100, 100);
  Expect(c.R() == 255 && c.G() == 0 && c.B() == 0);
  c.SetHsv(240, 100, 50);
  Expect(c.R() == 0 && c.G() == 0 && c.B() == 128);
  c.SetHsv(90, 50, 100);
  Expect(c.R() == 191 && c.G() == 255 && c.B() == 128);
  c.SetHsv(400, 200, -5);
  Expect(c.H() == 360 && c.S() == 100 && c.V() == 0);
}

void TestThePointerPlaceGivesHueAndSaturation() {
  Expect(HueSaturationAt(0, 0).hue == 0 && HueSaturationAt(0, 0).saturation == 100);
  Expect(HueSaturationAt(232, 160).hue == 360 && HueSaturationAt(232, 160).saturation == 0);
  Expect(HueSaturationAt(116, 80).hue == 180 && HueSaturationAt(116, 80).saturation == 50);
  Expect(HueSaturationAt(-50, -3).hue == 0 && HueSaturationAt(-50, -3).saturation == 100);
  Expect(HueSaturationAt(900, 900).hue == 360 && HueSaturationAt(900, 900).saturation == 0);
}

void TestTheAreaHasItsSizeAtAScaleAndShowsRedAtTheTopLeft() {
  const auto one = AreaPixels(1);
  Expect(one.size() == 232 * 160);
  Expect(one.front() >> 16 == 255);
  const auto two = AreaPixels(2);
  Expect(two.size() == 232 * 2 * 160 * 2);
  // The bottom is white at value 100 and saturation 0.
  Expect(one.back() == 0xffffff || one.back() == 0xfefefe || (one.back() >> 16) > 250);
}

void TestASwatchIsFoundAtAPlaceAndNotInAGap() {
  Expect(SwatchAt(0, 0, 20, 10) == 0);
  Expect(SwatchAt(15, 15, 20, 10) == 0);
  Expect(!SwatchAt(16, 0, 20, 10).has_value());
  Expect(!SwatchAt(0, 17, 20, 10).has_value());
  Expect(SwatchAt(18, 0, 20, 10) == 1);
  Expect(SwatchAt(18 * 9 + 3, 18 + 3, 20, 10) == 19);
  Expect(!SwatchAt(18 * 9 + 3, 18 * 2 + 3, 20, 10).has_value());
  Expect(!SwatchAt(18 * 10 + 1, 1, 20, 10).has_value());
  Expect(!SwatchAt(-1, 1, 20, 10).has_value());
  Expect(!SwatchAt(5, 5, 20, 0).has_value());
  Expect(!SwatchAt(18 * 5 + 1, 18 + 1, 7, 10).has_value());
}

void TestAGridsSizeCountsSwatchesAndGaps() {
  Expect(GridSizeOf(20, 10).width == 10 * 16 + 9 * 2);
  Expect(GridSizeOf(20, 10).height == 2 * 16 + 2);
  Expect(GridSizeOf(1, 1).width == 16 && GridSizeOf(1, 1).height == 16);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestTheAcceptanceExampleOfR14();
  TestAnRgbChangeKeepsHueWhileSaturationOrValueIsZero();
  TestPrimaryAndSecondaryColorsGiveTheStandardHsv();
  TestHsvGivesTheStandardRgbRounded();
  TestThePointerPlaceGivesHueAndSaturation();
  TestTheAreaHasItsSizeAtAScaleAndShowsRedAtTheTopLeft();
  TestASwatchIsFoundAtAPlaceAndNotInAGap();
  TestAGridsSizeCountsSwatchesAndGaps();
  return check_status();
}
