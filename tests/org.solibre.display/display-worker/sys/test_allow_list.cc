// Covers: scene-workers R21, R56
//
// The worker's allow-list: no call of R21's classes, no `ioctl`, only the
// seal commands for `fcntl`, and every list within the sandbox's limits.
#include "sys/allow_list.h"

#include <fcntl.h>
#include <sandbox.h>
#include <sys/syscall.h>

#include <algorithm>
#include <cstddef>
#include <set>

#include "../../../support/check.h"
#include "../../expect.h"

// The numbers are the kernel's limits on a call's number and errno, and the
// rule's pointer arithmetic reads its listed values.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,cppcoreguidelines-pro-bounds-pointer-arithmetic)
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

void TestNoForbiddenCallIsInTheList() {
  Expect(!kForbidden.empty());
  for (const int call : kForbidden) {
    Expect(!std::ranges::any_of(kAllowList, [call](const sandbox_rule &rule) {
      return rule.syscall == call;
    }));
  }
}

void TestNoIoctlIsAllowedAndItIsForbidden() {
  Expect(!Allows(SYS_ioctl));
  Expect(std::ranges::find(kForbidden, SYS_ioctl) != kForbidden.end());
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

void TestTheWorkersCoreCallsAreAllowed() {
  for (const int call :
       {SYS_recvmsg, SYS_sendmsg, SYS_accept4, SYS_memfd_create, SYS_mmap,
        SYS_epoll_pwait, SYS_ppoll, SYS_exit_group}) {
    Expect(Allows(call));
  }
}

void TestFcntlRunsOnlyWithTheSealCommands() {
  Expect(Allows(SYS_fcntl));
  Expect(kArgRules.size() == 1);
  const sandbox_arg_rule &rule = kArgRules.front();
  Expect(rule.syscall == SYS_fcntl);
  Expect(rule.arg == 1);
  Expect(rule.count == 2);
  const std::set<ArgValue> commands(rule.values, rule.values + rule.count);
  Expect(commands == std::set<ArgValue>{F_GET_SEALS, F_ADD_SEALS});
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
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers,cppcoreguidelines-pro-bounds-pointer-arithmetic)

int main() {
  TestNoForbiddenCallIsInTheList();
  TestNoIoctlIsAllowedAndItIsForbidden();
  TestTheListHoldsEachCallOnceWithinTheSandboxsLimits();
  TestTheWorkersCoreCallsAreAllowed();
  TestFcntlRunsOnlyWithTheSealCommands();
  TestEachArgumentRuleIsWithinTheSandboxsLimitsAndItsCallIsAllowed();
  return check_status();
}
