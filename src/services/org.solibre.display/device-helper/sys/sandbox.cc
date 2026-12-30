#include "sys/sandbox.h"

#include <sandbox.h>
#include <sys/prctl.h>

#include <cerrno>
#include <expected>
#include <vector>

#include "sys/allow_list.h"
#include "sys/sandbox_folders.h"

// PR_SET_DUMPABLE comes from <sys/prctl.h>, through <linux/prctl.h> on glibc
// and by itself on musl, which cannot take both headers.
// NOLINTBEGIN(misc-include-cleaner)
namespace solibre::display {

// The helper's main.cc calls it, which the static analysis leaves out.
// cppcheck-suppress unusedFunction
std::expected<void, int> EnterSandbox(const SandboxFolders &folders) {
  // prctl is variadic in its C declaration.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  if (::prctl(PR_SET_DUMPABLE, 0, 0, 0, 0) != 0) {
    return std::unexpected(errno);
  }
  constexpr unsigned int kNode =
      SANDBOX_PATH_READ | SANDBOX_PATH_WRITE | SANDBOX_PATH_DEVICE;
  // A folder missing at the start has no descriptor, and no rule.
  std::vector<sandbox_path_rule> rules;
  for (const sandbox_path_rule &rule :
       {sandbox_path_rule{.fd = folders.dri.Get(), .rights = kNode},
        sandbox_path_rule{.fd = folders.input.Get(), .rights = kNode},
        sandbox_path_rule{.fd = folders.seat.Get(),
                          .rights = SANDBOX_PATH_REMOVE}}) {
    if (rule.fd >= 0) {
      rules.push_back(rule);
    }
  }
  if (const int restricted = sandbox_restrict_paths(rules.data(), rules.size());
      restricted != 0) {
    return std::unexpected(-restricted);
  }
  // jscpd:ignore-start (the worker enters its own allow-list the same way: only
  // a sandbox file may include the sandbox header)
  const int result = sandbox_enter_args(kAllowList.data(), kAllowList.size(),
                                        kArgRules.data(), kArgRules.size());
  if (result != 0) {
    return std::unexpected(-result);
  }
  return {};
  // jscpd:ignore-end
}

}  // namespace solibre::display
// NOLINTEND(misc-include-cleaner)
