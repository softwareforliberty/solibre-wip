#include "sides.h"

#include <array>
#include <cstddef>
#include <cstdint>

#include <solibre/toolkit/types.h>

namespace solibre::toolkit::detail {

namespace {

// The four flags in the wire's order, the first as bit 0.
std::uint8_t Bits(const std::array<bool, 4> &flags) {
  unsigned bits = 0;
  for (std::size_t bit = 0; bit < flags.size(); ++bit) {
    if (flags.at(bit)) {
      bits |= 1U << bit;
    }
  }
  return static_cast<std::uint8_t>(bits);
}

}  // namespace

std::uint8_t CornerBits(const Corners &corners) {
  return Bits({corners.top_left, corners.top_right, corners.bottom_right,
               corners.bottom_left});
}

std::uint8_t EdgeBits(const Edges &edges) {
  return Bits({edges.top, edges.right, edges.bottom, edges.left});
}

}  // namespace solibre::toolkit::detail
