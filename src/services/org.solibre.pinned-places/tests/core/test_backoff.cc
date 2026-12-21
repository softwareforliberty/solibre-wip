// Covers: pinned-folders R32
//
// The wait that doubles up to a cap, which the client's reconnect uses.
#include "core/backoff.h"

#include <cstddef>
#include <vector>

#include "../../../../../tests/support/check.h"

// The waits are the spec's, in milliseconds.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::pinned_places::Backoff;

// The next `count` waits, in whole milliseconds, which a double holds exactly.
std::vector<int> Waits(Backoff &backoff, int count) {
  std::vector<int> waits;
  waits.reserve(static_cast<std::size_t>(count));
  for (int i = 0; i < count; ++i) {
    waits.push_back(static_cast<int>(backoff.Next()));
  }
  return waits;
}

void TestTheWaitsStartAtTheFirstAndDoubleUpToTheCap() {
  Backoff backoff(100, 2000);
  CHECK((Waits(backoff, 8) ==
         std::vector<int>{100, 200, 400, 800, 1600, 2000, 2000, 2000}));
}

void TestAResetGoesBackToTheFirstWait() {
  Backoff backoff(100, 2000);
  CHECK((Waits(backoff, 2) == std::vector<int>{100, 200}));
  backoff.Reset();
  CHECK((Waits(backoff, 2) == std::vector<int>{100, 200}));
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestTheWaitsStartAtTheFirstAndDoubleUpToTheCap();
  TestAResetGoesBackToTheFirstWait();
  return check_status();
}
