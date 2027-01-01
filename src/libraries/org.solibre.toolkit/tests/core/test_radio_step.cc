// Covers: controls-state-in-app-part-1 R11
//
// The step an arrow key takes through a radio group.
#include "core/radio_step.h"

#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "scene/keysyms.h"

namespace {

namespace keysym = solibre::display::keysym;
using solibre::testing::Expect;
using solibre::toolkit::detail::NextOption;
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

void TestAStepGoesToTheNextOrPreviousOptionAndWraps() {
  const std::vector<bool> all{true, true, true};

  Expect(NextOption(all, 0, 1) == 1);
  Expect(NextOption(all, 2, 1) == 0);
  Expect(NextOption(all, 2, -1) == 1);
  Expect(NextOption(all, 0, -1) == 2);
}

void TestAStepPassesOverDisabledOptions() {
  const std::vector<bool> enabled{true, false, false, true};

  Expect(NextOption(enabled, 0, 1) == 3);
  Expect(NextOption(enabled, 3, 1) == 0);
  Expect(NextOption(enabled, 3, -1) == 0);
}

void TestWithNoOtherEnabledOptionAStepStays() {
  Expect(NextOption({true, false, false}, 0, 1) == 0);
  // The selected option may be disabled itself.
  Expect(NextOption({false, false}, 1, -1) == 1);
}

}  // namespace

int main() {
  TestAStepGoesToTheNextOrPreviousOptionAndWraps();
  TestAStepPassesOverDisabledOptions();
  TestWithNoOtherEnabledOptionAStepStays();
  TestDownAndRightStepOnAndUpAndLeftStepBack();
  TestNoOtherKeySteps();
  return check_status();
}
