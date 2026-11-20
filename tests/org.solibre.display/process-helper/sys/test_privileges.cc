// Covers: seat-helper-split R14
//
// The process helper's drop of power, read back from /proc in a child
// process: `KeepOnly({Power::kSetUid, Power::kSetGid})` leaves `CAP_SETUID`
// and `CAP_SETGID` alone in the permitted and effective sets and empties the
// bounding, inheritable and ambient sets. The case needs `CAP_SETPCAP` to
// start from; with none it shows nothing, and says so.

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
// CAP_SETGID and CAP_SETUID, which the helper keeps.
constexpr std::uint64_t kSetGid = 1U << 6;
constexpr std::uint64_t kSetUid = 1U << 7;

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

// The exit status the child gets: 0 for the outcome the design gives, 1 for
// any other, and 2 when the child cannot be put in the state the test needs.
int KeepsSetUidAndSetGidOnly() {
  const std::optional<std::uint64_t> effective = StatusValue("CapEff:");
  if (!effective || ((*effective >> kCapSetPcap) & 1U) == 0) {
    return 2;
  }
  constexpr std::array<Power, 2> kKept{Power::kSetUid, Power::kSetGid};
  if (KeepOnly(kKept) || SetNoNewPrivs()) {
    return 1;
  }
  const std::uint64_t kept = kSetUid | kSetGid;
  const bool only_those = StatusIs("CapPrm:", kept) &&
                          StatusIs("CapEff:", kept) && StatusIs("CapInh:", 0) &&
                          StatusIs("CapBnd:", 0) && StatusIs("CapAmb:", 0);
  return only_those && StatusValue("NoNewPrivs:") == 1 ? 0 : 1;
}

void TestSetUidAndSetGidAloneEmptyEveryOtherCapabilitySet() {
  const int status = RunInChild(KeepsSetUidAndSetGidOnly);
  if (status == 2) {
    std::puts("skipped: the process cannot be put in its state");
    return;
  }
  CHECK(status == 0);
}

}  // namespace

int main() {
  TestSetUidAndSetGidAloneEmptyEveryOtherCapabilitySet();
  return check_status();
}
