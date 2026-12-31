#include "shortcuts.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <optional>
#include <utility>
#include <variant>

#include "input_events.h"

namespace solibre::display {

namespace {

constexpr std::uint32_t kSuperLeft = 0xffeb;
constexpr std::uint32_t kSuperRight = 0xffec;
constexpr std::uint32_t kShiftLeft = 0xffe1;
constexpr std::uint32_t kShiftRight = 0xffe2;
constexpr std::uint32_t kControlLeft = 0xffe3;
constexpr std::uint32_t kControlRight = 0xffe4;
constexpr std::uint32_t kAltLeft = 0xffe9;
constexpr std::uint32_t kAltRight = 0xffea;
constexpr std::uint32_t kMetaLeft = 0xffe7;
constexpr std::uint32_t kMetaRight = 0xffe8;
constexpr std::uint32_t kComma = 0x2c;

// The key of a press: the first of its level-1 and level-2 keysyms that is a
// shortcut key, so the Shift applied to `keysym` and the layout's own change
// to it don't matter (R29). A press the keymap gave no levels falls back to
// its keysym.
std::optional<char> PressKey(const KeyPress &press) {
  for (const std::uint32_t keysym : {press.level1, press.level2}) {
    if (const auto key = ShortcutKeyOf(keysym)) {
      return key;
    }
  }
  if (press.level1 == 0 && press.level2 == 0) {
    return ShortcutKeyOf(press.keysym);
  }
  return std::nullopt;
}

// Whether the focus is an app, whose menus there are.
bool HasApp(const ShortcutFocus &focus) { return focus.shortcuts != nullptr; }

// What Super and the key do without Shift: Q quits the app and W closes the
// window, which each is the focus of, and comma opens the app's settings.
std::optional<ShortcutAction> Unshifted(char key, const ShortcutFocus &focus) {
  const bool app = HasApp(focus);
  if (key == 'Q' && app) {
    return ShortcutAction{.kind = ShortcutAction::Kind::kQuit, .item = 0};
  }
  if (key == 'W' && focus.window) {
    return ShortcutAction{.kind = ShortcutAction::Kind::kCloseWindow,
                          .item = 0};
  }
  if (key == ',' && app && focus.settings) {
    return ShortcutAction{.kind = ShortcutAction::Kind::kSettings, .item = 0};
  }
  return std::nullopt;
}

}  // namespace

// The key a keysym is as a shortcut's (`A` to `Z`, `0` to `9`, or a comma), or
// nothing.
std::optional<char> ShortcutKeyOf(std::uint32_t keysym) {
  if (keysym >= 'a' && keysym <= 'z') {
    return static_cast<char>(keysym - 'a' + 'A');
  }
  if ((keysym >= 'A' && keysym <= 'Z') || (keysym >= '0' && keysym <= '9') ||
      keysym == kComma) {
    return static_cast<char>(keysym);
  }
  return std::nullopt;
}

std::uint8_t Shortcuts::HeldModifiers() const {
  using Bit = std::pair<Modifier, unsigned>;
  static constexpr std::array<Bit, 4> kBits{{{Modifier::kSuper, 1U},
                                             {Modifier::kShift, 2U},
                                             {Modifier::kAlt, 4U},
                                             {Modifier::kCtrl, 8U}}};
  unsigned held = 0;
  for (const auto &[modifier, bit] : kBits) {
    held |= Held(modifier) ? bit : 0U;
  }
  return static_cast<std::uint8_t>(held);
}

bool Shortcuts::Held(Modifier modifier) const {
  return std::ranges::any_of(held_, [modifier](const auto &entry) {
    return entry.second == modifier;
  });
}

std::optional<Shortcuts::Modifier> Shortcuts::ModifierOf(std::uint32_t keysym) {
  using Entry = std::pair<std::uint32_t, Modifier>;
  static constexpr std::array<Entry, 10> kModifiers{{
      {kSuperLeft, Modifier::kSuper},
      {kSuperRight, Modifier::kSuper},
      {kShiftLeft, Modifier::kShift},
      {kShiftRight, Modifier::kShift},
      {kControlLeft, Modifier::kCtrl},
      {kControlRight, Modifier::kCtrl},
      {kAltLeft, Modifier::kAlt},
      {kAltRight, Modifier::kAlt},
      {kMetaLeft, Modifier::kAlt},
      {kMetaRight, Modifier::kAlt},
  }};
  const auto *const found =
      std::ranges::find(kModifiers, keysym, &Entry::first);
  if (found == kModifiers.end()) {
    return std::nullopt;
  }
  return found->second;
}

void Shortcuts::Track(const KeyPress &press) {
  if (const auto modifier = ModifierOf(press.keysym)) {
    held_[press.keycode] = *modifier;
  }
}

bool Shortcuts::SuperAlone() const {
  return Held(Modifier::kSuper) && !Held(Modifier::kCtrl) &&
         !Held(Modifier::kAlt);
}

std::optional<ShortcutAction> Shortcuts::Match(
    const KeyPress &press, const ShortcutFocus &focus) const {
  const auto key = PressKey(press);
  if (!key || !SuperAlone()) {
    return std::nullopt;
  }
  const bool shift = Held(Modifier::kShift);
  const bool app = HasApp(focus);
  if (!shift) {
    if (const auto action = Unshifted(*key, focus)) {
      return action;
    }
  }
  if (app && *key != ',') {
    if (const auto item =
            focus.shortcuts->Match({.key = *key, .shift = shift})) {
      return ShortcutAction{.kind = ShortcutAction::Kind::kPick, .item = *item};
    }
  }
  return std::nullopt;
}

ShortcutResult Shortcuts::OnKey(const InputEvent &event,
                                const ShortcutFocus &focus) {
  if (const auto *press = std::get_if<KeyPress>(&event)) {
    // A repeat of a taken key does nothing, and is taken.
    if (taken_.contains(press->keycode)) {
      return {.taken = true, .action = std::nullopt};
    }
    Track(*press);
    if (const auto action = Match(*press, focus)) {
      taken_.insert(press->keycode);
      return {.taken = true, .action = action};
    }
    return {};
  }
  if (const auto *release = std::get_if<KeyRelease>(&event)) {
    held_.erase(release->keycode);
    return {.taken = taken_.erase(release->keycode) > 0,
            .action = std::nullopt};
  }
  return {};
}

}  // namespace solibre::display
