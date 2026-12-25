// The wire's bits for a container's rounded corners and bordered edges
// (toolkit-polish R53). Pure.
#ifndef SOLIBRE_TOOLKIT_CORE_SIDES_H_
#define SOLIBRE_TOOLKIT_CORE_SIDES_H_

#include <cstdint>

#include <solibre/toolkit/types.h>

namespace solibre::toolkit::detail {

/// The corners as the wire carries them: top-left 1, top-right 2,
/// bottom-right 4, bottom-left 8, each set when the corner is rounded. The
/// toolkit's one statement of this layout.
[[nodiscard]] std::uint8_t CornerBits(const Corners &corners);

/// The edges as the wire carries them: top 1, right 2, bottom 4, left 8,
/// each set when the edge carries the border. The toolkit's one statement of
/// this layout.
[[nodiscard]] std::uint8_t EdgeBits(const Edges &edges);

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_CORE_SIDES_H_
