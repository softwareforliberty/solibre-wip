// Covers: config-service R16, R40
//
// The wait that doubles up to a cap, which the library's reconnect and the
// service's retries use.
#include "core/backoff.h"

#include <array>

#include "../../../../../tests/support/check.h"

// The waits are the spec's, in milliseconds.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::config::Backoff;

// The next wait is `expected` milliseconds. Whole milliseconds are exact in a
// double, so the comparison is on an integer.
void ExpectNext(Backoff &backoff, int expected) {
  CHECK(static_cast<int>(backoff.Next()) == expected);
}

void TestTheWaitsStartAtTheFirstAndDoubleUpToTheCap() {
  Backoff backoff(100, 2000);
  for (const int expected : std::array{100, 200, 400, 800, 1600, 2000, 2000}) {
    ExpectNext(backoff, expected);
  }
}

void TestAResetGoesBackToTheFirstWait() {
  Backoff backoff(100, 2000);
  ExpectNext(backoff, 100);
  ExpectNext(backoff, 200);
  backoff.Reset();
  ExpectNext(backoff, 100);
  ExpectNext(backoff, 200);
}

void TestAFirstWaitPastTheCapIsHeldAtTheCapAfterwards() {
  Backoff backoff(1000, 600);
  ExpectNext(backoff, 1000);
  ExpectNext(backoff, 600);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestTheWaitsStartAtTheFirstAndDoubleUpToTheCap();
  TestAResetGoesBackToTheFirstWait();
  TestAFirstWaitPastTheCapIsHeldAtTheCapAfterwards();
  return check_status();
}
