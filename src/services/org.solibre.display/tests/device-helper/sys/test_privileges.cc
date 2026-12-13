// Covers: seat-helper-split R2, R5
//
// The device helper's two steps of dropping power, read back from /proc in a
// child process: `KeepOnly({Power::kChown})` leaves `CAP_CHOWN` alone in the
// permitted and effective sets and empties the bounding, inheritable and
// ambient sets, and a second `KeepOnly({})`, which holds no `CAP_SETPCAP`
// any longer, still empties all five, since a capability already out of the
// bounding set is skipped. The case needs `CAP_SETPCAP` to start from; with
// none it shows nothing, and says so.

#include <array>
#include <cstdint>

#include "../../../../../../tests/support/check.h"
#include "../../capability_status.h"
#include "helper-common/sys/capabilities.h"

namespace {

using solibre::display::KeepOnly;
using solibre::display::Power;
using solibre::display::testing::CheckInChild;
using solibre::display::testing::DropsTo;
using solibre::display::testing::HoldsSetPcap;
using solibre::display::testing::kCannotStart;

// CAP_CHOWN, which the helper holds while it makes the runtime folder.
constexpr std::uint64_t kChown = 1U << 0;

int KeepsChownThenNothing() {
  if (!HoldsSetPcap()) {
    return kCannotStart;
  }
  constexpr std::array<Power, 1> kKept{Power::kChown};
  if (!DropsTo(kChown, [&kKept] { return KeepOnly(kKept); })) {
    return 1;
  }
  // The second call holds no CAP_SETPCAP: the bounding set is already empty,
  // so nothing is dropped, and every set ends empty.
  return DropsTo(0, [] { return KeepOnly({}); }) ? 0 : 1;
}

void TestChownAloneThenNothingEmptiesEveryCapabilitySet() {
  CheckInChild(KeepsChownThenNothing);
}

}  // namespace

int main() {
  TestChownAloneThenNothingEmptiesEveryCapabilitySet();
  return check_status();
}
