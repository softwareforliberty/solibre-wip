// Covers: display-core R8
//
// DropPrivileges in a child process: `no_new_privs` is set and every
// capability set is empty afterwards, read back from /proc. A child without
// CAP_SETPCAP cannot drop the bounding set, and says so.
#include "sys/privileges.h"

#include <sys/wait.h>
#include <unistd.h>

#include <cerrno>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <ios>
#include <optional>
#include <sstream>
#include <string>

#include "../../../support/check.h"

namespace {

using solibre::display::DropPrivileges;

// CAP_SETPCAP's number: the capability that dropping the bounding set needs.
constexpr unsigned kCapSetPcap = 8;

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

// What the child does, as an exit status: 0 for the outcome its capabilities
// make right, 1 for any other.
int ChildChecks() {
  const std::optional<std::uint64_t> effective = StatusValue("CapEff:");
  const bool can_drop = effective && ((*effective >> kCapSetPcap) & 1U) != 0;
  const auto error = DropPrivileges();
  if (!can_drop) {
    return error && error->what == "PR_CAPBSET_DROP" && error->error == EPERM
               ? 0
               : 1;
  }
  const bool all_empty = StatusIs("CapInh:", 0) && StatusIs("CapPrm:", 0) &&
                         StatusIs("CapEff:", 0) && StatusIs("CapBnd:", 0) &&
                         StatusIs("CapAmb:", 0);
  return !error && all_empty && StatusValue("NoNewPrivs:") == 1 ? 0 : 1;
}

void TestTheChildEndsWithNoPrivilegesOrSaysItCannot() {
  const pid_t child = ::fork();
  if (child == 0) {
    ::_exit(ChildChecks());
  }
  int status = 0;
  CHECK(child > 0);
  CHECK(::waitpid(child, &status, 0) == child);
  // The wait macros come from headers behind <sys/wait.h>.
  // NOLINTBEGIN(misc-include-cleaner)
  CHECK(WIFEXITED(status));
  CHECK(WEXITSTATUS(status) == 0);
  // NOLINTEND(misc-include-cleaner)
}

}  // namespace

int main() {
  TestTheChildEndsWithNoPrivilegesOrSaysItCannot();
  return check_status();
}
