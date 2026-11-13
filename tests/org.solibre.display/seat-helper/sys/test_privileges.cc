// Covers: display-core R8
//
// DropPrivileges in a child process, read back from /proc. With CAP_SETPCAP
// every capability set is empty afterwards and `no_new_privs` is set. Without
// it the bounding set cannot be dropped: the call says so, `no_new_privs` was
// set before that, and the bounding set is as it was.
#include "sys/privileges.h"

#include <linux/capability.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <unistd.h>

#include <array>
#include <cerrno>
#include <cstdint>
#include <cstdio>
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

// Gives up CAP_SETPCAP in the effective set, as a process without it has.
// False when the process cannot.
bool GiveUpSetPcap() {
  __user_cap_header_struct header{};
  header.version = _LINUX_CAPABILITY_VERSION_3;
  std::array<__user_cap_data_struct, _LINUX_CAPABILITY_U32S_3> data{};
  // syscall is variadic in its C declaration.
  // NOLINTBEGIN(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  if (::syscall(SYS_capget, &header, data.data()) != 0) {
    return false;
  }
  data[0].effective &= ~(1U << kCapSetPcap);
  return ::syscall(SYS_capset, &header, data.data()) == 0;
  // NOLINTEND(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
}

// The exit status the child gets: 0 for the outcome its capabilities make
// right, 1 for any other, and 2 when the child cannot be put in the state the
// test needs.
int WithSetPcapChecks() {
  const std::optional<std::uint64_t> effective = StatusValue("CapEff:");
  if (!effective || ((*effective >> kCapSetPcap) & 1U) == 0) {
    return 2;
  }
  const auto error = DropPrivileges();
  const bool all_empty = StatusIs("CapInh:", 0) && StatusIs("CapPrm:", 0) &&
                         StatusIs("CapEff:", 0) && StatusIs("CapBnd:", 0) &&
                         StatusIs("CapAmb:", 0);
  return !error && all_empty && StatusValue("NoNewPrivs:") == 1 ? 0 : 1;
}

int WithoutSetPcapChecks() {
  const std::optional<std::uint64_t> before = StatusValue("CapBnd:");
  if (!GiveUpSetPcap()) {
    return 2;
  }
  const auto error = DropPrivileges();
  const bool refused =
      error && error->what == "PR_CAPBSET_DROP" && error->error == EPERM;
  return refused && StatusValue("NoNewPrivs:") == 1 &&
                 StatusValue("CapBnd:") == before
             ? 0
             : 1;
}

// Runs the checks in a child and gives its exit status.
int RunInChild(int (*checks)()) {
  const pid_t child = ::fork();
  if (child == 0) {
    ::_exit(checks());
  }
  int status = 0;
  CHECK(child > 0);
  CHECK(::waitpid(child, &status, 0) == child);
  // The wait macros come from headers behind <sys/wait.h>.
  // NOLINTBEGIN(misc-include-cleaner)
  CHECK(WIFEXITED(status));
  return WEXITSTATUS(status);
  // NOLINTEND(misc-include-cleaner)
}

// The capabilities the test run has decide which of the two cases it can
// show, so a case it cannot shows nothing, and says so.
void ExpectOutcome(const char *name, int status) {
  if (status == 2) {
    std::puts((std::string("skipped ") + name +
               ": the process cannot be put in its state")
                  .c_str());
    return;
  }
  CHECK(status == 0);
}

void TestWithSetPcapEveryCapabilitySetIsEmptyAndNoNewPrivsIsSet() {
  ExpectOutcome("with CAP_SETPCAP", RunInChild(WithSetPcapChecks));
}

void TestWithoutSetPcapTheBoundingSetStaysAndNoNewPrivsWasSet() {
  ExpectOutcome("without CAP_SETPCAP", RunInChild(WithoutSetPcapChecks));
}

}  // namespace

int main() {
  TestWithSetPcapEveryCapabilitySetIsEmptyAndNoNewPrivsIsSet();
  TestWithoutSetPcapTheBoundingSetStaysAndNoNewPrivsWasSet();
  return check_status();
}
