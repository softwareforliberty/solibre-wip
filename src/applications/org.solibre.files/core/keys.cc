#include "keys.h"

#include <algorithm>
#include <array>
#include <cstdint>

namespace solibre::files {

namespace {

// The keysyms of xkb that Files acts on.
constexpr std::uint32_t kBackSpace = 0xff08;
constexpr std::uint32_t kReturn = 0xff0d;
constexpr std::uint32_t kKeypadEnter = 0xff8d;
constexpr std::uint32_t kEscape = 0xff1b;
constexpr std::uint32_t kF2 = 0xffbf;
constexpr std::uint32_t kLeft = 0xff51;
constexpr std::uint32_t kRight = 0xff53;
constexpr std::uint32_t kPeriod = 0x2e;
constexpr std::uint32_t kGreater = 0x3e;

// Which modifiers must be held for a key to be a command.
enum class Needs : std::uint8_t {
  kNoSuperAltOrCtrl,  // Shift may be held.
  kSuperAlone,
  kSuperAndShift
};

struct Binding {
  std::uint32_t keysym;
  Needs needs;
  KeyCommand command;
};

constexpr std::array kBindings{
    Binding{kF2, Needs::kNoSuperAltOrCtrl, KeyCommand::kRename},
    Binding{kReturn, Needs::kNoSuperAltOrCtrl, KeyCommand::kRename},
    Binding{kKeypadEnter, Needs::kNoSuperAltOrCtrl, KeyCommand::kRename},
    Binding{kBackSpace, Needs::kSuperAlone, KeyCommand::kMoveToTrash},
    Binding{kPeriod, Needs::kSuperAndShift, KeyCommand::kToggleHidden},
    Binding{kGreater, Needs::kSuperAndShift, KeyCommand::kToggleHidden},
    Binding{kLeft, Needs::kSuperAlone, KeyCommand::kBack},
    Binding{kRight, Needs::kSuperAlone, KeyCommand::kForward},
};

bool Holds(Needs needs, HeldKeys held) {
  if (held.alt_or_ctrl) {
    return false;
  }
  switch (needs) {
    case Needs::kNoSuperAltOrCtrl:
      return !held.super;
    case Needs::kSuperAlone:
      return held.super && !held.shift;
    case Needs::kSuperAndShift:
      return held.super && held.shift;
  }
  return false;
}

// What Escape does: it closes the open field, or else clears a filter that has
// the focus.
KeyCommand EscapeCommand(bool open_field, bool filter_focused) {
  if (open_field) {
    return KeyCommand::kCloseField;
  }
  return filter_focused ? KeyCommand::kClearFilter : KeyCommand::kNone;
}

}  // namespace

KeyCommand KeyCommandOf(std::uint32_t keysym, HeldKeys held, bool open_field,
                        bool filter_focused) {
  if (keysym == kEscape) {
    return EscapeCommand(open_field, filter_focused);
  }
  if (open_field || filter_focused) {
    return KeyCommand::kNone;
  }
  const auto *const binding =
      std::ranges::find(kBindings, keysym, &Binding::keysym);
  // A binding whose modifiers aren't held leaves the key to the list's
  // type-ahead, as a plain `.` is part of a name (R16).
  if (binding != kBindings.end() && Holds(binding->needs, held)) {
    return binding->command;
  }
  return KeyCommand::kNone;
}

}  // namespace solibre::files
