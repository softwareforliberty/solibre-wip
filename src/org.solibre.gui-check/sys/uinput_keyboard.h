// The test keyboard: a uinput device made for hotplug checks (R31).
#ifndef SOLIBRE_GUI_CHECK_SYS_UINPUT_KEYBOARD_H_
#define SOLIBRE_GUI_CHECK_SYS_UINPUT_KEYBOARD_H_

#include <expected>
#include <memory>
#include <string>

namespace solibre::gui_check {

/// A uinput keyboard named `kTestKeyboardName` with `EV_KEY` and the key
/// codes 1 to 31, destroyed when the object is.
class UinputKeyboard {
 public:
  /// Creates the device through the uinput node in the devices folder.
  [[nodiscard]] static std::expected<std::unique_ptr<UinputKeyboard>,
                                     std::string>
  Create();

  UinputKeyboard(const UinputKeyboard &) = delete;
  UinputKeyboard &operator=(const UinputKeyboard &) = delete;
  UinputKeyboard(UinputKeyboard &&) = delete;
  UinputKeyboard &operator=(UinputKeyboard &&) = delete;
  ~UinputKeyboard();

 private:
  explicit UinputKeyboard(int fd) : fd_(fd) {}

  int fd_;
};

}  // namespace solibre::gui_check

#endif  // SOLIBRE_GUI_CHECK_SYS_UINPUT_KEYBOARD_H_
