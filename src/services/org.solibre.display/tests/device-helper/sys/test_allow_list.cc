// Covers: seat-helper-split R5, R6
//
// The device helper's allow-list: no call of R6's classes (and none of the
// calls that trace a process or take its descriptors), `ioctl` only with the
// two take-back requests, and every list within the sandbox's limits.
#include "sys/allow_list.h"

#include <drm/drm.h>
#include <linux/input.h>
#include <sys/syscall.h>

#include <set>

#include "../../../../../../tests/support/check.h"
#include "../../../../../../tests/support/cxx/expect.h"
#include "../../allow_list_checks.h"

// The request numbers are the kernel's, with C-style casts.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,cppcoreguidelines-pro-type-cstyle-cast,hicpp-signed-bitwise)
namespace {

using solibre::display::ArgValue;
using solibre::display::kAllowList;
using solibre::display::kArgRules;
using solibre::display::kForbidden;
using solibre::display::testing::Allows;
using solibre::display::testing::Forbids;
using solibre::testing::Expect;

void TestEachClassR6NamesIsForbidden() {
  for (const int call :
       {SYS_kill, SYS_tkill, SYS_tgkill, SYS_pidfd_send_signal,
        SYS_rt_sigqueueinfo, SYS_rt_tgsigqueueinfo, SYS_fchown, SYS_fchownat,
        SYS_fchmod, SYS_fchmodat, SYS_fchmodat2, SYS_clone, SYS_clone3,
        SYS_execve, SYS_execveat, SYS_ptrace, SYS_process_vm_readv,
        SYS_process_vm_writev, SYS_pidfd_getfd}) {
    Expect(Forbids(kForbidden, call));
    Expect(!Allows(kAllowList, call));
  }
#ifdef SYS_fork
  Expect(Forbids(kForbidden, SYS_fork) && !Allows(kAllowList, SYS_fork));
#endif
#ifdef SYS_chown
  Expect(Forbids(kForbidden, SYS_chown) && !Allows(kAllowList, SYS_chown));
#endif
}

void TestTheLoopsLookupsAndTakeBacksCallsAreAllowed() {
  for (const int call :
       {SYS_read,       SYS_write,      SYS_close,      SYS_ppoll,
        SYS_listen,     SYS_accept4,    SYS_getsockopt, SYS_recvmsg,
        SYS_sendmsg,    SYS_shutdown,   SYS_openat,     SYS_openat2,
        SYS_newfstatat, SYS_fstat,      SYS_readlinkat, SYS_unlinkat,
        SYS_ioctl,      SYS_exit_group, SYS_brk,        SYS_mmap}) {
    Expect(Allows(kAllowList, call));
  }
}

void TestUnlinkIsAllowedWhereMuslUsesIt() {
#ifdef SYS_unlink
  Expect(Allows(kAllowList, SYS_unlink));
#endif
}

void TestIoctlRunsOnlyWithTheTwoTakeBackRequests() {
  Expect(Allows(kAllowList, SYS_ioctl));
  const auto requests =
      solibre::display::testing::OnlyRuleValues(kArgRules, SYS_ioctl, 1, 2);
  Expect(requests ==
         std::set<ArgValue>{static_cast<ArgValue>(EVIOCREVOKE),
                            static_cast<ArgValue>(DRM_IOCTL_DROP_MASTER)});
}

void TestEachArgumentRuleIsWithinTheSandboxsLimitsAndItsCallIsAllowed() {
  solibre::display::testing::
      ExpectEachArgumentRuleIsWithinTheLimitsAndItsCallIsAllowed(kArgRules,
                                                                 kAllowList);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,cppcoreguidelines-pro-type-cstyle-cast,hicpp-signed-bitwise)

int main() {
  solibre::display::testing::ExpectNoForbiddenCallIsInTheList(kAllowList,
                                                              kForbidden);
  TestEachClassR6NamesIsForbidden();
  solibre::display::testing::ExpectEachCallOnceWithinTheSandboxsLimits(
      kAllowList);
  TestTheLoopsLookupsAndTakeBacksCallsAreAllowed();
  TestUnlinkIsAllowedWhereMuslUsesIt();
  TestIoctlRunsOnlyWithTheTwoTakeBackRequests();
  TestEachArgumentRuleIsWithinTheSandboxsLimitsAndItsCallIsAllowed();
  return check_status();
}
