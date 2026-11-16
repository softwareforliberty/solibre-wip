// A check for the display's C++ tests that costs its caller no branch: a case
// that makes many checks stays under the lint's limit on a function's
// complexity, which CHECK's own branch would count against it.
#ifndef TESTS_ORG_SOLIBRE_DISPLAY_EXPECT_H_
#define TESTS_ORG_SOLIBRE_DISPLAY_EXPECT_H_

#include <cstdio>
#include <source_location>
#include <string>

#include "../support/check.h"

namespace solibre::display::testing {

/// Records a failure naming the caller's line, as CHECK does, and carries on.
inline void Expect(
    bool holds, std::source_location where = std::source_location::current()) {
  if (!holds) {
    std::puts((std::string(where.file_name()) + ":" +
               std::to_string(where.line()) + ": check failed")
                  .c_str());
    check_failures++;
  }
}

}  // namespace solibre::display::testing

#endif  // TESTS_ORG_SOLIBRE_DISPLAY_EXPECT_H_
