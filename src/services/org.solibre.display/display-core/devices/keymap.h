// The xkbcommon keymap, and the one keyboard state every keyboard shares
// (R14).
#ifndef SOLIBRE_DISPLAY_DISPLAY_CORE_DEVICES_KEYMAP_H_
#define SOLIBRE_DISPLAY_DISPLAY_CORE_DEVICES_KEYMAP_H_

#include <cstdint>
#include <expected>
#include <memory>
#include <optional>
#include <string>

#include "core/input_events.h"
#include "core/settings.h"

namespace solibre::display {

class Keymap {
 public:
  /// Compiles a keymap from the names (an empty one takes xkbcommon's
  /// default), or says what failed. xkbcommon's own log level is critical, so
  /// that a failure doesn't print several lines of its own, which the kernel
  /// log's rate limit would let past the core's message.
  static std::expected<std::unique_ptr<Keymap>, std::string> Compile(
      const KeyboardSettings &settings);

  Keymap(const Keymap &) = delete;
  Keymap &operator=(const Keymap &) = delete;
  Keymap(Keymap &&) = delete;
  Keymap &operator=(Keymap &&) = delete;
  ~Keymap();

  /// Updates the shared state with a key of an evdev code and gives the press,
  /// with the text xkbcommon has for it, or the release; both carry the
  /// keysym the key had and the evdev code, and a press whether the keymap
  /// marks the key as repeating (R36).
  InputEvent Key(std::uint32_t evdev_code, bool pressed);

 private:
  struct Impl;
  explicit Keymap(std::unique_ptr<Impl> impl);

  std::unique_ptr<Impl> impl_;
};

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_CORE_DEVICES_KEYMAP_H_
