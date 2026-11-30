// What About Solibre shows of the system, read once (desktop About windows):
// the edition from the kernel command line and the kernel from `uname`.
#ifndef SOLIBRE_DESKTOP_SYS_SYSTEM_INFO_H_
#define SOLIBRE_DESKTOP_SYS_SYSTEM_INFO_H_

#include "core/about_content.h"

namespace solibre::desktop {

/// The system's information: the edition id of the kernel's command line,
/// empty when it names none or can't be read, and the kernel's release and
/// machine from `uname`, empty when it fails.
[[nodiscard]] SystemInfo ReadSystemInfo();

}  // namespace solibre::desktop

#endif  // SOLIBRE_DESKTOP_SYS_SYSTEM_INFO_H_
