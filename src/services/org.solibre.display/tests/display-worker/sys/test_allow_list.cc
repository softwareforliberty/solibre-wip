// Covers: scene-workers R21, R56
//
// The worker's allow-list: no call of R21's classes, no `ioctl`, only the
// seal commands for `fcntl`, and every list within the sandbox's limits.
#include "sys/allow_list.h"

#include <fcntl.h>
#include <sys/syscall.h>

#include <set>

#include "../../../../../../tests/support/check.h"
#include "../../../../../../tests/support/cxx/expect.h"
#include "../../allow_list_checks.h"

// The call numbers are the kernel's.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::kAllowList;
using solibre::display::kArgRules;
using solibre::display::testing::Allows;
using solibre::testing::Expect;

void TestNoIoctlIsAllowedAndItIsForbidden() {
  Expect(!Allows(kAllowList, SYS_ioctl));
  Expect(solibre::display::testing::Forbids(solibre::display::kForbidden,
                                            SYS_ioctl));
}

void TestTheWorkersCoreCallsAreAllowed() {
  for (const int call :
       {SYS_recvmsg, SYS_sendmsg, SYS_accept4, SYS_memfd_create, SYS_mmap,
        SYS_epoll_pwait, SYS_ppoll, SYS_exit_group}) {
    Expect(Allows(kAllowList, call));
  }
}

void TestFcntlRunsOnlyWithTheSealCommands() {
  Expect(Allows(kAllowList, SYS_fcntl));
  const auto commands =
      solibre::display::testing::OnlyRuleValues(kArgRules, SYS_fcntl, 1, 2);
  Expect(commands ==
         std::set<solibre::display::ArgValue>{F_GET_SEALS, F_ADD_SEALS});
}

void TestEachArgumentRuleIsWithinTheSandboxsLimitsAndItsCallIsAllowed() {
  solibre::display::testing::
      ExpectEachArgumentRuleIsWithinTheLimitsAndItsCallIsAllowed(kArgRules,
                                                                 kAllowList);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  solibre::display::testing::ExpectNoForbiddenCallIsInTheList(
      kAllowList, solibre::display::kForbidden);
  TestNoIoctlIsAllowedAndItIsForbidden();
  solibre::display::testing::ExpectEachCallOnceWithinTheSandboxsLimits(
      kAllowList);
  TestTheWorkersCoreCallsAreAllowed();
  TestFcntlRunsOnlyWithTheSealCommands();
  TestEachArgumentRuleIsWithinTheSandboxsLimitsAndItsCallIsAllowed();
  return check_status();
}
