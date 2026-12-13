// Covers: seat-helper-split R14
//
// The process helper's drop of power, read back from /proc in a child
// process: `KeepOnly({Power::kSetUid, Power::kSetGid})` leaves `CAP_SETUID`
// and `CAP_SETGID` alone in the permitted and effective sets and empties the
// bounding, inheritable and ambient sets. The case needs `CAP_SETPCAP` to
// start from; with none it shows nothing, and says so.

#include <array>
#include <cstdint>

#include "../../../../../../tests/support/check.h"
#include "../../capability_status.h"
#include "helper-common/sys/capabilities.h"

namespace {

using solibre::display::testing::CheckInChild;
using solibre::display::testing::DropsTo;

// CAP_SETGID and CAP_SETUID, which the helper keeps.
constexpr std::uint64_t kSetGid = 1U << 6;
constexpr std::uint64_t kSetUid = 1U << 7;

int KeepsSetUidAndSetGidOnly() {
  if (!solibre::display::testing::HoldsSetPcap()) {
    return solibre::display::testing::kCannotStart;
  }
  constexpr std::array<solibre::display::Power, 2> kKept{
      solibre::display::Power::kSetUid, solibre::display::Power::kSetGid};
  return DropsTo(kSetUid | kSetGid,
                 [&kKept] { return solibre::display::KeepOnly(kKept); })
             ? 0
             : 1;
}

void TestSetUidAndSetGidAloneEmptyEveryOtherCapabilitySet() {
  CheckInChild(KeepsSetUidAndSetGidOnly);
}

}  // namespace

int main() {
  TestSetUidAndSetGidAloneEmptyEveryOtherCapabilitySet();
  return check_status();
}
