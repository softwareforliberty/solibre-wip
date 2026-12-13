// libinput on our libudev, opening every device through the device helper
// (R12, R14, R23).
#ifndef SOLIBRE_DISPLAY_DISPLAY_CORE_DEVICES_INPUT_H_
#define SOLIBRE_DISPLAY_DISPLAY_CORE_DEVICES_INPUT_H_

#include <expected>
#include <memory>
#include <string>
#include <vector>

#include "core/input_events.h"
#include "devices/keymap.h"
#include "sys/device_client.h"

namespace solibre::display {

class Input {
 public:
  /// Starts libinput's udev backend on `seat0`, whose `open_restricted` and
  /// `close_restricted` go to `client`. `client` and `keymap` must outlive
  /// the object. What failed, with everything started already released.
  static std::expected<std::unique_ptr<Input>, std::string> Open(
      DeviceClient &client, Keymap &keymap);

  Input(const Input &) = delete;
  Input &operator=(const Input &) = delete;
  Input(Input &&) = delete;
  Input &operator=(Input &&) = delete;
  ~Input();

  /// Opens every input device again through the helper now running (R18):
  /// libinput is suspended, which closes every descriptor, and resumed, which
  /// opens each device the system lists, a device added meanwhile included.
  /// What failed, as the message.
  std::expected<void, std::string> Reopen();

  /// The descriptor the loop watches.
  [[nodiscard]] int Fd() const;

  /// Dispatches libinput and gives the events it produced, keys through the
  /// shared keymap, or the errno of `libinput_dispatch`.
  std::expected<std::vector<InputEvent>, int> Read();

 private:
  struct Impl;
  explicit Input(std::unique_ptr<Impl> impl);

  std::unique_ptr<Impl> impl_;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_CORE_DEVICES_INPUT_H_
