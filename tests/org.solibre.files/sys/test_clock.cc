// Covers: desktop R55
//
// Files' clock reads the steady clock in milliseconds: it never goes back and
// it moves with time.
#include "sys/clock.h"

#include <chrono>
#include <cstdint>
#include <thread>

#include "../../support/check.h"
#include "../../support/cxx/expect.h"

// The delays are milliseconds of real time.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::files::SysClock;
using solibre::testing::Expect;

void TestTheTimeNeverGoesBack() {
  SysClock clock;

  const std::int64_t first = clock.NowMs();
  const std::int64_t second = clock.NowMs();

  Expect(second >= first);
}

void TestTheTimeMovesByAtLeastWhatWasSlept() {
  SysClock clock;
  const std::int64_t before = clock.NowMs();

  std::this_thread::sleep_for(std::chrono::milliseconds(30));

  Expect(clock.NowMs() - before >= 30);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestTheTimeNeverGoesBack();
  TestTheTimeMovesByAtLeastWhatWasSlept();
  return check_status();
}
