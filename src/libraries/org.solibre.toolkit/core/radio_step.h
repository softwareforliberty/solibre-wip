// The step an arrow key takes through a radio group
// (controls-state-in-app-part-1 R11).
#ifndef SOLIBRE_TOOLKIT_CORE_RADIO_STEP_H_
#define SOLIBRE_TOOLKIT_CORE_RADIO_STEP_H_

#include <cstdint>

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

}  // namespace solibre::toolkit::detail

#endif  // SOLIBRE_TOOLKIT_CORE_RADIO_STEP_H_
