// A key pressed in the first window, as the worker sends it, for the tests of
// the keys that move the focus among a list's rows.
#ifndef TESTS_ORG_SOLIBRE_TOOLKIT_API_KEY_DOWN_H_
#define TESTS_ORG_SOLIBRE_TOOLKIT_API_KEY_DOWN_H_

#include <cstdint>

#include "../fake_platform.h"
#include "harness.h"
#include "protocol/app.h"

namespace solibre::toolkit::testing {

/// The key `keysym` pressed, with no text and no modifier, in window 1 while
/// the focus is on the node `focus`: one wait's messages.
inline Batch KeyDownOn(std::uint32_t keysym, std::uint32_t focus) {
  return Messages(
      display::protocol::app::Key{.window = 1,
                                  .keysym = keysym,
                                  .text = "",
                                  .pressed = true,
                                  .repeat = false,
                                  .modifiers = 0,
                                  .focus = static_cast<std::int32_t>(focus)});
}

}  // namespace solibre::toolkit::testing

#endif  // TESTS_ORG_SOLIBRE_TOOLKIT_API_KEY_DOWN_H_
