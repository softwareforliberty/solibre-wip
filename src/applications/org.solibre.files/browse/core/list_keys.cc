#include "list_keys.h"

#include <algorithm>
#include <cstdint>
#include <string_view>

namespace solibre::files {

namespace {

// The keysyms of xkb that move a list or are modifiers.
constexpr std::uint32_t kShiftL = 0xffe1;
constexpr std::uint32_t kShiftR = 0xffe2;
constexpr std::uint32_t kControlL = 0xffe3;
constexpr std::uint32_t kControlR = 0xffe4;
constexpr std::uint32_t kAltL = 0xffe9;
constexpr std::uint32_t kAltR = 0xffea;
constexpr std::uint32_t kSuperL = 0xffeb;
constexpr std::uint32_t kSuperR = 0xffec;
constexpr std::uint32_t kHome = 0xff50;
constexpr std::uint32_t kPageUp = 0xff55;
constexpr std::uint32_t kPageDown = 0xff56;
constexpr std::uint32_t kEnd = 0xff57;

// The text of a control character, such as Enter's or BackSpace's, is no text
// to search by.
constexpr unsigned char kFirstPrintable = 0x20;
constexpr unsigned char kDelete = 0x7f;

// Whether `text`, the text a key makes, is a character a name can start with:
// the first byte of a character that is not ASCII is above 0x7f.
bool TypesACharacter(std::string_view text) {
  return !text.empty() &&
         static_cast<unsigned char>(text.front()) >= kFirstPrintable &&
         static_cast<unsigned char>(text.front()) != kDelete;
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

ListKey ListKeyOf(std::uint32_t keysym, std::string_view text,
                  const ModifierKeys &held) {
  if (held.Super() || held.Alt() || held.Ctrl()) {
    return ListKey::kNone;
  }
  switch (keysym) {
    case kHome:
      return ListKey::kFirst;
    case kEnd:
      return ListKey::kLast;
    case kPageUp:
      return ListKey::kPageUp;
    case kPageDown:
      return ListKey::kPageDown;
    default:
      return TypesACharacter(text) ? ListKey::kTypeAhead : ListKey::kNone;
  }
}

}  // namespace solibre::files
