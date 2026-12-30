// The apps the display core's tests find: a bundle's record whose id, entry,
// folder and path all spell one word, so a case names only that word.
#ifndef TESTS_DISPLAY_CORE_CORE_FOUND_APP_FAKES_H_
#define TESTS_DISPLAY_CORE_CORE_FOUND_APP_FAKES_H_

#include <string>

#include "core/found_apps.h"

namespace solibre::display::testing {

/// The app `org.a.<word>` named `name`, run by the entry `<word>` from the
/// bundle `/p/<word>.app`, with `icon` (empty for none) and no `opens`.
[[nodiscard]] inline FoundApp FoundAppOf(const std::string &word,
                                         const std::string &name,
                                         const std::string &icon = "") {
  return FoundApp{.id = "org.a." + word,
                  .name = name,
                  .entry = word,
                  .icon = icon,
                  .root = {},
                  .folder = word + ".app",
                  .path = "/p/" + word + ".app",
                  .opens = {}};
}

}  // namespace solibre::display::testing

#endif  // TESTS_DISPLAY_CORE_CORE_FOUND_APP_FAKES_H_
