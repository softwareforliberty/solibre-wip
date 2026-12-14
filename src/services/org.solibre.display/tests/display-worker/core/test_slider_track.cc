// Covers: image-editor R4
//
// A slider's track: the value under a place by R4's formula, the keys, and the
// knob's place, the knob's center running from 8 units in to 8 from the end.
#include "core/slider_track.h"

#include <cstdint>
#include <optional>

#include "../../../../../../tests/support/check.h"
#include "../../../../../../tests/support/cxx/expect.h"
#include "core/keysyms.h"

// The numbers are the cases' places and values.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::SliderKeyValue;
using solibre::display::SliderKnobPlace;
using solibre::display::SliderValueAt;
using solibre::testing::Expect;
namespace keysym = solibre::display::keysym;

void TestTheEndsOfTheTrackAreMinAndMax() {
  // 160 across: the center runs from 8 to 152.
  Expect(SliderValueAt(8, 160, 0, 100) == 0);
  Expect(SliderValueAt(152, 160, 0, 100) == 100);
  Expect(SliderValueAt(80, 160, 0, 100) == 50);
}

void TestAPlaceBeyondTheEndsIsClamped() {
  Expect(SliderValueAt(-40, 160, 0, 100) == 0);
  Expect(SliderValueAt(0, 160, 0, 100) == 0);
  Expect(SliderValueAt(900, 160, 0, 100) == 100);
}

void TestTheValueIsRoundedHalvesUp() {
  // 144 units over 0..9 is 16 units a step; 8 + 8 is half a step.
  Expect(SliderValueAt(16, 160, 0, 9) == 1);
  Expect(SliderValueAt(15.9, 160, 0, 9) == 0);
}

void TestARangeBelowZeroWorks() {
  Expect(SliderValueAt(8, 160, -50, 50) == -50);
  Expect(SliderValueAt(80, 160, -50, 50) == 0);
  Expect(SliderValueAt(152, 160, -50, 50) == 50);
  Expect(SliderValueAt(0, 160, -32768, 32767) == -32768);
}

void TestASliderNoWiderThanTheKnobIsAtMin() {
  Expect(SliderValueAt(8, 16, 3, 9) == 3);
  Expect(SliderValueAt(100, 10, 3, 9) == 3);
}

void TestTheKnobIsWhereTheValueIs() {
  Expect(SliderKnobPlace(0, 160, 0, 100) == 8);
  Expect(SliderKnobPlace(100, 160, 0, 100) == 152);
  Expect(SliderKnobPlace(50, 160, 0, 100) == 80);
  Expect(SliderKnobPlace(-5, 160, 0, 100) == 8);
  Expect(SliderKnobPlace(500, 160, 0, 100) == 152);
  Expect(SliderKnobPlace(7, 8, 0, 100) == 8);
}

void TestTheKnobIsUnderTheValueItGives() {
  for (int value = 0; value <= 100; ++value) {
    Expect(SliderValueAt(SliderKnobPlace(value, 200, 0, 100), 200, 0, 100) ==
           value);
  }
}

void TestLeftAndDownLowerAndRightAndUpRaiseByOne() {
  Expect(SliderKeyValue(keysym::kLeft, 5, 0, 10) == 4);
  Expect(SliderKeyValue(keysym::kDown, 5, 0, 10) == 4);
  Expect(SliderKeyValue(keysym::kRight, 5, 0, 10) == 6);
  Expect(SliderKeyValue(keysym::kUp, 5, 0, 10) == 6);
}

void TestTheKeysStopAtTheEnds() {
  Expect(SliderKeyValue(keysym::kLeft, 0, 0, 10) == 0);
  Expect(SliderKeyValue(keysym::kRight, 10, 0, 10) == 10);
}

void TestHomeAndEndSetMinAndMax() {
  Expect(SliderKeyValue(keysym::kHome, 5, -3, 10) == -3);
  Expect(SliderKeyValue(keysym::kEnd, 5, -3, 10) == 10);
}

void TestAnotherKeyMakesNoValue() {
  Expect(SliderKeyValue(keysym::kTab, 5, 0, 10) == std::nullopt);
  Expect(SliderKeyValue(keysym::kPageUp, 5, 0, 10) == std::nullopt);
  Expect(SliderKeyValue(keysym::kSpace, 5, 0, 10) == std::nullopt);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestTheEndsOfTheTrackAreMinAndMax();
  TestAPlaceBeyondTheEndsIsClamped();
  TestTheValueIsRoundedHalvesUp();
  TestARangeBelowZeroWorks();
  TestASliderNoWiderThanTheKnobIsAtMin();
  TestTheKnobIsWhereTheValueIs();
  TestTheKnobIsUnderTheValueItGives();
  TestLeftAndDownLowerAndRightAndUpRaiseByOne();
  TestTheKeysStopAtTheEnds();
  TestHomeAndEndSetMinAndMax();
  TestAnotherKeyMakesNoValue();
  return check_status();
}
