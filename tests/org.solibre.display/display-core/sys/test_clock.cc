// Covers: display-core R30
//
// The monotonic clock the frame times and the timer are read from.
#include "sys/clock.h"

#include <unistd.h>

#include "../../../support/check.h"

// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::NowMs;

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
