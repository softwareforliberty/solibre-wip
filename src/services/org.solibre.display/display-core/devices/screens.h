// The screen devices, listed through our libudev (R10).
#ifndef SOLIBRE_DISPLAY_DISPLAY_CORE_DEVICES_SCREENS_H_
#define SOLIBRE_DISPLAY_DISPLAY_CORE_DEVICES_SCREENS_H_

#include <expected>
#include <string>
#include <vector>

#include "shared/devices.h"

namespace solibre::display {

/// The DRM primary nodes of the system, in card number order, or what failed.
/// Gathers the `(sysname, devnode)` pairs and leaves the choosing and the
/// order to `shared/devices.h`.
std::expected<std::vector<ScreenDevice>, std::string> ListScreens();

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_CORE_DEVICES_SCREENS_H_
