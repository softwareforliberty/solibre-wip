#include "sys/sandbox.h"

#include <sandbox.h>
#include <sys/prctl.h>

#include <cerrno>
#include <expected>

#include "sys/allow_list.h"

// PR_SET_DUMPABLE comes from <sys/prctl.h>, through <linux/prctl.h> on glibc
// and by itself on musl, which cannot take both headers.
// NOLINTBEGIN(misc-include-cleaner)
namespace solibre::display {

// The worker's main.cc calls it, which the static analysis leaves out as an
// edge.
// cppcheck-suppress unusedFunction
std::expected<void, int> EnterSandbox() {
  // prctl is variadic in its C declaration.
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg,hicpp-vararg)
  if (::prctl(PR_SET_DUMPABLE, 0, 0, 0, 0) != 0) {
    return std::unexpected(errno);
  }
  const int result = sandbox_enter_args(kAllowList.data(), kAllowList.size(),
                                        kArgRules.data(), kArgRules.size());
  if (result != 0) {
    return std::unexpected(-result);
  }
  return {};
}

}  // namespace solibre::display
// NOLINTEND(misc-include-cleaner)
