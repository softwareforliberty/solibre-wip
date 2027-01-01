// The step an arrow key takes through a radio group
// (controls-state-in-app-part-1 R11).
#ifndef SOLIBRE_TOOLKIT_CORE_RADIO_STEP_H_
#define SOLIBRE_TOOLKIT_CORE_RADIO_STEP_H_

#include <cstddef>
#include <cstdint>
#include <vector>

#include "scene/keysyms.h"

namespace solibre::toolkit::detail {

/// 1 for Down and Right, -1 for Up and Left, and 0 for any other key.
[[nodiscard]] constexpr int RadioStepOf(std::uint32_t keysym) {
  namespace key = display::keysym;
  if (keysym == key::kDown || keysym == key::kRight) {
    return 1;
  }
  return keysym == key::kUp || keysym == key::kLeft ? -1 : 0;
}

/// The option a `step` of 1 or -1 reaches from `selected` among the options
/// `enabled` tells of, wrapping at the ends and passing over those that are
/// not, or `selected` when no other is.
[[nodiscard]] inline std::size_t NextOption(const std::vector<bool> &enabled,
                                            std::size_t selected, int step) {
  const std::size_t count = enabled.size();
  // Stepping by one less than the count, round, is a step back.
  const std::size_t stride = step > 0 ? 1 : count - 1;
  for (std::size_t at = (selected + stride) % count; at != selected;
       at = (at + stride) % count) {
    if (enabled[at]) {
      return at;
    }
  }
  return selected;
}

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_CORE_RADIO_STEP_H_
