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
  Expect(CornerBits({.top_left = true,
                     .top_right = false,
                     .bottom_right = false,
                     .bottom_left = false}) == 1);
  Expect(CornerBits({.top_left = false,
                     .top_right = true,
                     .bottom_right = false,
                     .bottom_left = false}) == 2);
  Expect(CornerBits({.top_left = false,
                     .top_right = false,
                     .bottom_right = true,
                     .bottom_left = false}) == 4);
  Expect(CornerBits({.top_left = false,
                     .top_right = false,
                     .bottom_right = false,
                     .bottom_left = true}) == 8);
  Expect(CornerBits({.top_left = false,
                     .top_right = false,
                     .bottom_right = false,
                     .bottom_left = false}) == 0);
}

void TestEveryEdgeIsOnByDefault() { Expect(EdgeBits(Edges{}) == 15); }

void TestEachEdgeHasItsOwnBit() {
  Expect(
      EdgeBits({.top = true, .right = false, .bottom = false, .left = false}) ==
      1);
  Expect(
      EdgeBits({.top = false, .right = true, .bottom = false, .left = false}) ==
      2);
  Expect(
      EdgeBits({.top = false, .right = false, .bottom = true, .left = false}) ==
      4);
  Expect(
      EdgeBits({.top = false, .right = false, .bottom = false, .left = true}) ==
      8);
  Expect(EdgeBits(
             {.top = false, .right = false, .bottom = false, .left = false}) ==
         0);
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
