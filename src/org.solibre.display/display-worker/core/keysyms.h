// The X11 keysyms the worker acts on: Tab, Enter, Space and the modifiers
// (R23, R25, R26), which the core sends in `key` (the keymap's own values).
#ifndef SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_KEYSYMS_H_
#define SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_KEYSYMS_H_

#include <cstdint>

namespace solibre::display::keysym {

inline constexpr std::uint32_t kSpace = 0x20;
inline constexpr std::uint32_t kTab = 0xff09;
inline constexpr std::uint32_t kReturn = 0xff0d;
inline constexpr std::uint32_t kKeypadEnter = 0xff8d;
inline constexpr std::uint32_t kIsoLeftTab = 0xfe20;
inline constexpr std::uint32_t kShiftLeft = 0xffe1;
inline constexpr std::uint32_t kShiftRight = 0xffe2;
inline constexpr std::uint32_t kControlLeft = 0xffe3;
inline constexpr std::uint32_t kControlRight = 0xffe4;

}  // namespace solibre::display::keysym

#endif  // SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_KEYSYMS_H_
