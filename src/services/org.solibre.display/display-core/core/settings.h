// The machine settings files: the keyboard's names and the display's scale.
// Pure: the caller gives the file's text, or says it is missing.
#ifndef SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_SETTINGS_H_
#define SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_SETTINGS_H_

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace solibre::display {

/// The XKB names the keymap is compiled from (R14). The defaults are those of
/// a missing file.
struct KeyboardSettings {
  std::string rules = "evdev";
  std::string model = "pc105";
  std::string layout = "us";
  std::string variant;
  std::string options;
};

/// What `keyboard.kdl` gives: the settings and, when the file is invalid, the
/// problem (the parser's message or `invalid settings`), with every property
/// at its default.
struct KeyboardRead {
  KeyboardSettings settings;
  std::optional<std::string> problem;
};

/// What `display.kdl` gives, as `KeyboardRead` does.
struct DisplayRead {
  double scale = 1;
  std::optional<std::string> problem;
};

/// `text` is the file's contents, or nothing when the file is missing.
[[nodiscard]] KeyboardRead ReadKeyboardSettings(
    std::optional<std::string_view> text);
[[nodiscard]] DisplayRead ReadDisplaySettings(
    std::optional<std::string_view> text);

/// The scale rounded to the nearest 1/256, which the core draws the card and
/// the windows at and sends in `theme` (scene-workers' Definitions).
[[nodiscard]] double RoundedScale(double scale);

/// A rounded scale as a count of 256ths, the `theme` message's `scale`.
[[nodiscard]] std::uint32_t ScaleUnits(double rounded_scale);

}  // namespace solibre::display

#endif  // SOLIBRE_DISPLAY_DISPLAY_CORE_CORE_SETTINGS_H_
