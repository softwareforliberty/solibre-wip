// Our libudev as a client uses it: the event devices it lists, and a watcher
// of input hotplug (R28's proof for the non-root identity).
#ifndef SOLIBRE_GUI_CHECK_SYS_UDEV_PROBE_H_
#define SOLIBRE_GUI_CHECK_SYS_UDEV_PROBE_H_

#include <expected>
#include <string>
#include <vector>

#include "core/values.h"

namespace solibre::gui_check {

/// Lists the input event devices through libudev: their devnodes and
/// `ID_INPUT*` properties, in enumeration order.
[[nodiscard]] std::expected<std::vector<ListedDevice>, std::string>
ListEventDevices();

/// Writes the listing of `ListEventDevices` to `report_fd`, one `device`
/// line each (report.h). Gives the process exit status.
[[nodiscard]] int ReportEventDevices(int report_fd);

/// Monitors `input` events and writes the hotplug lines of report.h to
/// `report_fd`: `receiving` once receiving is enabled, `add` for the first
/// event device added, and `remove` once it is removed. Each wait for an event
/// lasts the timeout from the last line it wrote. Gives the process exit
/// status.
[[nodiscard]] int WatchInputHotplug(int report_fd);

}  // namespace solibre::gui_check

#endif  // SOLIBRE_GUI_CHECK_SYS_UDEV_PROBE_H_
