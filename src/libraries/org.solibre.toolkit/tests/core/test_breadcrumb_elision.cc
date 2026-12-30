// Covers: toolkit-parts R19
//
// Which segments of a breadcrumb bar are shown: all when they fit the most
// shown, else the first, `…`, then the last most-shown-less-one, by count.
// jscpd:ignore-start (each file names the headers it uses, as the include check
// asks)
#include "core/breadcrumb_elision.h"

#include <cstddef>
#include <vector>

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
// jscpd:ignore-end

// The numbers are counts of segments.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

// jscpd:ignore-start (each test file names the names it uses)
using solibre::testing::Expect;
using solibre::toolkit::detail::BreadcrumbElision;
using solibre::toolkit::detail::BreadcrumbPart;
// jscpd:ignore-end

// A segment's part, and the ellipsis.
BreadcrumbPart Seg(std::size_t index) {
  return {.ellipsis = false, .index = index};
}
BreadcrumbPart Dots() { return {.ellipsis = true, .index = 0}; }

void TestNoSegmentsShowNothing() { Expect(BreadcrumbElision(0, 4).empty()); }

void TestSegmentsThatFitAreAllShown() {
  Expect(BreadcrumbElision(1, 4) == std::vector<BreadcrumbPart>{Seg(0)});
  Expect(BreadcrumbElision(4, 4) ==
         (std::vector<BreadcrumbPart>{Seg(0), Seg(1), Seg(2), Seg(3)}));
}

void TestMoreThanTheMostShownKeepsTheFirstAnEllipsisAndTheLastFewer() {
  // Files' path bar: more than four, the first, `…`, then the last three.
  Expect(BreadcrumbElision(5, 4) ==
         (std::vector<BreadcrumbPart>{Seg(0), Dots(), Seg(2), Seg(3), Seg(4)}));
  Expect(BreadcrumbElision(9, 4) ==
         (std::vector<BreadcrumbPart>{Seg(0), Dots(), Seg(6), Seg(7), Seg(8)}));
}

void TestTheLeastMostShownKeepsTheFirstAndTheLast() {
  Expect(BreadcrumbElision(6, 2) ==
         (std::vector<BreadcrumbPart>{Seg(0), Dots(), Seg(5)}));
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestNoSegmentsShowNothing();
  TestSegmentsThatFitAreAllShown();
  TestMoreThanTheMostShownKeepsTheFirstAnEllipsisAndTheLastFewer();
  TestTheLeastMostShownKeepsTheFirstAndTheLast();
  return check_status();
}
