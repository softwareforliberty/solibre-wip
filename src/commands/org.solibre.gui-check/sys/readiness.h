// Waiting for a descriptor, bounded by a deadline.
#ifndef SOLIBRE_GUI_CHECK_SYS_READINESS_H_
#define SOLIBRE_GUI_CHECK_SYS_READINESS_H_

#include "sys/deadline.h"

namespace solibre::gui_check {

/// Waits until `fd` has something to read or `deadline` passes, going on
/// when a signal interrupts the wait. Gives whether there is something to
/// read: false for a timeout or an error.
[[nodiscard]] bool WaitReadable(int fd, Deadline deadline);

}  // namespace solibre::gui_check

#endif  // SOLIBRE_GUI_CHECK_SYS_READINESS_H_
