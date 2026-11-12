// The plain values gui-check's core passes around: what the edges report and
// the checks judge.
#ifndef SOLIBRE_GUI_CHECK_CORE_VALUES_H_
#define SOLIBRE_GUI_CHECK_CORE_VALUES_H_

#include <cstdint>
#include <expected>
#include <string>
#include <variant>
#include <vector>

namespace solibre::gui_check {

/// The result of a case: success, or the reason it failed.
using CaseOutcome = std::expected<void, std::string>;

/// An input device as libinput reports it.
struct InputDevice {
  std::string sysname;
  std::string name;
  bool keyboard = false;
  bool pointer = false;
  bool touch = false;
  bool tablet_tool = false;
  bool tablet_pad = false;
  bool gesture = false;
  bool switch_device = false;
};

/// One shaped glyph; positions are in 1/64 pixel.
struct Glyph {
  std::uint32_t id = 0;
  std::uint32_t cluster = 0;
  std::int32_t x_advance = 0;
  std::int32_t y_advance = 0;
  std::int32_t x_offset = 0;
  std::int32_t y_offset = 0;
};

/// An input event device as a libudev client sees it: its node and its
/// `ID_INPUT*` properties, as `NAME=value` words in order.
struct ListedDevice {
  std::string devnode;
  std::vector<std::string> properties;
};

/// What the hotplug watcher reported.
struct HotplugReport {
  bool receiving = false;
  std::string added_syspath;
  std::string added_parent_name;
  bool added_is_keyboard = false;
  std::string removed_syspath;
};

/// A key event libinput gave.
struct KeyEvent {
  std::uint32_t key = 0;
  bool pressed = false;
};

/// What libinput reported besides keys, as core values.
struct DeviceAdded {
  InputDevice device;
};
struct DeviceRemoved {
  std::string name;
};
struct Nothing {};

/// The next thing libinput reported, or `Nothing` when the wait ran out.
using InputEvent = std::variant<DeviceAdded, DeviceRemoved, KeyEvent, Nothing>;

}  // namespace solibre::gui_check

#endif  // SOLIBRE_GUI_CHECK_CORE_VALUES_H_
