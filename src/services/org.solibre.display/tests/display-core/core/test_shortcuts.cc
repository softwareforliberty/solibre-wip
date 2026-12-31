// Covers: desktop R29; canvas-slider R6, R22
//
// The desktop's shortcuts: exact modifiers, a taken press's repeats and
// release, Ctrl and Alt never taken, and the key found from the press's level-1
// and level-2 keysyms on each layout.
#include "core/shortcuts.h"

#include <cstdint>

#include "core/input_events.h"
#include "core/menu_shortcuts.h"

#include "../../../../../../tests/support/check.h"
#include "../../../../../../tests/support/cxx/expect.h"

// The keysyms and keycodes are the cases' own.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

using solibre::display::KeyPress;
using solibre::display::KeyRelease;
using solibre::display::MenuShortcuts;
using solibre::display::ShortcutAction;
using solibre::display::ShortcutFocus;
using solibre::display::Shortcuts;
using solibre::testing::Expect;

constexpr std::uint32_t kSuper = 0xffeb;
constexpr std::uint32_t kShift = 0xffe1;
constexpr std::uint32_t kCtrl = 0xffe3;
constexpr std::uint32_t kAlt = 0xffe9;
// The evdev codes the cases give the modifiers.
constexpr std::uint32_t kSuperCode = 125;
constexpr std::uint32_t kShiftCode = 42;
constexpr std::uint32_t kCtrlCode = 29;
constexpr std::uint32_t kAltCode = 56;
// A letter's code: Q.
constexpr std::uint32_t kQCode = 16;

KeyPress Modifier(std::uint32_t keysym, std::uint32_t code) {
  KeyPress press;
  press.keysym = keysym;
  press.keycode = code;
  return press;
}

// A key whose keysym is `keysym` and whose levels 1 and 2 are given.
KeyPress Key(std::uint32_t keysym, std::uint32_t code, std::uint32_t level1,
             std::uint32_t level2) {
  KeyPress press;
  press.keysym = keysym;
  press.keycode = code;
  press.level1 = level1;
  press.level2 = level2;
  return press;
}

KeyPress Letter(char letter, std::uint32_t code) {
  return Key(static_cast<std::uint32_t>(letter), code,
             static_cast<std::uint32_t>(letter),
             static_cast<std::uint32_t>(letter - 'a' + 'A'));
}

// What the focused app's menus come to for the shortcuts.
struct FocusMenus {
  MenuShortcuts shortcuts;
  bool settings = true;
};

FocusMenus MakeMenus() {
  FocusMenus menus;
  menus.shortcuts.Begin();
  menus.shortcuts.Add(
      {{.item = 1, .title = "Copy", .enabled = true, .shortcut = "Super+C"},
       {.item = 2,
        .title = "Redo",
        .enabled = true,
        .shortcut = "Super+Shift+Z"},
       {.item = 3, .title = "Off", .enabled = false, .shortcut = "Super+O"},
       {.item = 4, .title = "One", .enabled = true, .shortcut = "Super+1"},
       {.item = 5,
        .title = "Bang",
        .enabled = true,
        .shortcut = "Super+Shift+1"}});
  menus.shortcuts.End();
  return menus;
}

ShortcutFocus Focus(const FocusMenus *menus, bool window = true) {
  if (menus == nullptr) {
    return {.window = window};
  }
  return {.shortcuts = &menus->shortcuts,
          .settings = menus->settings,
          .window = window};
}

void Hold(Shortcuts &shortcuts, std::uint32_t keysym, std::uint32_t code,
          const ShortcutFocus &focus) {
  const auto result = shortcuts.OnKey(Modifier(keysym, code), focus);
  Expect(!result.taken);
}

void TestSuperQQuitsTheFocusedAppAndItsRepeatsAndReleaseDoNothing() {
  const FocusMenus menus = MakeMenus();
  const ShortcutFocus focus = Focus(&menus);
  Shortcuts shortcuts;
  Hold(shortcuts, kSuper, kSuperCode, focus);
  const auto press = shortcuts.OnKey(Letter('q', kQCode), focus);
  Expect(press.taken && press.action &&
         press.action->kind == ShortcutAction::Kind::kQuit);
  const auto repeat = shortcuts.OnKey(Letter('q', kQCode), focus);
  Expect(repeat.taken && !repeat.action);
  const auto release =
      shortcuts.OnKey(KeyRelease{.keysym = 'q', .keycode = kQCode}, focus);
  Expect(release.taken && !release.action);
  // After the release the key is a fresh press.
  Expect(shortcuts.OnKey(Letter('q', kQCode), focus).action.has_value());
}

void TestSuperQWithNoFocusedAppGoesOn() {
  Shortcuts shortcuts;
  const ShortcutFocus none = Focus(nullptr);
  Hold(shortcuts, kSuper, kSuperCode, none);
  const auto press = shortcuts.OnKey(Letter('q', kQCode), none);
  Expect(!press.taken && !press.action);
  Expect(!shortcuts.OnKey(KeyRelease{.keysym = 'q', .keycode = kQCode}, none)
              .taken);
}

void TestSuperWClosesTheFocusedWindowOnlyWhenThereIsOne() {
  const FocusMenus menus = MakeMenus();
  Shortcuts shortcuts;
  Hold(shortcuts, kSuper, kSuperCode, Focus(&menus));
  const auto without = shortcuts.OnKey(Letter('w', 17), Focus(nullptr, false));
  Expect(!without.taken);
  const auto with = shortcuts.OnKey(Letter('w', 18), Focus(nullptr, true));
  Expect(with.taken && with.action &&
         with.action->kind == ShortcutAction::Kind::kCloseWindow);
}

void TestSuperCommaOpensSettingsOnlyWhileTheAppHandlesThem() {
  FocusMenus menus = MakeMenus();
  Shortcuts shortcuts;
  Hold(shortcuts, kSuper, kSuperCode, Focus(&menus));
  const KeyPress comma = Key(',', 51, ',', ';');
  const auto taken = shortcuts.OnKey(comma, Focus(&menus));
  Expect(taken.taken && taken.action &&
         taken.action->kind == ShortcutAction::Kind::kSettings);
  static_cast<void>(
      shortcuts.OnKey(KeyRelease{.keysym = ',', .keycode = 51}, Focus(&menus)));
  menus.settings = false;
  Expect(!shortcuts.OnKey(comma, Focus(&menus)).taken);
}

// Covers: text-editor R43: the core takes an app item's Super+Shift+Z before
// anything else sees the press.
void TestAnItemsShortcutPicksItWhenEnabledAndWithExactlyItsModifiers() {
  const FocusMenus menus = MakeMenus();
  const ShortcutFocus focus = Focus(&menus);
  Shortcuts shortcuts;
  Hold(shortcuts, kSuper, kSuperCode, focus);
  const auto copy = shortcuts.OnKey(Letter('c', 46), focus);
  Expect(copy.taken && copy.action &&
         copy.action->kind == ShortcutAction::Kind::kPick &&
         copy.action->item == 1);
  static_cast<void>(
      shortcuts.OnKey(KeyRelease{.keysym = 'c', .keycode = 46}, focus));
  // Super+Shift+Z is the Redo, and Super+Z alone is no item.
  Expect(!shortcuts.OnKey(Letter('z', 44), focus).taken);
  static_cast<void>(
      shortcuts.OnKey(KeyRelease{.keysym = 'z', .keycode = 44}, focus));
  Hold(shortcuts, kShift, kShiftCode, focus);
  const auto redo = shortcuts.OnKey(Letter('z', 44), focus);
  Expect(redo.action && redo.action->item == 2);
  static_cast<void>(
      shortcuts.OnKey(KeyRelease{.keysym = 'z', .keycode = 44}, focus));
  // Super+Shift+C is no item.
  Expect(!shortcuts.OnKey(Letter('c', 46), focus).taken);
}

void TestADisabledItemsShortcutGoesOn() {
  const FocusMenus menus = MakeMenus();
  const ShortcutFocus focus = Focus(&menus);
  Shortcuts shortcuts;
  Hold(shortcuts, kSuper, kSuperCode, focus);
  Expect(!shortcuts.OnKey(Letter('o', 24), focus).taken);
}

void TestCtrlOrAltHeldToTheSuperShortcutMakesItNoShortcut() {
  const FocusMenus menus = MakeMenus();
  const ShortcutFocus focus = Focus(&menus);
  Shortcuts ctrl;
  Hold(ctrl, kSuper, kSuperCode, focus);
  Hold(ctrl, kCtrl, kCtrlCode, focus);
  Expect(!ctrl.OnKey(Letter('q', kQCode), focus).taken);
  Shortcuts alt;
  Hold(alt, kSuper, kSuperCode, focus);
  Hold(alt, kAlt, kAltCode, focus);
  Expect(!alt.OnKey(Letter('c', 46), focus).taken);
  // Ctrl alone, with no Super, is never taken: Ctrl is the apps'.
  Shortcuts only_ctrl;
  Hold(only_ctrl, kCtrl, kCtrlCode, focus);
  Expect(!only_ctrl.OnKey(Letter('q', kQCode), focus).taken);
}

void TestSuperAloneAndAReleasedModifierTakeNothing() {
  const FocusMenus menus = MakeMenus();
  const ShortcutFocus focus = Focus(&menus);
  Shortcuts shortcuts;
  Hold(shortcuts, kSuper, kSuperCode, focus);
  Expect(!shortcuts
              .OnKey(KeyRelease{.keysym = kSuper, .keycode = kSuperCode}, focus)
              .taken);
  Expect(!shortcuts.OnKey(Letter('q', kQCode), focus).taken);
}

void TestOtherEventsAreNotTaken() {
  Shortcuts shortcuts;
  const FocusMenus menus = MakeMenus();
  Expect(!shortcuts
              .OnKey(solibre::display::PointerMotion{.dx = 1, .dy = 1},
                     Focus(&menus))
              .taken);
}

void TestSuperShiftOneOnAUSLayoutAndSuperOneOnAZERTY() {
  const FocusMenus menus = MakeMenus();
  const ShortcutFocus focus = Focus(&menus);
  Shortcuts us;
  Hold(us, kSuper, kSuperCode, focus);
  Hold(us, kShift, kShiftCode, focus);
  // Shift applied: the keysym is `!`; the levels are `1` and `!`.
  const auto bang = us.OnKey(Key('!', 2, '1', '!'), focus);
  Expect(bang.action && bang.action->item == 5);
  Shortcuts azerty;
  Hold(azerty, kSuper, kSuperCode, focus);
  // On AZERTY the key's level 1 is `&` and its level 2 `1`, Shift or not.
  const auto one = azerty.OnKey(Key('&', 2, '&', '1'), focus);
  Expect(one.action && one.action->item == 4);
}

void TestSuperCommaOnAUSLayout() {
  const FocusMenus menus = MakeMenus();
  Shortcuts shortcuts;
  Hold(shortcuts, kSuper, kSuperCode, Focus(&menus));
  const auto settings = shortcuts.OnKey(Key(',', 51, ',', '<'), Focus(&menus));
  Expect(settings.action &&
         settings.action->kind == ShortcutAction::Kind::kSettings);
}

void TestALayoutSwitchedToRussianStillGivesQAndCommaFromItsFallbackLevels() {
  const FocusMenus menus = MakeMenus();
  const ShortcutFocus focus = Focus(&menus);
  Shortcuts shortcuts;
  Hold(shortcuts, kSuper, kSuperCode, focus);
  // The keymap gives the press `ru`'s Cyrillic keysym, and the levels of the
  // first layout that has a shortcut key: `us`'s `q` and `Q`.
  const auto quit = shortcuts.OnKey(Key(0x6ca, kQCode, 'q', 'Q'), focus);
  Expect(quit.action && quit.action->kind == ShortcutAction::Kind::kQuit);
  static_cast<void>(
      shortcuts.OnKey(KeyRelease{.keysym = 0x6ca, .keycode = kQCode}, focus));
  const auto settings = shortcuts.OnKey(Key(0x6c0, 51, ',', '<'), focus);
  Expect(settings.action &&
         settings.action->kind == ShortcutAction::Kind::kSettings);
}

void TestAKeyWhoseLevelsAreNoShortcutKeyIsNeverTaken() {
  const FocusMenus menus = MakeMenus();
  const ShortcutFocus focus = Focus(&menus);
  Shortcuts shortcuts;
  Hold(shortcuts, kSuper, kSuperCode, focus);
  Expect(!shortcuts.OnKey(Key(0x6ca, 99, 0x6ca, 0x6aa), focus).taken);
}

void TestTheShortcutKeysAreLettersDigitsAndTheComma() {
  using solibre::display::ShortcutKeyOf;
  Expect(ShortcutKeyOf('a') == 'A' && ShortcutKeyOf('z') == 'Z');
  Expect(ShortcutKeyOf('A') == 'A' && ShortcutKeyOf('Z') == 'Z');
  Expect(ShortcutKeyOf('0') == '0' && ShortcutKeyOf('9') == '9');
  Expect(ShortcutKeyOf(',') == ',');
  Expect(!ShortcutKeyOf('@') && !ShortcutKeyOf('[') && !ShortcutKeyOf('`') &&
         !ShortcutKeyOf('{') && !ShortcutKeyOf('/') && !ShortcutKeyOf(':'));
  Expect(!ShortcutKeyOf(0) && !ShortcutKeyOf(0x6ca) && !ShortcutKeyOf(0xffe1));
}

void TestAPressWithNoLevelsFallsBackToItsKeysym() {
  const FocusMenus menus = MakeMenus();
  const ShortcutFocus focus = Focus(&menus);
  Shortcuts shortcuts;
  Hold(shortcuts, kSuper, kSuperCode, focus);
  KeyPress plain = Key('q', kQCode, 0, 0);
  Expect(shortcuts.OnKey(plain, focus).taken);
}

// Covers: canvas-slider R6, R22: the held modifiers are told by one bit each,
// for either key of a pair, until both keys of it are up.
void TestEachHeldModifierSetsItsBitForEitherKeyOfAPair() {
  struct Pair {
    std::uint32_t left;
    std::uint32_t right;
    std::uint8_t bit;
  };
  const ShortcutFocus focus = Focus(nullptr);
  for (const Pair &pair : {Pair{.left = kSuper, .right = 0xffec, .bit = 1},
                           Pair{.left = kShift, .right = 0xffe2, .bit = 2},
                           Pair{.left = kAlt, .right = 0xffea, .bit = 4},
                           Pair{.left = kCtrl, .right = 0xffe4, .bit = 8}}) {
    Shortcuts shortcuts;
    Expect(shortcuts.HeldModifiers() == 0);
    Hold(shortcuts, pair.left, 1, focus);
    Expect(shortcuts.HeldModifiers() == pair.bit);
    Hold(shortcuts, pair.right, 2, focus);
    (void)shortcuts.OnKey(KeyRelease{.keysym = pair.left, .keycode = 1}, focus);
    Expect(shortcuts.HeldModifiers() == pair.bit);
    (void)shortcuts.OnKey(KeyRelease{.keysym = pair.right, .keycode = 2},
                          focus);
    Expect(shortcuts.HeldModifiers() == 0);
  }
}

void TestModifiersHeldTogetherSetAllTheirBits() {
  const ShortcutFocus focus = Focus(nullptr);
  Shortcuts shortcuts;
  Hold(shortcuts, kShift, kShiftCode, focus);
  Hold(shortcuts, kCtrl, kCtrlCode, focus);
  Expect(shortcuts.HeldModifiers() == 10);
}

}  // namespace
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

int main() {
  TestSuperQQuitsTheFocusedAppAndItsRepeatsAndReleaseDoNothing();
  TestSuperQWithNoFocusedAppGoesOn();
  TestSuperWClosesTheFocusedWindowOnlyWhenThereIsOne();
  TestSuperCommaOpensSettingsOnlyWhileTheAppHandlesThem();
  TestAnItemsShortcutPicksItWhenEnabledAndWithExactlyItsModifiers();
  TestADisabledItemsShortcutGoesOn();
  TestCtrlOrAltHeldToTheSuperShortcutMakesItNoShortcut();
  TestSuperAloneAndAReleasedModifierTakeNothing();
  TestOtherEventsAreNotTaken();
  TestSuperShiftOneOnAUSLayoutAndSuperOneOnAZERTY();
  TestSuperCommaOnAUSLayout();
  TestALayoutSwitchedToRussianStillGivesQAndCommaFromItsFallbackLevels();
  TestAKeyWhoseLevelsAreNoShortcutKeyIsNeverTaken();
  TestTheShortcutKeysAreLettersDigitsAndTheComma();
  TestAPressWithNoLevelsFallsBackToItsKeysym();
  TestEachHeldModifierSetsItsBitForEitherKeyOfAPair();
  TestModifiersHeldTogetherSetAllTheirBits();
  return check_status();
}
