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
#include <cstdio>
#include <fstream>
#include <ios>
#include <optional>
#include <sstream>
#include <string>

#include "../../../support/check.h"
#include "../../child_process.h"
#include "helper-common/sys/capabilities.h"

namespace {

using solibre::display::KeepOnly;
using solibre::display::Power;
using solibre::display::RunInChild;
using solibre::display::SetNoNewPrivs;

// CAP_SETPCAP's number: the capability that dropping the bounding set needs.
constexpr unsigned kCapSetPcap = 8;
// CAP_CHOWN, which the helper holds while it makes the runtime folder.
constexpr std::uint64_t kChown = 1U << 0;

// The hexadecimal value on the /proc/self/status line that starts with
// `field`, or nothing.
std::optional<std::uint64_t> StatusValue(const std::string &field) {
  std::ifstream status("/proc/self/status");
  std::string line;
  while (std::getline(status, line)) {
    if (line.starts_with(field)) {
      std::istringstream value(line.substr(field.size()));
      std::uint64_t number = 0;
      value >> std::hex >> number;
      return number;
    }
  }
  return std::nullopt;
}

bool StatusIs(const std::string &field, std::uint64_t expected) {
  return StatusValue(field) == expected;
}

bool EveryOtherSetIsEmpty() {
  return StatusIs("CapInh:", 0) && StatusIs("CapBnd:", 0) &&
         StatusIs("CapAmb:", 0);
}

// The exit status the child gets: 0 for the outcome the design gives, 1 for
// any other, and 2 when the child cannot be put in the state the test needs.
int KeepsChownThenNothing() {
  const std::optional<std::uint64_t> effective = StatusValue("CapEff:");
  if (!effective || ((*effective >> kCapSetPcap) & 1U) == 0) {
    return 2;
  }
  constexpr std::array<Power, 1> kKept{Power::kChown};
  if (KeepOnly(kKept)) {
    return 1;
  }
  const bool chown_only = StatusIs("CapPrm:", kChown) &&
                          StatusIs("CapEff:", kChown) && EveryOtherSetIsEmpty();
  if (!chown_only || SetNoNewPrivs()) {
    return 1;
  }
  // The second call holds no CAP_SETPCAP: the bounding set is already empty,
  // so nothing is dropped, and every set ends empty.
  if (KeepOnly({})) {
    return 1;
  }
  const bool nothing = StatusIs("CapPrm:", 0) && StatusIs("CapEff:", 0) &&
                       EveryOtherSetIsEmpty();
  return nothing && StatusValue("NoNewPrivs:") == 1 ? 0 : 1;
}

void TestChownAloneThenNothingEmptiesEveryCapabilitySet() {
  const int status = RunInChild(KeepsChownThenNothing);
  if (status == 2) {
    std::puts("skipped: the process cannot be put in its state");
    return;
  }
  CHECK(status == 0);
}

}  // namespace

int main() {
  TestChownAloneThenNothingEmptiesEveryCapabilitySet();
  return check_status();
}
