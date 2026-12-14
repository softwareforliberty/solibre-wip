// Covers: display-core R46; config-service R53
//
// The monotonic clock the frame times and the timer are read from.
#include "kit/clock.h"

#include <unistd.h>

#include "../../../../../tests/support/check.h"

// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::kit::NowMs;

void TestTimeDoesNotGoBack() {
  const double first = NowMs();
  const double second = NowMs();
  CHECK(second >= first);
}

void TestTimeAdvancesInMilliseconds() {
  const double before = NowMs();
  ::usleep(25000);
  const double elapsed = NowMs() - before;
  CHECK(elapsed >= 24.0);
  CHECK(elapsed < 5000.0);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestTimeDoesNotGoBack();
  TestTimeAdvancesInMilliseconds();
  return check_status();
}
