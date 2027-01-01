// Covers: controls-state-in-app-part-1 R11
//
// The step an arrow key takes through a radio group.
#include "core/radio_step.h"

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "scene/keysyms.h"

namespace {

namespace keysym = solibre::display::keysym;
using solibre::testing::Expect;
using solibre::toolkit::detail::RadioStepOf;

void TestDownAndRightStepOnAndUpAndLeftStepBack() {
  Expect(RadioStepOf(keysym::kDown) == 1);
  Expect(RadioStepOf(keysym::kRight) == 1);
  Expect(RadioStepOf(keysym::kUp) == -1);
  Expect(RadioStepOf(keysym::kLeft) == -1);
}

void TestNoOtherKeySteps() {
  Expect(RadioStepOf(keysym::kSpace) == 0);
  Expect(RadioStepOf(keysym::kTab) == 0);
  Expect(RadioStepOf(keysym::kHome) == 0);
}

}  // namespace

int main() {
  TestDownAndRightStepOnAndUpAndLeftStepBack();
  TestNoOtherKeySteps();
  return check_status();
}
