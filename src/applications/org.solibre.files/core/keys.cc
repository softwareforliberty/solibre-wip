#include "keys.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <string_view>

namespace solibre::files {

namespace {

// The keysyms of xkb that Files acts on.
constexpr std::uint32_t kShiftL = 0xffe1;
constexpr std::uint32_t kShiftR = 0xffe2;
constexpr std::uint32_t kControlL = 0xffe3;
constexpr std::uint32_t kControlR = 0xffe4;
constexpr std::uint32_t kAltL = 0xffe9;
constexpr std::uint32_t kAltR = 0xffea;
constexpr std::uint32_t kSuperL = 0xffeb;
constexpr std::uint32_t kSuperR = 0xffec;
constexpr std::uint32_t kBackSpace = 0xff08;
constexpr std::uint32_t kReturn = 0xff0d;
constexpr std::uint32_t kKeypadEnter = 0xff8d;
constexpr std::uint32_t kEscape = 0xff1b;
constexpr std::uint32_t kF2 = 0xffbf;
constexpr std::uint32_t kHome = 0xff50;
constexpr std::uint32_t kLeft = 0xff51;
constexpr std::uint32_t kRight = 0xff53;
constexpr std::uint32_t kPageUp = 0xff55;
constexpr std::uint32_t kPageDown = 0xff56;
constexpr std::uint32_t kEnd = 0xff57;
constexpr std::uint32_t kPeriod = 0x2e;
constexpr std::uint32_t kGreater = 0x3e;

// The text of a control character, such as Enter's or BackSpace's, is no text
// to search by.
constexpr unsigned char kFirstPrintable = 0x20;
constexpr unsigned char kDelete = 0x7f;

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
    Binding{kHome, Needs::kNoSuperAltOrCtrl, KeyCommand::kFirst},
    Binding{kEnd, Needs::kNoSuperAltOrCtrl, KeyCommand::kLast},
    Binding{kPageUp, Needs::kNoSuperAltOrCtrl, KeyCommand::kPageUp},
    Binding{kPageDown, Needs::kNoSuperAltOrCtrl, KeyCommand::kPageDown},
};

bool Holds(Needs needs, const ModifierKeys &held) {
  if (held.Alt() || held.Ctrl()) {
    return false;
  }
  switch (needs) {
    case Needs::kNoSuperAltOrCtrl:
      return !held.Super();
    case Needs::kSuperAlone:
      return held.Super() && !held.Shift();
    case Needs::kSuperAndShift:
      return held.Super() && held.Shift();
  }
  return false;
}

// Whether `text`, the text a key makes, is a character a name can start with:
// the first byte of a character that is not ASCII is above 0x7f.
bool TypesACharacter(std::string_view text) {
  return !text.empty() &&
         static_cast<unsigned char>(text.front()) >= kFirstPrintable &&
         static_cast<unsigned char>(text.front()) != kDelete;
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

void ModifierKeys::Change(std::uint32_t keysym, int by) {
  int *held = nullptr;
  if (keysym == kSuperL || keysym == kSuperR) {
    held = &super_;
  } else if (keysym == kShiftL || keysym == kShiftR) {
    held = &shift_;
  } else if (keysym == kAltL || keysym == kAltR) {
    held = &alt_;
  } else if (keysym == kControlL || keysym == kControlR) {
    held = &ctrl_;
  }
  if (held != nullptr) {
    *held = std::max(*held + by, 0);
  }
}

void ModifierKeys::Press(std::uint32_t keysym) { Change(keysym, 1); }

void ModifierKeys::Release(std::uint32_t keysym) { Change(keysym, -1); }

void ModifierKeys::Forget() {
  super_ = 0;
  shift_ = 0;
  alt_ = 0;
  ctrl_ = 0;
}

KeyCommand KeyCommandOf(std::uint32_t keysym, std::string_view text,
                        const ModifierKeys &held, bool open_field,
                        bool filter_focused) {
  if (keysym == kEscape) {
    return EscapeCommand(open_field, filter_focused);
  }
  if (open_field || filter_focused) {
    return KeyCommand::kNone;
  }
  const auto *const binding =
      std::ranges::find(kBindings, keysym, &Binding::keysym);
  if (binding != kBindings.end()) {
    return Holds(binding->needs, held) ? binding->command : KeyCommand::kNone;
  }
  return TypesACharacter(text) && Holds(Needs::kNoSuperAltOrCtrl, held)
             ? KeyCommand::kTypeAhead
             : KeyCommand::kNone;
}

}  // namespace solibre::files
