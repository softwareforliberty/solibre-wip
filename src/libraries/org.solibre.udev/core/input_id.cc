// The `ID_INPUT*` properties worked out from a device's capabilities.
#include "input_id.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include "uevent.h"

namespace solibre::udev {
namespace {

// The kernel's input event codes the decisions test, by their kernel names.
constexpr unsigned kEvKey = 0x01;
constexpr unsigned kEvRel = 0x02;
constexpr unsigned kEvSw = 0x05;
constexpr unsigned kRelX = 0x00;
constexpr unsigned kRelY = 0x01;
constexpr unsigned kRelHwheel = 0x06;
constexpr unsigned kRelWheel = 0x08;
constexpr unsigned kAbsX = 0x00;
constexpr unsigned kAbsY = 0x01;
constexpr unsigned kAbsZ = 0x02;
constexpr unsigned kAbsRx = 0x03;
constexpr unsigned kAbsPressure = 0x18;
constexpr unsigned kAbsMtSlot = 0x2f;
constexpr unsigned kAbsMtPositionX = 0x35;
constexpr unsigned kAbsMtPositionY = 0x36;
constexpr unsigned kBtnMisc = 0x100;
constexpr unsigned kBtn0 = 0x100;
constexpr unsigned kBtn1 = 0x101;
constexpr unsigned kBtnMouse = 0x110;
constexpr unsigned kBtnJoystick = 0x120;
constexpr unsigned kBtnDigi = 0x140;
constexpr unsigned kBtnToolPen = 0x140;
constexpr unsigned kBtnToolFinger = 0x145;
constexpr unsigned kBtnTouch = 0x14a;
constexpr unsigned kBtnStylus = 0x14b;
constexpr unsigned kKeyOk = 0x160;
constexpr unsigned kBtnDpadUp = 0x220;
constexpr unsigned kBtnDpadRight = 0x223;
constexpr unsigned kKeyAlsToggle = 0x230;
constexpr unsigned kBtnTriggerHappy1 = 0x2c0;
constexpr unsigned kBtnTriggerHappy40 = 0x2e7;
constexpr unsigned kInputPropDirect = 1;
constexpr unsigned kInputPropPointingStick = 5;
constexpr unsigned kInputPropAccelerometer = 6;
constexpr std::uint16_t kBusI2c = 0x18;

// Keys of an ordinary keyboard or remote: a device with four of these is not
// a joystick, however many joystick-range buttons it reports.
constexpr auto kKeyboardKeys = std::to_array<unsigned>(
    {0x1d, 0x3a, 0x45, 0x6e, 0x71, 0x8c, 0x90, 0x9b, 0xa4, 0xe0});
constexpr unsigned kKeyboardKeysToRule = 4;

// A joystick needs at least this many buttons and axes together.
constexpr unsigned kFewestJoystickInputs = 2;

// Keys 1 to 31 (ESC to D) all present: a full keyboard.
constexpr unsigned kFirstKeyboardKey = 1;
constexpr unsigned kLastKeyboardKey = 31;

constexpr unsigned kBitsPerWord = 64;
constexpr std::size_t kHexDigitsPerWord = 16;

// What a device's capabilities say about it, worked out once.
struct Facts {
  bool has_keys;
  bool has_abs;
  bool has_mt;
  bool direct;
  bool touch;
  bool stylus_or_pen;
  bool finger_but_no_pen;
  bool mouse_button;
  bool has_rel;
  bool wheel;
  bool pad_buttons;
  unsigned joystick_inputs;
};

// A multitouch device that also claims the axis below the slot axis claims
// every axis, so its multitouch coordinates say nothing.
bool HasMtCoordinates(const Capabilities &caps) {
  const bool claims_all =
      caps.abs.Test(kAbsMtSlot) && caps.abs.Test(kAbsMtSlot - 1);
  return caps.abs.Test(kAbsMtPositionX) && caps.abs.Test(kAbsMtPositionY) &&
         !claims_all;
}

// The joystick buttons and axes. The buttons count only when the button below
// BTN_JOYSTICK is clear, since a mouse with many buttons runs into that range.
unsigned JoystickInputs(const Capabilities &caps) {
  unsigned inputs = caps.abs.Count(kAbsRx, kAbsPressure - 1);
  if (!caps.key.Test(kBtnJoystick - 1)) {
    inputs += caps.key.Count(kBtnJoystick, kBtnDigi - 1);
  }
  inputs += caps.key.Count(kBtnTriggerHappy1, kBtnTriggerHappy40);
  inputs += caps.key.Count(kBtnDpadUp, kBtnDpadRight);
  return inputs;
}

Facts GatherFacts(const Capabilities &caps) {
  const bool pen = caps.key.Test(kBtnToolPen);
  const bool wheel = caps.ev.Test(kEvRel) &&
                     (caps.rel.Test(kRelWheel) || caps.rel.Test(kRelHwheel));
  return Facts{
      .has_keys = caps.ev.Test(kEvKey),
      .has_abs = caps.abs.Test(kAbsX) && caps.abs.Test(kAbsY),
      .has_mt = HasMtCoordinates(caps),
      .direct = caps.props.Test(kInputPropDirect),
      .touch = caps.key.Test(kBtnTouch),
      .stylus_or_pen = caps.key.Test(kBtnStylus) || pen,
      .finger_but_no_pen = caps.key.Test(kBtnToolFinger) && !pen,
      .mouse_button = caps.key.TestAny(kBtnMouse, kBtnJoystick - 1),
      .has_rel =
          caps.ev.Test(kEvRel) && caps.rel.Test(kRelX) && caps.rel.Test(kRelY),
      .wheel = wheel,
      .pad_buttons = caps.key.Test(kBtn0) && caps.key.Test(kBtn1) && !pen,
      .joystick_inputs = JoystickInputs(caps),
  };
}

// The kinds of pointing device a device is.
struct Kinds {
  bool tablet = false;
  bool tablet_pad = false;
  bool touchpad = false;
  bool touchscreen = false;
  bool joystick = false;
  bool abs_mouse = false;
  bool mouse = false;
  bool pointing_stick = false;
};

bool IsPointer(const Kinds &kinds) {
  return kinds.tablet || kinds.touchpad || kinds.touchscreen ||
         kinds.joystick || kinds.abs_mouse || kinds.mouse ||
         kinds.pointing_stick;
}

// Sets the kind that a device with absolute coordinates is, the first match
// winning, and tells whether it set one.
bool ClassifyAbsoluteSurface(const Facts &facts, Kinds &kinds) {
  if (facts.stylus_or_pen) {
    kinds.tablet = true;
  } else if (facts.finger_but_no_pen && !facts.direct) {
    kinds.touchpad = true;
  } else if (facts.mouse_button) {
    kinds.abs_mouse = true;
  } else if (facts.touch || facts.direct) {
    kinds.touchscreen = true;
  } else {
    return false;
  }
  return true;
}

// A device with absolute coordinates is the kind they say; one with neither
// those nor such a kind is a joystick if it has joystick buttons or axes.
void ClassifyAbsolute(const Facts &facts, Kinds &kinds) {
  if (facts.has_abs && ClassifyAbsoluteSurface(facts, kinds)) {
    return;
  }
  kinds.joystick = facts.joystick_inputs > 0;
}

// Multitouch coordinates decide on their own, beside the absolute ones.
void ClassifyMultitouch(const Facts &facts, Kinds &kinds) {
  if (!facts.has_mt) {
    return;
  }
  if (facts.stylus_or_pen) {
    kinds.tablet = true;
  } else if (facts.finger_but_no_pen && !facts.direct) {
    kinds.touchpad = true;
  } else if (facts.touch || facts.direct) {
    kinds.touchscreen = true;
  }
}

// A joystick is not one when its buttons are a keyboard's, when it has too
// few inputs, or when it is a pad with a wheel.
bool IsNotAJoystick(const Capabilities &caps, const Facts &facts) {
  unsigned keyboard_keys = 0;
  if (facts.has_keys) {
    for (const unsigned key : kKeyboardKeys) {
      keyboard_keys += caps.key.Test(key) ? 1U : 0U;
    }
  }
  return keyboard_keys >= kKeyboardKeysToRule ||
         facts.joystick_inputs < kFewestJoystickInputs ||
         (facts.wheel && facts.pad_buttons);
}

// Pad buttons make a pad when the device is a tablet. A pad's wheel, without
// a mouse's coordinates, makes it a tablet and a pad.
void ClassifyPad(const Facts &facts, Kinds &kinds) {
  if (kinds.tablet && facts.pad_buttons) {
    kinds.tablet_pad = true;
  }
  if (facts.pad_buttons && facts.wheel && !facts.has_rel) {
    kinds.tablet = true;
    kinds.tablet_pad = true;
  }
}

// A mouse has mouse buttons, and relative coordinates or no absolute ones; a
// tablet, touchpad or joystick is not one. On the I2C bus it is also a
// pointing stick.
void ClassifyMouse(const Capabilities &caps, const Facts &facts, Kinds &kinds) {
  if (!kinds.tablet && !kinds.touchpad && !kinds.joystick &&
      facts.mouse_button && (facts.has_rel || !facts.has_abs)) {
    kinds.mouse = true;
  }
  if (kinds.mouse && caps.bustype == kBusI2c) {
    kinds.pointing_stick = true;
  }
}

Kinds ClassifyPointers(const Capabilities &caps, const Facts &facts) {
  Kinds kinds;
  kinds.pointing_stick = caps.props.Test(kInputPropPointingStick);
  ClassifyAbsolute(facts, kinds);
  ClassifyMultitouch(facts, kinds);
  ClassifyPad(facts, kinds);
  ClassifyMouse(caps, facts, kinds);
  if (kinds.joystick && IsNotAJoystick(caps, facts)) {
    kinds.joystick = false;
  }
  // An absolute mouse is a mouse to the properties.
  kinds.mouse = kinds.mouse || kinds.abs_mouse;
  return kinds;
}

void Set(Properties &properties, std::string name) {
  properties.push_back({.name = std::move(name), .value = "1"});
}

// A kind and the property it sets, in the order the properties are set.
struct KindProperty {
  bool Kinds::*kind;
  std::string_view property;
};

constexpr std::array<KindProperty, 7> kKindProperties = {{
    {.kind = &Kinds::pointing_stick, .property = "ID_INPUT_POINTINGSTICK"},
    {.kind = &Kinds::mouse, .property = "ID_INPUT_MOUSE"},
    {.kind = &Kinds::touchpad, .property = "ID_INPUT_TOUCHPAD"},
    {.kind = &Kinds::touchscreen, .property = "ID_INPUT_TOUCHSCREEN"},
    {.kind = &Kinds::joystick, .property = "ID_INPUT_JOYSTICK"},
    {.kind = &Kinds::tablet, .property = "ID_INPUT_TABLET"},
    {.kind = &Kinds::tablet_pad, .property = "ID_INPUT_TABLET_PAD"},
}};

// Adds the pointer properties, and tells whether the device is a pointer.
bool AddPointerProperties(const Capabilities &caps, Properties &properties) {
  const Facts facts = GatherFacts(caps);
  const bool accelerometer =
      caps.props.Test(kInputPropAccelerometer) ||
      (!facts.has_keys && facts.has_abs && caps.abs.Test(kAbsZ));
  if (accelerometer) {
    Set(properties, "ID_INPUT_ACCELEROMETER");
    return true;
  }
  const Kinds kinds = ClassifyPointers(caps, facts);
  for (const KindProperty &entry : kKindProperties) {
    if (kinds.*entry.kind) {
      Set(properties, std::string(entry.property));
    }
  }
  return IsPointer(kinds);
}

// Adds ID_INPUT_KEY for a key below the buttons or in either higher block of
// keys, and ID_INPUT_KEYBOARD for a full keyboard. Tells whether the device
// is a key device.
bool AddKeyProperties(const Capabilities &caps, Properties &properties) {
  if (!caps.ev.Test(kEvKey)) {
    return false;
  }
  const bool key =
      caps.key.TestAny(0, kBtnMisc - 1) ||
      caps.key.TestAny(kKeyOk, kBtnDpadUp - 1) ||
      caps.key.TestAny(kKeyAlsToggle, kBtnTriggerHappy1 - 1);  // gitleaks:allow
  if (key) {
    Set(properties, "ID_INPUT_KEY");
  }
  if (caps.key.Count(kFirstKeyboardKey, kLastKeyboardKey) ==
      kLastKeyboardKey - kFirstKeyboardKey + 1) {
    Set(properties, "ID_INPUT_KEYBOARD");
    return true;
  }
  return key;
}

// Parses one hexadecimal word, or gives nothing for a token that is empty,
// holds more than a word's digits or any byte but a hexadecimal digit.
std::optional<std::uint64_t> ParseWord(std::string_view token) {
  constexpr int kHexBase = 16;
  if (token.empty() || token.size() > kHexDigitsPerWord) {
    return std::nullopt;
  }
  std::uint64_t word = 0;
  // NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-pointer-arithmetic)
  const char *const end = token.data() + token.size();
  const auto [stop, error] = std::from_chars(token.data(), end, word, kHexBase);
  if (error != std::errc() || stop != end) {
    return std::nullopt;
  }
  return word;
}

bool IsSeparator(char c) { return c == ' ' || c == '\n'; }

}  // namespace

bool Bitmask::Test(unsigned bit) const {
  const std::size_t index = bit / kBitsPerWord;
  if (index >= words_.size()) {
    return false;
  }
  return ((words_[index] >> (bit % kBitsPerWord)) & 1U) != 0;
}

bool Bitmask::TestAny(unsigned first, unsigned last) const {
  return Count(first, last) > 0;
}

unsigned Bitmask::Count(unsigned first, unsigned last) const {
  return static_cast<unsigned>(
      std::ranges::count_if(std::views::iota(first, last + 1),
                            [this](unsigned bit) { return Test(bit); }));
}

Bitmask ParseBitmask(std::string_view text) {
  std::vector<std::uint64_t> words;
  std::size_t position = 0;
  while (position < text.size()) {
    if (IsSeparator(text[position])) {
      ++position;
      continue;
    }
    const std::size_t start = position;
    while (position < text.size() && !IsSeparator(text[position])) {
      ++position;
    }
    const auto word = ParseWord(text.substr(start, position - start));
    if (!word) {
      return {};
    }
    words.push_back(*word);
  }
  // The kernel prints the most significant word first.
  std::ranges::reverse(words);
  return Bitmask(std::move(words));
}

Properties InputIdProperties(const Capabilities &capabilities) {
  Properties properties;
  Set(properties, "ID_INPUT");
  const bool pointer = AddPointerProperties(capabilities, properties);
  const bool key = AddKeyProperties(capabilities, properties);
  // A wheel and nothing else is read as keys.
  if (!pointer && !key && capabilities.ev.Test(kEvRel) &&
      (capabilities.rel.Test(kRelWheel) || capabilities.rel.Test(kRelHwheel))) {
    Set(properties, "ID_INPUT_KEY");
  }
  if (capabilities.ev.Test(kEvSw)) {
    Set(properties, "ID_INPUT_SWITCH");
  }
  return properties;
}

}  // namespace solibre::udev
