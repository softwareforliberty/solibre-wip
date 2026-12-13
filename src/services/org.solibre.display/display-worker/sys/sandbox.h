// Enters the worker's sandbox (R21).
#ifndef SOLIBRE_DISPLAY_DISPLAY_WORKER_SYS_SANDBOX_H_
#define SOLIBRE_DISPLAY_DISPLAY_WORKER_SYS_SANDBOX_H_

#include <expected>

namespace solibre::display {

/// Makes the process non-dumpable, then drops it to `kAllowList` and
/// `kArgRules` through the sandbox bundle. The errno on failure, after which
/// the worker must not run: it is not confined.
[[nodiscard]] std::expected<void, int> EnterSandbox();

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_WORKER_SYS_SANDBOX_H_
