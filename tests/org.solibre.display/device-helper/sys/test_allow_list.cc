// Covers: seat-helper-split R5, R6
//
// The device helper's allow-list: no call of R6's classes (and none of the
// calls that trace a process or take its descriptors), `ioctl` only with the
// two take-back requests, and every list within the sandbox's limits.
#include "sys/allow_list.h"

#include <drm/drm.h>
#include <linux/input.h>
#include <sandbox.h>
#include <sys/syscall.h>

#include <algorithm>
#include <cstddef>
#include <set>

#include "../../../support/check.h"
#include "../../expect.h"

// The numbers are the kernel's limits on a call's number and errno, and the
// rule's pointer arithmetic reads its listed values.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,cppcoreguidelines-pro-bounds-pointer-arithmetic,cppcoreguidelines-pro-type-cstyle-cast,hicpp-signed-bitwise)
namespace {

using solibre::display::ArgValue;
using solibre::display::kAllowList;
using solibre::display::kArgRules;
using solibre::display::kForbidden;
using solibre::display::testing::Expect;

bool Allows(int call) {
  return std::ranges::any_of(kAllowList, [call](const sandbox_rule &rule) {
    return rule.syscall == call && rule.err == 0;
  });
}

bool Forbids(int call) {
  return std::ranges::find(kForbidden, call) != kForbidden.end();
}

void TestNoForbiddenCallIsInTheList() {
  Expect(!kForbidden.empty());
  for (const int call : kForbidden) {
    Expect(!std::ranges::any_of(kAllowList, [call](const sandbox_rule &rule) {
      return rule.syscall == call;
    }));
  }
}

void TestEachClassR6NamesIsForbidden() {
  for (const int call :
       {SYS_kill, SYS_tkill, SYS_tgkill, SYS_pidfd_send_signal,
        SYS_rt_sigqueueinfo, SYS_rt_tgsigqueueinfo, SYS_fchown, SYS_fchownat,
        SYS_fchmod, SYS_fchmodat, SYS_fchmodat2, SYS_clone, SYS_clone3,
        SYS_execve, SYS_execveat, SYS_ptrace, SYS_process_vm_readv,
        SYS_process_vm_writev, SYS_pidfd_getfd}) {
    Expect(Forbids(call));
    Expect(!Allows(call));
  }
#ifdef SYS_fork
  Expect(Forbids(SYS_fork) && !Allows(SYS_fork));
#endif
#ifdef SYS_chown
  Expect(Forbids(SYS_chown) && !Allows(SYS_chown));
#endif
}

void TestTheListHoldsEachCallOnceWithinTheSandboxsLimits() {
  Expect(!kAllowList.empty());
  Expect(kAllowList.size() <= SANDBOX_MAX_RULES);
  std::set<int> seen;
  for (const sandbox_rule &rule : kAllowList) {
    Expect(rule.syscall >= 0 && rule.syscall <= 4095);
    Expect(rule.err == 0 || (rule.err >= 1 && rule.err <= 4095));
    Expect(seen.insert(rule.syscall).second);
  }
}

void TestTheLoopsLookupsAndTakeBacksCallsAreAllowed() {
  for (const int call :
       {SYS_read,       SYS_write,      SYS_close,      SYS_ppoll,
        SYS_listen,     SYS_accept4,    SYS_getsockopt, SYS_recvmsg,
        SYS_sendmsg,    SYS_shutdown,   SYS_openat,     SYS_openat2,
        SYS_newfstatat, SYS_fstat,      SYS_readlinkat, SYS_unlinkat,
        SYS_ioctl,      SYS_exit_group, SYS_brk,        SYS_mmap}) {
    Expect(Allows(call));
  }
}

void TestUnlinkIsAllowedWhereMuslUsesIt() {
#ifdef SYS_unlink
  Expect(Allows(SYS_unlink));
#endif
}

void TestIoctlRunsOnlyWithTheTwoTakeBackRequests() {
  Expect(Allows(SYS_ioctl));
  Expect(kArgRules.size() == 1);
  const sandbox_arg_rule &rule = kArgRules.front();
  Expect(rule.syscall == SYS_ioctl);
  Expect(rule.arg == 1);
  Expect(rule.count == 2);
  const std::set<ArgValue> requests(rule.values, rule.values + rule.count);
  Expect(requests ==
         std::set<ArgValue>{static_cast<ArgValue>(EVIOCREVOKE),
                            static_cast<ArgValue>(DRM_IOCTL_DROP_MASTER)});
}

void TestEachArgumentRuleIsWithinTheSandboxsLimitsAndItsCallIsAllowed() {
  Expect(kArgRules.size() <= SANDBOX_MAX_ARG_RULES);
  std::set<int> seen;
  for (const sandbox_arg_rule &rule : kArgRules) {
    Expect(rule.arg < SANDBOX_MAX_ARGS);
    Expect(rule.count >= 1 && rule.count <= SANDBOX_MAX_ARG_VALUES);
    Expect(rule.values != nullptr);
    Expect(Allows(rule.syscall));
    Expect(seen.insert(rule.syscall).second);
  }
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,cppcoreguidelines-pro-bounds-pointer-arithmetic,cppcoreguidelines-pro-type-cstyle-cast,hicpp-signed-bitwise)

int main() {
  TestNoForbiddenCallIsInTheList();
  TestEachClassR6NamesIsForbidden();
  TestTheListHoldsEachCallOnceWithinTheSandboxsLimits();
  TestTheLoopsLookupsAndTakeBacksCallsAreAllowed();
  TestUnlinkIsAllowedWhereMuslUsesIt();
  TestIoctlRunsOnlyWithTheTwoTakeBackRequests();
  TestEachArgumentRuleIsWithinTheSandboxsLimitsAndItsCallIsAllowed();
  return check_status();
}
