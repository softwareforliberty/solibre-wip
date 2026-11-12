// The pass condition of each case, over plain values (Cases). Each gives the
// reason for the first condition that fails.
#ifndef SOLIBRE_GUI_CHECK_CORE_CHECKS_H_
#define SOLIBRE_GUI_CHECK_CORE_CHECKS_H_

#include <cstdint>
#include <span>
#include <string_view>

#include "values.h"

namespace solibre::gui_check {

/// The name of the keyboard `gui-check` makes through uinput (R31).
inline constexpr std::string_view kTestKeyboardName = "gui-check keyboard";

/// The value the `c++ runtime` case's thread sets.
inline constexpr int kThreadValue = 5;

/// Whether the event is the test keyboard being added (a keyboard named
/// `kTestKeyboardName`), being removed, or the release of `key`. Any other
/// device's events, and another key's, are not (R31).
[[nodiscard]] bool IsTestKeyboardAdded(const InputEvent &event);
[[nodiscard]] bool IsTestKeyboardRemoved(const InputEvent &event);
[[nodiscard]] bool IsKeyReleased(const InputEvent &event, std::uint32_t key);

/// What the hotplug watcher has told the parent so far: that it is receiving,
/// that it saw an add, that it saw a remove.
[[nodiscard]] bool IsReceiving(const HotplugReport &report);
[[nodiscard]] bool HasAdded(const HotplugReport &report);
[[nodiscard]] bool HasRemoved(const HotplugReport &report);

[[nodiscard]] CaseOutcome CheckRuntime(std::string_view formatted,
                                       std::span<const int> sorted,
                                       int returned, int thread_value);
[[nodiscard]] CaseOutcome CheckSameListing(
    std::span<const ListedDevice> as_root,
    std::span<const ListedDevice> as_display);
[[nodiscard]] CaseOutcome CheckHotplugReport(const HotplugReport &report);
[[nodiscard]] CaseOutcome CheckDevices(std::span<const InputDevice> devices);
[[nodiscard]] CaseOutcome CheckNoLibinputErrors(int error_count);
[[nodiscard]] CaseOutcome CheckKeys(std::span<const KeyEvent> events,
                                    std::uint32_t key);
[[nodiscard]] CaseOutcome CheckKeysyms(std::uint32_t plain,
                                       std::uint32_t shifted);
[[nodiscard]] CaseOutcome CheckInk(bool has_ink);

/// `pair` is `AV` shaped, `single` is `A`.
[[nodiscard]] CaseOutcome CheckKerning(std::span<const Glyph> pair,
                                       std::span<const Glyph> single);

/// `word` is the three letters shaped, `letter` the first alone. The isolated
/// letter's glyph count is judged first, then the word's.
[[nodiscard]] CaseOutcome CheckArabic(std::span<const Glyph> word,
                                      std::span<const Glyph> letter);
[[nodiscard]] CaseOutcome CheckEmoji(std::span<const Glyph> glyphs);
[[nodiscard]] CaseOutcome CheckMonospace(std::span<const Glyph> glyphs);

}  // namespace solibre::gui_check

#endif  // SOLIBRE_GUI_CHECK_CORE_CHECKS_H_
