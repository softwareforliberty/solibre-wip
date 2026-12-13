// What the tests of a helper's drop of power read back: the capability sets on
// the /proc/self/status lines of the process that dropped them, and a child
// process to drop them in.
#ifndef SOLIBRE_DISPLAY_TESTS_CAPABILITY_STATUS_H_
#define SOLIBRE_DISPLAY_TESTS_CAPABILITY_STATUS_H_

#include <cstdint>
#include <cstdio>
#include <fstream>
#include <ios>
#include <optional>
#include <sstream>
#include <string>

#include "../../../../tests/support/check.h"
#include "../../../../tests/support/cxx/child_process.h"
#include "helper-common/sys/capabilities.h"

namespace solibre::display::testing {

/// The exit status of a child that cannot be put in the state its test needs.
inline constexpr int kCannotStart = 2;

/// The hexadecimal value on the /proc/self/status line that starts with
/// `field`, or nothing.
inline std::optional<std::uint64_t> StatusValue(const std::string &field) {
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

/// Whether the status line named `field` holds exactly `expected`.
inline bool StatusIs(const std::string &field, std::uint64_t expected) {
  return StatusValue(field) == expected;
}

/// Whether the permitted and effective sets hold exactly `kept` and the
/// bounding, inheritable and ambient sets are empty, as a drop of power
/// leaves them.
inline bool OnlyHolds(std::uint64_t kept) {
  return StatusIs("CapPrm:", kept) && StatusIs("CapEff:", kept) &&
         StatusIs("CapInh:", 0) && StatusIs("CapBnd:", 0) &&
         StatusIs("CapAmb:", 0);
}

/// Whether the process holds `CAP_SETPCAP`, the capability that dropping the
/// bounding set needs.
inline bool HoldsSetPcap() {
  constexpr unsigned kCapSetPcap = 8;
  const std::optional<std::uint64_t> effective = StatusValue("CapEff:");
  return effective && ((*effective >> kCapSetPcap) & 1U) != 0;
}

/// Whether `drop`, which returns non-zero when it fails, and the setting of
/// no_new_privs succeed and then exactly `kept` is held.
template <typename Drop>
bool DropsTo(std::uint64_t kept, Drop drop) {
  if (drop() || SetNoNewPrivs()) {
    return false;
  }
  return OnlyHolds(kept) && StatusValue("NoNewPrivs:") == 1;
}

/// Runs `body` in a child process, which gives 0 for the outcome the design
/// gives, 1 for any other and `kCannotStart` when it cannot start from the
/// state the test needs, which shows nothing and says so.
template <typename Body>
void CheckInChild(Body body) {
  const int status = solibre::testing::RunInChild(body);
  if (status == kCannotStart) {
    std::puts("skipped: the process cannot be put in its state");
    return;
  }
  CHECK(status == 0);
}

}  // namespace solibre::display::testing

#endif  // SOLIBRE_DISPLAY_TESTS_CAPABILITY_STATUS_H_
