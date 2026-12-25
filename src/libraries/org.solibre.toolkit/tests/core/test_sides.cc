// Covers: toolkit-polish R53
//
// The wire's bits for a container's corners and edges.
#include "core/sides.h"

#include "../../../../../tests/support/check.h"
#include "../../../../../tests/support/cxx/expect.h"
#include "solibre/toolkit/types.h"

// The numbers are the wire's bits.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::testing::Expect;
using solibre::toolkit::Corners;
using solibre::toolkit::Edges;
using solibre::toolkit::detail::CornerBits;
using solibre::toolkit::detail::EdgeBits;

void TestEveryCornerIsOnByDefault() { Expect(CornerBits(Corners{}) == 15); }

void TestEachCornerHasItsOwnBit() {
  Expect(CornerBits({true, false, false, false}) == 1);
  Expect(CornerBits({false, true, false, false}) == 2);
  Expect(CornerBits({false, false, true, false}) == 4);
  Expect(CornerBits({false, false, false, true}) == 8);
  Expect(CornerBits({false, false, false, false}) == 0);
}

void TestEveryEdgeIsOnByDefault() { Expect(EdgeBits(Edges{}) == 15); }

void TestEachEdgeHasItsOwnBit() {
  Expect(EdgeBits({true, false, false, false}) == 1);
  Expect(EdgeBits({false, true, false, false}) == 2);
  Expect(EdgeBits({false, false, true, false}) == 4);
  Expect(EdgeBits({false, false, false, true}) == 8);
  Expect(EdgeBits({false, false, false, false}) == 0);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestEveryCornerIsOnByDefault();
  TestEachCornerHasItsOwnBit();
  TestEveryEdgeIsOnByDefault();
  TestEachEdgeHasItsOwnBit();
  return check_status();
}
