#include "keys.h"
#include <solibre/file-chooser/navigation_keys.h>

#include <algorithm>
#include <array>
#include <cstdint>

#include <solibre/toolkit/modifiers.h>

namespace solibre::files {

namespace {

// The keysyms of xkb that Files acts on.
constexpr std::uint32_t kBackSpace = 0xff08;
constexpr std::uint32_t kReturn = 0xff0d;
constexpr std::uint32_t kKeypadEnter = 0xff8d;
constexpr std::uint32_t kEscape = 0xff1b;
constexpr std::uint32_t kF2 = 0xffbf;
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
    Binding{.keysym = kF2,
            .needs = Needs::kNoSuperAltOrCtrl,
            .command = KeyCommand::kRename},
    Binding{.keysym = kReturn,
            .needs = Needs::kNoSuperAltOrCtrl,
            .command = KeyCommand::kRename},
    Binding{.keysym = kKeypadEnter,
            .needs = Needs::kNoSuperAltOrCtrl,
            .command = KeyCommand::kRename},
    Binding{.keysym = kBackSpace,
            .needs = Needs::kSuperAlone,
            .command = KeyCommand::kMoveToTrash},
    Binding{.keysym = kPeriod,
            .needs = Needs::kSuperAndShift,
            .command = KeyCommand::kToggleHidden},
    Binding{.keysym = kGreater,
            .needs = Needs::kSuperAndShift,
            .command = KeyCommand::kToggleHidden},
};

bool Holds(Needs needs, toolkit::Modifiers held) {
  using toolkit::Modifier;
  if (held.Has(Modifier::kAlt) || held.Has(Modifier::kCtrl)) {
    return false;
  }
  const bool super = held.Has(Modifier::kSuper);
  const bool shift = held.Has(Modifier::kShift);
  switch (needs) {
    case Needs::kNoSuperAltOrCtrl:
      return !super;
    case Needs::kSuperAlone:
      return super && !shift;
    case Needs::kSuperAndShift:
      return super && shift;
  }
  return false;
}

// What Escape does: it closes the open field. The filter field, a search
// field, empties itself on Escape (R30).
KeyCommand EscapeCommand(bool open_field) {
  return open_field ? KeyCommand::kCloseField : KeyCommand::kNone;
}

// What the chooser's navigation keys that Files binds do: Back, Forward and
// the enclosing folder. Go to Folder is Files' own menu item until its key is
// bound.
KeyCommand HistoryCommand(std::uint32_t keysym, toolkit::Modifiers held) {
  switch (filechooser::NavigationKeyOf(keysym, held)) {
    case filechooser::NavigationKey::kBack:
      return KeyCommand::kBack;
    case filechooser::NavigationKey::kForward:
      return KeyCommand::kForward;
    case filechooser::NavigationKey::kEnclosing:
      return KeyCommand::kEnclosingFolder;
    case filechooser::NavigationKey::kGoTo:
    case filechooser::NavigationKey::kNone:
      break;
  }
  return KeyCommand::kNone;
}

}  // namespace

KeyCommand KeyCommandOf(std::uint32_t keysym, toolkit::Modifiers held,
                        bool open_field, bool filter_focused) {
  if (keysym == kEscape) {
    return EscapeCommand(open_field);
  }
  if (open_field || filter_focused) {
    return KeyCommand::kNone;
  }
  if (const KeyCommand history = HistoryCommand(keysym, held);
      history != KeyCommand::kNone) {
    return history;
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
