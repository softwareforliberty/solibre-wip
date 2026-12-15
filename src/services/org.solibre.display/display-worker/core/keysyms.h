// The X11 keysyms the worker acts on: Tab, Enter, Space, the modifiers and
// the Text keys (R23, R25, R26, text-editor R42), which the core sends in
// `key` (the keymap's own values).
#ifndef SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_KEYSYMS_H_
#define SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_KEYSYMS_H_

#include <cstdint>

namespace solibre::display::keysym {

inline constexpr std::uint32_t kSpace = 0x20;
inline constexpr std::uint32_t kTab = 0xff09;
inline constexpr std::uint32_t kReturn = 0xff0d;
inline constexpr std::uint32_t kKeypadEnter = 0xff8d;
inline constexpr std::uint32_t kIsoLeftTab = 0xfe20;
inline constexpr std::uint32_t kBackSpace = 0xff08;
inline constexpr std::uint32_t kEscape = 0xff1b;
inline constexpr std::uint32_t kF2 = 0xffbf;
inline constexpr std::uint32_t kHome = 0xff50;
inline constexpr std::uint32_t kLeft = 0xff51;
inline constexpr std::uint32_t kUp = 0xff52;
inline constexpr std::uint32_t kRight = 0xff53;
inline constexpr std::uint32_t kDown = 0xff54;
inline constexpr std::uint32_t kPageUp = 0xff55;
inline constexpr std::uint32_t kPageDown = 0xff56;
inline constexpr std::uint32_t kEnd = 0xff57;
inline constexpr std::uint32_t kDelete = 0xffff;
inline constexpr std::uint32_t kLowerA = 0x61;
inline constexpr std::uint32_t kUpperA = 0x41;
inline constexpr std::uint32_t kLowerZ = 0x7a;
inline constexpr std::uint32_t kUpperZ = 0x5a;
inline constexpr std::uint32_t kShiftLeft = 0xffe1;
inline constexpr std::uint32_t kShiftRight = 0xffe2;
inline constexpr std::uint32_t kControlLeft = 0xffe3;
inline constexpr std::uint32_t kControlRight = 0xffe4;
inline constexpr std::uint32_t kMetaLeft = 0xffe7;
inline constexpr std::uint32_t kMetaRight = 0xffe8;
inline constexpr std::uint32_t kAltLeft = 0xffe9;
inline constexpr std::uint32_t kAltRight = 0xffea;
inline constexpr std::uint32_t kSuperLeft = 0xffeb;
inline constexpr std::uint32_t kSuperRight = 0xffec;
/// AltGr: not Alt.
inline constexpr std::uint32_t kIsoLevel3Shift = 0xfe03;

}  // namespace solibre::display::keysym

#endif  // SOLIBRE_DISPLAY_DISPLAY_WORKER_CORE_KEYSYMS_H_
