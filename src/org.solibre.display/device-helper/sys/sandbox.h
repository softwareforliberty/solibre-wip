// Enters the device helper's sandbox (R5, R6).
#ifndef SOLIBRE_DISPLAY_DEVICE_HELPER_SYS_SANDBOX_H_
#define SOLIBRE_DISPLAY_DEVICE_HELPER_SYS_SANDBOX_H_

#include <expected>

#include "sys/sandbox_folders.h"

namespace solibre::display {

/// Makes the process non-dumpable, restricts its paths to R35's (read, write
/// and device `ioctl` beneath `dri/` and `input/`, removing a file from
/// `seat/`; a folder with no descriptor gets no rule), then drops it to
/// `kAllowList` and `kArgRules` through the sandbox bundle. The errno on
/// failure, after which the device helper must not run: it is not confined.
[[nodiscard]] std::expected<void, int> EnterSandbox(
    const SandboxFolders &folders);

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DEVICE_HELPER_SYS_SANDBOX_H_
