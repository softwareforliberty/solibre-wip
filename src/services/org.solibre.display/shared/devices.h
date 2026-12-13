// The device facts both display programs use: which devices are screens and
// which are event devices, and the order in which the core tries screens.
// Pure.
#ifndef SOLIBRE_DISPLAY_SHARED_DEVICES_H_
#define SOLIBRE_DISPLAY_SHARED_DEVICES_H_

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace solibre::display {

/// What the helper opens a device as: a screen is taken back by dropping DRM
/// master, an input device by revoking it.
enum class DeviceKind { kScreen, kInput };

/// A DRM primary node: subsystem `drm`, sysname `card` and digits.
bool IsScreenDevice(std::string_view subsystem, std::string_view sysname);

/// An event device: subsystem `input`, sysname `event` and digits.
bool IsEventDevice(std::string_view subsystem, std::string_view sysname);

/// The number in a screen's sysname (`card12` is 12), or nothing for any
/// other sysname. A number too large for an unsigned counts as the largest.
std::optional<unsigned> ScreenNumber(std::string_view sysname);

/// A screen the core may ask the helper for.
struct ScreenDevice {
  std::string sysname;
  std::string devnode;
};

/// The screens in card number order, as R10 has the core try them; anything
/// whose sysname is not a screen's is left out. Screens of the same number
/// keep their order.
std::vector<ScreenDevice> OrderScreens(std::vector<ScreenDevice> screens);

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_SHARED_DEVICES_H_
