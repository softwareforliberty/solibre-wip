// A check for the C++ tests that costs its caller no branch (a case that makes
// many checks stays under the lint's limit on a function's complexity, which
// CHECK's own branch would count against it), and one that says what it was
// about when it fails.
#ifndef SOLIBRE_TESTS_SUPPORT_EXPECT_H_
#define SOLIBRE_TESTS_SUPPORT_EXPECT_H_

#include <cstdio>
#include <source_location>
#include <string>

#include "../check.h"

namespace solibre::testing {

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

/// Records a failed check, and prints `what` beside it.
inline void Expect(bool holds, const std::string &what) {
  CHECK(holds);
  if (!holds) {
    std::fputs(what.c_str(), stderr);
    std::fputc('\n', stderr);
  }
}

}  // namespace solibre::testing

#endif  // SOLIBRE_TESTS_SUPPORT_EXPECT_H_
