# Does the Command key reach the guest in QEMU's cocoa window as Super, and do Cmd+Q/W/,/N reach the guest or QEMU's menus?

Checked: 2026-11-26, against QEMU 11.1.2 (Homebrew `qemu-system-*` reports
11.1.2; source read at tag v11.1.2), keycodemapdb at the revision QEMU 11.1.2
pins (f5772a62), Linux v7.3 (the project pins 7.3.3), xkeyboard-config 2.48
(the tarball matches the SHA-256 in the project's get.sh) and libxkbcommon
1.13.2.

## Answer

In the cocoa window, QEMU passes the left and right Command keys to the guest
as Linux `KEY_LEFTMETA` (125) and `KEY_RIGHTMETA` (126) (qcodes `meta_l` and
`meta_r`), and Command combinations reach the guest instead of QEMU's menus,
only while the view is "grabbed" (`isMouseGrabbed`). With the USB tablet
(absolute), that grab begins when the pointer enters the window while the
window is key, or when you click in it. It ends when the pointer leaves or the
window loses focus. The pointer is never confined. Ungrabbed, Cmd-key presses
go to AppKit. There Cmd+Q opens QEMU's "Are you sure you want to quit QEMU?"
alert. No QEMU menu item uses Cmd+W, Cmd+, or Cmd+N, so those reach neither
QEMU nor the guest. Grabbed, all four reach the guest as Super+key. Defaults:
`left-command-key=on`, `swap-opt-cmd=off` and `full-grab=off`. No option makes
Command combinations reach the guest while ungrabbed. `full-grab=on` (it needs
macOS Accessibility permission) also captures system combinations such as
Cmd+Tab, but only while grabbed. In the guest, with the defaults (evdev, pc105,
us), `KEY_LEFTMETA`/`KEY_RIGHTMETA` produce `Super_L`/`Super_R` on real
modifier Mod4 (virtual modifier "Super"). QMP `send-key` and `input-send-event`
accept qcode `meta_l`. A PC Windows key and an Apple Command key both arrive
under Linux evdev as `KEY_LEFTMETA`/`KEY_RIGHTMETA`.

## Findings

Q1: Command to the guest, and the options

- In 11.x, `qkbd_state_key_event()` takes a Linux key code (`unsigned int lnx`). [3]
- With `swap_opt_cmd` off, a flags-changed event for `kVK_Command` toggles
  `KEY_LEFTMETA`, and one for `kVK_RightCommand` toggles `KEY_RIGHTMETA`. With
  it on, they toggle `KEY_LEFTALT`/`KEY_RIGHTALT`, and Option becomes META. [1]
- Both Command cases are guarded by `isMouseGrabbed`, under the comment "Don't
  pass command key changes to guest unless mouse is grabbed". Left Command also
  needs `left_command_key_enabled`. Right Command has no such option. [1]
- Defaults in the code: `left_command_key_enabled = 1` and
  `swap_opt_cmd = false`. They change only when `left-command-key=off` or
  `swap-opt-cmd=on` is given. [1]
- The QAPI documentation agrees: `left-command-key` defaults to on (off allows
  Cmd-Tab on the host), `swap-opt-cmd` defaults to off, and `full-grab`
  defaults to off and needs Accessibility permission. [2]
- The project's window boot passes `-display cocoa,show-cursor=off` and none of
  these options, so the defaults apply. [9]
- The OS-X-to-Linux table maps Command (0x37) to `KEY_LEFTMETA`,125, qcode
  `meta_l`, AT set 1 `e05b` and set 2 `e01f`. RightCommand (0x36) maps to
  `KEY_RIGHTMETA`,126 and `meta_r`. [4]

The grab, with the absolute tablet

- `mouseEntered:` calls `grabMouse` when `isAbsoluteEnabled && !isMouseGrabbed`.
  `mouseExited:` ungrabs when absolute and grabbed. `mouseUp:` grabs whenever
  the view isn't grabbed. [1]
- `grabMouse` calls `CGAssociateMouseAndMouseCursorPosition(isAbsoluteEnabled)`,
  so with an absolute device the host pointer is not confined. It also sets
  the title to "(Press Ctrl Alt G to release Mouse)". [1]
- The tracking area is `NSTrackingActiveInKeyWindow`, so the window must be
  key. `windowDidResignKey:` ungrabs and releases all keys. [1]
- `isAbsoluteEnabled` follows `qemu_input_is_absolute()`. It becomes true only
  once the usb-tablet's handler is active (`hid_pointer_activate`, on the
  guest's HID SET_IDLE or first interrupt-IN poll). Until then, q35's PS/2
  mouse is the pointer, and a click grabs in relative mode, capturing the
  pointer. [1][5]
- Every project boot adds `-device qemu-xhci -device usb-tablet` on
  `-machine q35`. No USB keyboard is added, so the guest keyboard is q35's
  i8042 PS/2 controller (`i8042_enabled = true` by default). [9][5]

Q2: Cmd+Q, W, comma and N

- `QemuApplication -sendEvent:` gives every event to
  `[cocoaView handleEvent:]` first. It calls `[super sendEvent:]`, where AppKit
  handles menu key equivalents, only when that returns false. [1]
- On a key-down with Command held and the view not grabbed,
  `handleEventLocked` returns false ("forward command key combos to the host
  UI unless the mouse is grabbed"). The matching key-up is swallowed. When
  grabbed, there is no Command check, and the key goes to the guest. [1]
- QEMU's Command key equivalents are these menu items:
  - Hide QEMU: Cmd+H.
  - Hide Others: Opt+Cmd+H.
  - Quit QEMU: Cmd+Q (`terminate:`).
  - Enter Fullscreen: Cmd+F.
  - Minimize: Cmd+M.
  - QEMU Documentation: Cmd+?.

  No item has `w`, `n` or `,`. [1]
- Quit goes through `applicationShouldTerminate:` to `verifyQuit`, which shows
  "Are you sure you want to quit QEMU?" with Cancel and Quit buttons. [1]
- Ctrl+Opt+1..9 (select console) and Ctrl+Opt+G (release grab) are kept by
  QEMU even when grabbed. [1]
- `full-grab` installs a `kCGHIDEventTap` for key-down, key-up and
  flags-changed events. Its callback takes an event only if
  `[view isMouseGrabbed]`. So `full-grab` adds system combinations while
  grabbed, but does nothing while ungrabbed. [1]

Q3: QMP

- `QKeyCode` includes `meta_l` and `meta_r`. [2]
- `send-key` presses its keys in order and releases them in reverse, with
  `hold-time` between steps. `input-send-event` sends explicit key down/up
  events by qcode. Both convert the qcode to the Linux code and send it to the
  active keyboard handler, without any display. [2][6]
- `input-send-event` fails with "VM not running" when the VM isn't running,
  and fails when no handler exists for the event type. [6]

Q4: in the guest

- On a PS/2 keyboard, Linux atkbd's set-2 table maps E0 1F to 125 and E0 27
  to 126. `KEYBOARD_ATKBD`, `SERIO` and `SERIO_I8042` (x86) default to y, and
  the project's fragment doesn't turn them off. [7][9]
- The project's display core adds 8 to libinput's evdev code before calling
  xkbcommon (`kEvdevOffset = 8`), so `KEY_LEFTMETA` 125 is xkb keycode 133. [9]
- xkeyboard-config 2.48 `keycodes/evdev` has `<LWIN> = 133` and
  `<RWIN> = 134`, with aliases `<LMTA>`, `<RMTA>`, and `<I133>` commented
  "KEY_LEFTMETA 125". [8]
- Its rules map model `*` to keycodes `evdev`, and model and layout to
  symbols `pc+%l%(v)` with `+inet(evdev)` and compat `complete`. [8]
- The project builds xkbcommon with `-Ddefault-rules=evdev`,
  `-Ddefault-model=pc105` and `-Ddefault-layout=us`. [9]
- `symbols/pc` (pc105) has `key <LWIN> {[ Super_L ]}`,
  `key <RWIN> {[ Super_R ]}` and `modifier_map Mod4 { Super_L, Super_R }`.
  `symbols/us` and `inet(evdev)` don't rebind LWIN or RWIN. [8]
- `compat/complete` augments `misc`, whose interprets give Super_L and Super_R
  `virtualModifier= Super`. So Super maps to Mod4. [8]
- xkbcommon 1.13.2 names these `XKB_VMOD_NAME_SUPER "Super"` and
  `XKB_MOD_NAME_MOD4 "Mod4"`. `XKB_MOD_NAME_LOGO "Mod4"` is marked deprecated
  in favour of `XKB_VMOD_NAME_SUPER`. [10]
- Observed in the project: `Keymap::Key` gives each event a keysym and the
  evdev code, but the `InputEvent` doesn't carry the modifier state, although
  xkb_state tracks it. [9]

Real keyboards

- In the USB HID usage table, Left GUI (0xE3) is the Windows key on PC
  keyboards and Command on Apple keyboards. Linux `hid_keyboard[]` maps 0xE3
  to 125 (`KEY_LEFTMETA`) and 0xE7 to 126 (`KEY_RIGHTMETA`). [7]
- `hid-apple`'s `swap_opt_cmd` parameter defaults to 0 ("as-is, Mac layout"),
  so Command stays META unless the user sets it. [7]
- A PS/2 Windows key sends E0 1F or E0 27 (set 2), which become 125 or 126. [4][7]

## Sources

1. QEMU `ui/cocoa.m` at v11.1.2:
   https://raw.githubusercontent.com/qemu/qemu/v11.1.2/ui/cocoa.m. Read
   2026-11-26: lines 100-101, 185-189, 216-224, 615-640, 721-921, 988-1102,
   1505-1512, 1583-1590, 1603-1683 and 1992-1998.
2. QEMU `qapi/ui.json` at v11.1.2 (`DisplayCocoa`, `QKeyCode`, `send-key`,
   `input-send-event`):
   https://raw.githubusercontent.com/qemu/qemu/v11.1.2/qapi/ui.json. Read
   2026-11-26.
3. QEMU `include/ui/kbd-state.h` and `ui/kbd-state.c` at v11.1.2. Read
   2026-11-26.
4. keycodemapdb `data/keymaps.csv` at f5772a62ec52591ff6870b7e8ef32482371f22c6
   (pinned by QEMU's `subprojects/keycodemapdb.wrap`):
   https://gitlab.com/qemu-project/keycodemapdb. Read 2026-11-26.
5. QEMU `hw/input/hid.c`, `hw/usb/dev-hid.c`, `ui/input.c`
   (`qemu_input_is_absolute`) and `hw/i386/pc.c` (`i8042_enabled = true`) at
   v11.1.2. Read 2026-11-26.
6. QEMU `ui/input.c` (`qmp_send_key` and `qmp_input_send_event`) at v11.1.2.
   Read 2026-11-26.
7. Linux v7.3:
   - `drivers/hid/hid-input.c` (`hid_keyboard[]`).
   - `drivers/hid/hid-apple.c` (`swap_opt_cmd`).
   - `drivers/input/keyboard/atkbd.c` (`atkbd_set2_keycode`).
   - `drivers/input/keyboard/Kconfig` and `drivers/input/serio/Kconfig`.

   https://raw.githubusercontent.com/torvalds/linux/v7.3/. Read 2026-11-26.
8. xkeyboard-config 2.48 release tarball,
   https://x.org/releases/individual/data/xkeyboard-config/xkeyboard-config-2.48.tar.xz
   (SHA-256 b77041324f0109f77161ee43743fe04baa485866af8460d31e476ad3f7648fd5,
   as in the project's get.sh). Read 2026-11-26: `keycodes/evdev`,
   `symbols/pc`, `symbols/us`, `symbols/inet`, `compat/complete`,
   `compat/basic`, `compat/misc` and `rules/rules.in`.
9. The project:
   - `scripts/qemu.sh` (`console_args`, `boot`).
   - `config/kernel.config`.
   - `src/org.xkbcommon/build.mk`.
   - `vendor/libraries/org.xkbcommon/get.sh` (1.13.2).
   - `vendor/libraries/org.freedesktop.xkeyboard-config/get.sh` (2.48).
   - `vendor/libraries/org.freedesktop.libinput/get.sh` (1.32.0).
   - `vendor/kernel/org.kernel.linux/get.sh` (7.3.3).
   - `src/org.solibre.display/display-core/devices/keymap.cc`.

   Read 2026-11-26.
10. libxkbcommon `include/xkbcommon/xkbcommon-names.h` at tag xkbcommon-1.13.2:
    https://raw.githubusercontent.com/xkbcommon/libxkbcommon/xkbcommon-1.13.2/include/xkbcommon/xkbcommon-names.h.
    Read 2026-11-26.

## Not settled

- Nothing was run, so none of this was observed in a running QEMU. It all
  comes from reading the source.
- Two AppKit behaviours were not checked: whether Cmd+W, Cmd+, or Cmd+N
  without a matching menu item give a system beep, and whether the window gets
  a `mouseEntered:` if the pointer is already inside it when it opens. If no
  entry event comes, the view stays ungrabbed until the pointer leaves and
  comes back, or you click.
- libinput 1.32.0's own source could not be fetched (freedesktop's GitLab
  serves a bot check), so the claim that libinput passes the kernel key code
  through unchanged rests on the project's use of
  `libinput_event_keyboard_get_key` plus 8, not on libinput's code.
- Linux was read at v7.3, not the pinned 7.3.3 stable release. The tables
  cited are long-standing.
- The kernel `.config` that was built was not available, so
  `CONFIG_KEYBOARD_ATKBD=y` rests on Kconfig defaults.
- Whether the spec should take the grab-dependence, use `full-grab`, or use a
  different shortcut modifier in QEMU is a design choice, not a fact.
