// A libinput context on our libudev, on seat0 (R29).
#ifndef SOLIBRE_GUI_CHECK_SYS_LIBINPUT_SESSION_H_
#define SOLIBRE_GUI_CHECK_SYS_LIBINPUT_SESSION_H_

#include <expected>
#include <memory>
#include <string>
#include <variant>
#include <vector>

#include "core/values.h"
#include "sys/deadline.h"

struct libinput;
struct udev;

namespace solibre::gui_check {

/// What libinput reported, as core values.
struct DeviceAdded {
  InputDevice device;
};
struct DeviceRemoved {
  std::string name;
};
struct Nothing {};
using InputEvent = std::variant<DeviceAdded, DeviceRemoved, KeyEvent, Nothing>;

/// A libinput context made on our libudev, its seat assigned, its devices
/// opened by `open_restricted` as the caller (the test command opens them
/// itself for now; display-core's seat helper will supply them later).
class LibinputSession {
 public:
  /// Fails with `cannot start libinput` when the context can't be made or
  /// the seat assigned.
  [[nodiscard]] static std::expected<std::unique_ptr<LibinputSession>,
                                     std::string>
  Open();

  LibinputSession(const LibinputSession &) = delete;
  LibinputSession &operator=(const LibinputSession &) = delete;
  LibinputSession(LibinputSession &&) = delete;
  LibinputSession &operator=(LibinputSession &&) = delete;
  ~LibinputSession();

  /// Gives the next event, waiting for one until `deadline`; `Nothing` when
  /// the deadline passes first.
  [[nodiscard]] InputEvent Next(Deadline deadline);

  /// The devices libinput adds at start, in the numeric order of their event
  /// numbers. libinput adds each before it has any event to report, so a short
  /// wait with nothing new means the list is complete.
  [[nodiscard]] std::vector<InputDevice> InitialDevices();

  /// How many messages of error priority libinput has logged.
  [[nodiscard]] int ErrorCount() const { return error_count_; }

  /// Counts one logged error; called by the log handler.
  void CountError() { ++error_count_; }

 private:
  LibinputSession() = default;

  libinput *context_ = nullptr;
  udev *udev_ = nullptr;
  int error_count_ = 0;
};

}  // namespace solibre::gui_check

#endif  // SOLIBRE_GUI_CHECK_SYS_LIBINPUT_SESSION_H_
