// The test keyboard: a uinput device made for hotplug checks (R31).
#ifndef SOLIBRE_GUI_CHECK_SYS_UINPUT_KEYBOARD_H_
#define SOLIBRE_GUI_CHECK_SYS_UINPUT_KEYBOARD_H_

#include <cstdint>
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

 private:
  // Only Create can make one: the key is private, so `std::make_unique` can
  // pass it on but no other code can name it.
  struct Passkey {
    explicit Passkey() = default;
  };

 public:
  UinputKeyboard(Passkey /*key*/, int fd) : fd_(fd) {}

  UinputKeyboard(const UinputKeyboard &) = delete;
  UinputKeyboard &operator=(const UinputKeyboard &) = delete;
  UinputKeyboard(UinputKeyboard &&) = delete;
  UinputKeyboard &operator=(UinputKeyboard &&) = delete;
  ~UinputKeyboard();

  /// Presses and releases `key`; false when the kernel refuses a write.
  [[nodiscard]] bool Tap(std::uint32_t key);

 private:
  [[nodiscard]] bool Write(std::uint16_t type, std::uint16_t code,
                           std::int32_t value) const;

  int fd_;
};

}  // namespace solibre::gui_check

#endif  // SOLIBRE_GUI_CHECK_SYS_UINPUT_KEYBOARD_H_
