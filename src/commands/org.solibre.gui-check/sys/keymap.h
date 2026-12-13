// xkbcommon behind core values (the `xkbcommon maps keys` case).
#ifndef SOLIBRE_GUI_CHECK_SYS_KEYMAP_H_
#define SOLIBRE_GUI_CHECK_SYS_KEYMAP_H_

#include <cstdint>
#include <expected>
#include <memory>
#include <string>

namespace solibre::gui_check {

/// The keysyms a keycode gives.
struct Keysyms {
  std::uint32_t plain = 0;
  std::uint32_t shifted = 0;
};

/// A compiled keymap for rules `evdev`, model `pc105` and layout `us`, found
/// through xkbcommon's default paths.
class Keymap {
 public:
  /// Fails with the step that failed: the context, the keymap or the state.
  [[nodiscard]] static std::expected<Keymap, std::string> Compile();

  Keymap(Keymap &&other) noexcept;
  Keymap &operator=(Keymap &&) = delete;
  Keymap(const Keymap &) = delete;
  Keymap &operator=(const Keymap &) = delete;
  ~Keymap();

  /// The keysyms of `keycode` without and with Shift down.
  [[nodiscard]] Keysyms LookUp(std::uint32_t keycode);

 private:
  struct Impl;
  explicit Keymap(std::unique_ptr<Impl> impl);

  std::unique_ptr<Impl> impl_;
};

}  // namespace solibre::gui_check

#endif  // SOLIBRE_GUI_CHECK_SYS_KEYMAP_H_
