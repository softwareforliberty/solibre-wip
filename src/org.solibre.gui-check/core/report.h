// The lines a child process sends its parent over a pipe: a device listing
// and a hotplug report.
#ifndef SOLIBRE_GUI_CHECK_CORE_REPORT_H_
#define SOLIBRE_GUI_CHECK_CORE_REPORT_H_

#include <expected>
#include <string>
#include <string_view>

#include "values.h"

namespace solibre::gui_check {

/// `device <devnode> <NAME=value>...`: one device of a listing.
[[nodiscard]] std::string FormatListedDevice(const ListedDevice &device);

/// Reads a line `FormatListedDevice` wrote; gives the reason when it is none.
[[nodiscard]] std::expected<ListedDevice, std::string> ParseListedDevice(
    std::string_view line);

/// The hotplug lines a watcher sends: `receiving`, `add <syspath> <0|1>
/// <parent name>` (1 for a keyboard) and `remove <syspath>`.
[[nodiscard]] std::string FormatReceiving();
[[nodiscard]] std::string FormatAdd(std::string_view syspath, bool keyboard,
                                    std::string_view parent_name);
[[nodiscard]] std::string FormatRemove(std::string_view syspath);

/// Records one hotplug line in `report`. Gives false, changing nothing, for a
/// line that is none of the three.
[[nodiscard]] bool ApplyHotplugLine(std::string_view line,
                                    HotplugReport &report);

}  // namespace solibre::gui_check

#endif  // SOLIBRE_GUI_CHECK_CORE_REPORT_H_
