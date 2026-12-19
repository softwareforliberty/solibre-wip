# Spec: display-core

## Summary

Solibre gains its display core, `org.solibre.display`, built to
`docs/architecture/gui.md` ("Input and output", "Rendering", "Scene and
theme model", "Isolation, uids and crash survival", "Language and code").
The init starts and supervises two processes from the display bundle. The
first is the seat helper, which runs as root. It opens the screen and input
devices for the core, hands back their descriptors, takes them back when
the core goes away, and creates the display's runtime folder. The second is
the display core, which runs as `display` with no capabilities. It
drives the screen through DRM/KMS with dumb buffers. It draws a built-in
scene, themed from a KDL theme file, with a CPU renderer that redraws only
damaged regions. It shows a cursor that follows the mouse, and takes
keyboard and pointer input through libinput and xkbcommon. If the display
keeps failing, init falls back to the `tty1` text shell. The serial shell
stays. Reference-image tests prove the renderer in the gate. Smoke steps
prove the running display through QEMU screendumps and QMP input, and
measure frame times. The users are the `scene-workers` and `toolkit-demo`
tasks, and the developer through `make run` and `make smoke-test`.

## Scope

**In scope:**

- `src/services/org.solibre.display/`: the core, the helper, the theme and the
  manifest; our KDL v2 parser (R55); the init's display supervision
  (`src/commands/org.solibre.init/`); native FreeType and HarfBuzz builds for the
  gate (R56).
- `config/kernel.config`, the Makefile and Dockerfile rules,
  `scripts/qemu.sh`, the smoke test, `scripts/check`, `scripts/audit`, the
  tests and reference images under `tests/`, any tool under `tools/` that
  the smoke test's image comparison needs, the README, console-shell's
  sections (R52), gui.md's Open items (R53), the shipped display settings
  (R57), filesystem-hierarchy's R18, R20, R36, `make smoke-test` row and
  direct-boot assumption (R58), the SysRq and Ctrl-Alt-Del keys (R59), and
  test-scaffolding's R20 (the audit containers' capabilities, for Q1).

**Out of scope:**

- The helper's process side: starting, signalling and killing workers and
  apps (`scene-workers`).
- Scene workers, apps, the app protocol, windows and decorations, the
  clipboard, layout, and core crash survival's state record and re-adoption
  (M2).
  Now: toolkit-demo R47 (the core resizes windows from their edges and
  corners, in the router and the window stack, as its Decorations say).
- More than one screen, connector hotplug and mode changes after start, VT
  switching, and changing the scale while the core runs (R25 reads it at
  start).
- Key repeat, Compose, input methods; touch, tablet tools, gestures,
  switches and scrolling. libinput events other than keyboard keys, pointer
  motion and pointer buttons are ignored.
- Bidi, line breaking, font fallback and emoji painting.
- A seccomp sandbox for the core or the helper, and a Vulkan renderer.
- Loading another theme while running: the button (R22) switches between
  the variants of the theme loaded at start.
  Now: system-settings R4, R9: the button is gone; System Settings' switch
  changes the variant, the core keeping it in the config server.

## Definitions

- **gui.md, console-shell, process-identities, gui-toolchain:**
  `docs/architecture/gui.md` and the specs in `docs/specs/<name>/spec.md`.
  "console-shell R28" is its R28.
- **No-change build, legacy folder, toolchain, our libudev, input device,
  event device, library bundle folder:** as those specs define them.
- **Display bundle:** `/system/current/services/org.solibre.display`.
- **Helper:** the program `seat-helper` in the display bundle. **Core:**
  the program `display-core` there. **The display:** the two together.
  Now: seat-helper-split R1, R7 (Helper), R22 (The display).
- **Runtime folder:** `/virtual/runtime/machine/org.solibre.display`, laid
  out as [Runtime folder](#runtime-folder) says. **Helper socket:** its
  `seat/socket`.
  Now: seat-helper-split Runtime folder (Helper socket: the device socket and the process socket).
- **Screen device:** a DRM primary node: a device of subsystem `drm` whose
  sysname is `card` followed by digits.
- **Allowed device:** a character device whose entry
  `/virtual/kernel/dev/char/<major>:<minor>` resolves to an event device or
  a screen device.
- **Service start:** init starts a program as process-identities R25's
  service, with fds 0 to 2 on `/virtual/devices/kmsg`, an empty
  environment, working folder `/` and umask 022.
- **Message:** a line `<program>: <text>` that the helper or the core
  writes to stderr, which is the kernel log (R1, R13). The texts are in
  [Messages](#messages).
  Now: seat-helper-split Messages.
- **Logical unit:** a length in the theme and the scene. One logical unit is
  `scale` pixels (R25).
- **Variant:** the theme's `light` or `dark` set of colours.
- **Frame:** one image the core draws and gives the kernel. A **full
  frame** is one whose damage (R27) covers more than half of the screen's
  pixels; a **partial frame** is any other. **Frame time:** from the moment the core starts drawing a frame to
  the moment the kernel has accepted it, without the wait for the display
  to show it.
- **Offline match:** two images of the same size in which every channel of
  every pixel differs by at most 2 (of 255).
- **Screen match:** two images of the same size in which at least 99.5% of
  the pixels have every channel within 16 (of 255) of each other, and, when
  the step's row names a region, every pixel in that region does.
- **Display failure:** a start failure (process-identities' definition) of
  the helper or the core, or either one ending three times in a row, each
  time within 10 seconds of its start.
  Now: seat-helper-split R22.

## Requirements

### Seat helper

- **R1:** Init service-starts the helper as uid 0 and gid 0 with no
  supplementary groups.
  Now: seat-helper-split R1, R7.
- **R2:** Before it accepts any connection, the helper makes the runtime
  folder's entries as [Runtime folder](#runtime-folder) says: it creates
  each missing folder, sets an existing one's owner and mode to the
  table's, and replaces anything other than a folder at the helper socket's
  path. When a folder's path holds a symlink or a non-folder, it prints the
  `is not a folder` message, and when the socket's path holds a folder, the
  `is a folder` message; either way it exits 1. Any other failure prints
  the `cannot create` message and exits 1.
  Now: seat-helper-split R2 (the device helper), R8 (the process socket).
- **R3:** The helper takes a connection on the helper socket only when the
  peer's uid is `display`'s. It closes any other connection at once, without
  reading from it. While one connection is open, it closes each new one at
  once. It never waits to send a reply: a connection whose peer doesn't read
  its replies, so that the reply can't be sent, is ended as R7 says.
  Now: seat-helper-split R3, R9, R27.
- **R4:** For an `open` request ([Helper requests](#helper-requests)) whose
  path names an allowed device, the helper opens it with the request's
  flags plus `O_CLOEXEC` and `O_NOCTTY`, and replies with a handle and the
  descriptor. Otherwise it replies with the errno its row in
  [Helper requests](#helper-requests) gives. A screen device opened while
  no process holds DRM master on it is passed with DRM master.
  Now: seat-helper-split R3, R4.
- **R5:** For a `close` request naming a handle the connection holds, the
  helper takes that device back (R7) and replies `ok`. Any other handle gets
  `EBADF`.
  Now: seat-helper-split R3, R4.
- **R6:** A message that the `seat` interface's decoder rejects
  (scene-workers R4), or that R5 of scene-workers doesn't allow at that
  point, ends the connection without a reply.
  Now: seat-helper-split R3, R9, R27.
- **R7:** When the connection ends, or the helper gets `SIGTERM`, it takes
  back every device it opened for that connection. On every copy of a
  taken-back input descriptor, in any process, `read` fails with `ENODEV`.
  A taken-back screen device no longer holds DRM master, so the next
  opener of that device gets it, unless the take-back fails, as
  [Messages](#messages) says. The helper then keeps no copy. After
  `SIGTERM` it also removes the helper socket and exits 0.
  Now: seat-helper-split R3, R4.
- **R8:** The helper does nothing else. It starts and signals processes only
  as scene-workers' R15 says, opens only allowed devices, the runtime
  folder's entries, the two programs scene-workers' R15 names and the
  folders it resolves them from (the machine runtime folder, `/`,
  `/virtual/devices/` and `/virtual/processes`), writes only
  the runtime folder, and prints only its messages. It links no library
  besides musl and the C++ runtime. Once it has made the runtime folder
  (R2), and before it listens, it sets `no_new_privs` and drops every
  capability from its bounding, inheritable and ambient sets, and from its
  permitted and effective sets all but the two scene-workers' R15 keeps.
  Now: seat-helper-split R5, R6.

### Display core

- **R9:** The core connects to the helper socket. It retries every 100 ms
  for up to 5 seconds, then prints `cannot reach the seat helper` and exits
  1. When the connection ends later, the core prints `lost the seat helper`
  and exits 1, so init starts it again (R33) and it asks the new helper for
  every device.
  Now: seat-helper-split R15 to R17, R21.
- **R10:** The core lists screen devices through our libudev and asks the
  helper for each in card number order. It keeps the first that holds DRM
  master and has a connected connector with at least one mode, and closes
  the rest. With none, it prints `no screen found` and exits 1.
  Now: seat-helper-split R18, R21.
- **R11:** The core shows the connector's preferred mode, else its first
  listed mode, on one CRTC, in 32-bit XRGB, drawing its frames into DRM
  dumb buffers. Connector changes after that
  are ignored. A failure to set the mode prints `cannot set the mode` and
  exits 1.
- **R12:** The core takes input through libinput's udev backend on our
  libudev, seat `seat0`. libinput's `open_restricted` sends `open` to the
  helper with libinput's flags less `O_CLOEXEC`, and the descriptor it
  receives is close-on-exec. A failed `open` gives libinput the reply's
  errno, and libinput skips the device. `close_restricted` closes the
  descriptor and sends `close`. Devices added after start are used. Once libinput
  removes a device, the core holds no descriptor of it.
  Now: seat-helper-split R18, R21.
- **R13:** Init service-starts the core as `display`'s uid and gid, with no
  supplementary groups and no capability. Other than fds 0 to 2, the core
  holds no descriptor that it didn't open itself or receive from the
  helper, except those scene-workers' R19 gives.
  Now: seat-helper-split R18, R21.
- **R14:** The core compiles one keymap at start from the
  [keyboard settings](#machine-settings), or from rules `evdev`, model
  `pc105` and layout `us` when the file is missing. A settings file that
  is invalid, or a keymap that doesn't compile, prints its message and uses
  those defaults. One keyboard state is shared by every keyboard, so a
  Shift held on one keyboard applies to keys on another.
- **R15:** The pointer starts at the screen's centre. Relative motion moves
  it by libinput's accelerated delta. Absolute motion maps the device's
  whole range onto the whole screen: a value a fraction `f` of the way along
  the range, `f` from 0 up to but not including 1, puts the pointer at `f`
  times the screen's width and height, so each pixel has an equal share of
  the range, and a value of 320 in 1280 of the range lands on pixel 320. The
  pointer is clamped to the screen's pixels.
- **R16:** The core draws the cursor ([The scene](#the-scene)) into the
  frame, with its hotspot at the pointer, so screendumps show it. Pointer
  events that arrive before the next frame is drawn give one frame, at the
  latest position. Motion that leaves the pointer on the same device pixel
  gives no frame for the cursor; a change of the button's state still damages
  the button's box (a frame, as the Damage table says).

  Now: toolkit-demo R50 (Cursors): the cursor's shape is the arrow, the
  I-beam or a two-headed arrow, and the frame draws the shape the core
  chose, with its hotspot at the pointer.
  Now: system-settings R9: with no button drawn, no button's state is left
  to damage; only the cursor's frames remain.
  Now: toolkit-parts R74 (Cursors): the cursor's shape is also a pointing
  hand, a curved outline sampled to a polygon with three knuckle strokes, its bounds the
  outline grown by the border; a change to or from it damages both shapes'
  bounds as any shape does.
- **R17:** At start the core loads `themes/solibre.kdl` from the display
  bundle ([Theme file](#theme-file)). An invalid theme, or a font that
  FreeType can't load, prints its message and the core exits 1.
- **R18:** The core draws [The scene](#the-scene) in the `light` variant at
  start.
  Now: system-settings R3: the core starts in the stored variant, held up to
  1 second for its values (`light` when none is stored or the config can't
  be opened).
- **R19:** Each text is shaped with HarfBuzz through a FreeType face of its
  font token's file, at the token's size times the scale, unhinted and
  anti-aliased. Variable fonts take the token's weight on their `wght` axis.
  Text is one line, laid out left to right, and clipped to its box. A
  character the font lacks shows as the font's glyph 0.
- **R20:** On SIGTERM the core exits 0. On any other fatal error it prints
  its message and exits 1.

### The scene's behaviour

- **R21:** The button is hovered while the pointer is over its box. It is
  pressed from a left-button press over it until that button's release.
  Each state draws the button's fill role from [The scene](#the-scene).
  Now: system-settings R9: removed with the card.
- **R22:** A left-button release over the button, after a press that began
  over it, switches the variant. The whole scene is then drawn in the new
  variant.
  Now: system-settings R4, R9: removed with the button; a `set-variant`
  from the app holding the theme right switches the variant.
- **R23:** A key press whose xkbcommon UTF-8 text is printable (no code
  point below U+0020, or from U+007F to U+009F) appends that text to the
  field. Text beyond 64 code points is dropped. BackSpace removes the last
  code point. Every other key and every release changes nothing.
  Now: system-settings R9, R10: removed with the field; a key goes to no
  worker when no window is focused.
- **R24:** Typed text and the variant are not kept: a restarted core starts
  as R18 says, with an empty field and the pointer at the centre.
  Now: system-settings R3, R5: the variant is kept in the config server and
  a restarted core starts in it; typed text goes with the card.
- **R25:** The core reads the scale at start from the
  [display settings](#machine-settings). The scale is 1 when the file or
  its `scale` property is missing. A file that is invalid prints its
  message and uses 1. The core rounds the scale to the nearest 1/256 once,
  and draws at the rounded scale (scene-workers' Definitions). Fractional
  scales such as 1.5 are drawn as any other scale. The scene's logical size is the mode's size divided by the scale,
  rounded down. Each logical length is multiplied by the scale, and edges
  that fall between pixels are anti-aliased.

### Rendering

- **R26:** The scene, the cursor and the DRM code reach pixels only through
  the renderer interface, except that the DRM code zeroes a buffer it has just
  made, once, before the first frame. The CPU renderer is the interface's one
  implementation.
- **R27:** Each frame redraws only its damage: the union of the
  [Damage](#damage) rectangles of every change since the buffer it draws
  into last held a frame (the whole screen for a buffer's first frame),
  kept as [Damage](#damage) bounds them, rounded out to whole pixels. It
  writes no pixel outside that union, and it tells the kernel only the
  rectangles of the changes since the frame on screen, bounded the same
  way.
- **R28:** A frame drawn from damage is an offline match for a full redraw
  of the same state.
- **R29:** The core draws no frame while nothing in [Damage](#damage)
  changed. After its last `frame-times` write following the last change,
  the core uses no CPU time until the next input event or device change.
- **R30:** The screen never shows a frame that is partly drawn: the core
  doesn't draw into the buffer being shown.
- **R31:** The core writes `core/frame-times` in the runtime folder, as
  [Frame times](#frame-times) says.

### Init

- **R32:** After console-shell R25's setup, unless the command line has
  `poweroff`, init starts the config server (config-service R56), then the
  helper, then the core, then a console shell on each console other than
  `tty1`.
  Now: seat-helper-split R22 to R25.
- **R33:** When the helper or the core ends, init starts it again, no
  sooner than 1 second after its previous start. Init prints nothing when
  either starts or ends, and reaps both as console-shell R32 says.
  Now: seat-helper-split R22 to R25; "prints nothing when either … ends"
  holds only for an exit (R22).
- **R34:** A start failure prints `init: cannot start the seat helper:
  <strerror>` or `init: cannot start the display core: <strerror>`.
  Now: seat-helper-split R22 to R25.
- **R35:** On a display failure, init prints
  `init: the display keeps failing; starting a shell on tty1`. It stops
  starting the helper and the core for the rest of the boot, and sends
  `SIGTERM` to whichever is running. When `tty1` is a console, once neither
  is running it discards the input pending on `tty1` (`tcflush` with
  `TCIFLUSH`), so keys typed into the scene don't reach the shell, then
  starts a console shell there as console-shell R28 to R31 say.
  Now: seat-helper-split R22 to R25.
- **R36:** Until a display failure, `tty1` counts as not given up for
  console-shell R30.
  Now: seat-helper-split R22 to R25.
- **R37:** On a shutdown request, the helper and the core are signalled as
  every other process (console-shell R33), and neither is started again.
  Now: seat-helper-split R22 to R25.

### Kernel, QEMU and running

- **R38:** `config/kernel.config` sets each option the display needs that
  the merged config lacks, at least for virtio-gpu, xHCI and USB HID, so
  `scripts/check-kconfig.sh` fails the build if any doesn't take.
- **R39:** `scripts/qemu.sh` gives every boot a USB tablet on an xHCI
  controller. Its window mode keeps virtio-gpu at `QEMU_RES`. Its
  `--serial-pipe` mode gains `--screen <width>x<height>`, which adds
  virtio-gpu, named `gpu0`, at that size with no window, and `--qmp <base>`, which adds a
  QMP monitor on the FIFOs `<base>.in` and `<base>.out` (`-chardev pipe`
  with `-mon mode=control`), as `--serial-pipe` does for the serial port.
  Its usage line names both options.
- **R40:** `make run` ends showing the scene in the QEMU window, at the
  scale R25 reads, which is 2 from the shipped settings (R57). Moving the host pointer over the window
  moves the cursor with it, without a click to grab, and while the window
  is focused the host pointer is hidden over it, so only the scene's cursor
  shows.
  The serial terminal keeps its shell.
  Now: desktop R36, R70 (the scene is under the desktop's menu bar and
  dock, the card staying the background behind every window).
  Now: system-settings R9, R23: the card is gone; `make run` shows the
  desktop over `desktop.background`, with System Settings' tile.

### Testing

- **R41:** The gate runs the renderer's reference tests natively in
  [Reference cases](#reference-cases). Each is an offline match for its
  committed reference image.
- **R42:** `make update-references` rewrites the offline reference images
  from the current renderer, and the smoke steps' scene boxes
  ([Smoke test](#smoke-test)) from the current layout. `UPDATE_REFERENCES=1 make smoke-test` rewrites
  the smoke reference images from that run's screendumps, each taken after
  its step's input, once two screendumps 1 second apart are equal. Neither
  runs in the gate or the audit.
  Now: toolkit-demo R70 (`make update-references` also rewrites the demo's
  reference images and `demo-boxes.txt`, from the demo's layouts).
- **R43:** The smoke test's UEFI boot runs with `--screen 1280x800` and
  `--qmp`. Its first display step, `display at scale 1`, sets the scale
  to 1 and restarts the core, so the later steps run at scale 1. It gains the steps in [Smoke test](#smoke-test) after
  `root listing after gui`, then `root listing after display`, before
  `powers off`. Its whole-log checks gain `init: cannot start the`. After
  that boot, the smoke test makes a second UEFI boot with
  `--screen 2560x1600` and `--qmp`, on the shipped settings (scale 2),
  whose only steps are `frame time at scale 2` and `powers off`, and whose
  whole log gets the first boot's whole-log checks. Console-shell's direct
  boot runs last. Each of the three boots runs on its own fresh scratch
  copy of `build/solibre.img`.
  Now: toolkit-demo R71 (the second boot's steps after `frame time at
  scale 2` are the demo's rows of toolkit-demo's Smoke test, before
  `powers off`).
  Now: desktop R70, Smoke test (the second boot's rows gain the desktop's:
  `desktop shown` and `dock launch` before `frame time at scale 2`, and the
  rows from `demo relaunch` to `hung quit` before `worker frame times`; the
  first boot gains `desktop identity` and `user folders`).
  Now: system-settings R30 (Smoke test): the first boot's `cursor follows`
  and `relative move` run over the background, `typing` and `keyboard
  hotplug` type into `Two`'s field, and `button hover` and `button click`
  are gone.
- **R44:** A smoke step's screendump comparison polls QEMU's `screendump`
  until a screen match with its reference image or its time limit. On a
  failure, it keeps the last screendump as
  `build/smoke/<reference name>.png`. The comparison runs in the build image
  through Docker, as `python -m tools.<pkg>`.
  Now: smoke-speed R4.
- **R45:** The smoke test needs no host tool beyond those the scripts
  already need: it speaks QMP through R39's FIFOs from Bash.
- **R46:** Native tests cover the init's display supervision (R32 to R37)
  and R59's call against its fakes, the helper's request handling (R3 to R7) over socket
  pairs, and the core's pure parts.
  Now: seat-helper-split R30.

### Build, edition and documents

- **R47:** The edition image gains exactly the entries in
  [Edition layout](#edition-layout), and `display-core` and `seat-helper`
  meet gui-toolchain R40. `tests/build/edition_image.bats` checks them.
  Now: seat-helper-split R28, R29; mutation-scope R36.
- **R48:** A no-change build runs no step of the core, the helper or the
  theme. A change to the display's sources recompiles only the display, and
  to the init's only the init, as gui-toolchain R14 defines it.
  `make_noop_build.bats`, `component_rebuilds.bats` and the audit's
  `no-change build` check cover them.
  Now: seat-helper-split R28, R29; mutation-scope R36.
- **R49:** Nothing new is a legacy folder. After the smoke session, `/`
  still holds exactly the seven folders (`root listing after display`).
- **R50:** `src/services/org.solibre.display/manifest.kdl` is a valid KDL v2 document
  whose only content is a comment saying the manifest format is designed
  later, copied unchanged into the bundle.
- **R51:** The README says `make run` shows the display's scene in the
  window, with the shell on the serial terminal, and that the window falls
  back to a text shell when the display keeps failing. It says that on the
  serial terminal Ctrl-C interrupts the running command and Ctrl-A then X
  quits QEMU (console-shell R36, R40). It says the image
  ships `display scale=2` for the default 2560x1600, and that a different
  `QEMU_RES` needs a matching `scale` in the display settings (R25). Its
  layout section names `src/services/org.solibre.display/`.
- **R52:** console-shell changes, each with a change log row naming this
  spec's R52. R36 says the window shows the display, and `tty1` only
  after a display failure, and that the serial port is `-serial mon:stdio`
  so Ctrl-C reaches the guest, as R40 says. R25, R27 and R28 point to R32 and R35 for
  `tty1`, and R30 to R36. Its Out of scope line on Ctrl-Alt-Del says this
  spec's R59 turns the key off. Its
  [Edition layout](../console-shell/spec.md#edition-layout) gains this
  spec's entries, and its [Smoke test](../console-shell/spec.md#smoke-test)
  gains this spec's rows.
- **R53:** gui.md's Open items line on the runtime folder says what this
  task settled (the folder, `seat/` and `core/`). It leaves the app-facing
  socket and the workers' reconnect sockets to `scene-workers`. Its
  Protocol section said the helper's request decoder was hand-written until
  `scene-workers` moved it onto the generator (R54); scene-workers R61
  removes that line.

### Decoder, KDL and native libraries

- **R54:** The helper's messages from the core are decoded by the generated
  decoder of the `seat` interface (scene-workers R4, R8), which turns any
  bytes into either one message or a rejection that ends the connection
  (R6).
  Now: seat-helper-split R3, R9, R27.
- **R55:** The theme and the machine settings files are read by our own
  KDL parser in `src/`, in C++23, with no third-party KDL library. It
  implements KDL 2.0.0. Against the kdl-org/kdl repository's
  `tests/test_cases` at its `2.0.0` tag, pinned as a vendor source and used
  as test data, it accepts every input that has an expected output and
  rejects every other. A rejection is the one-line message
  `<line>:<column>: <problem>`, both 1-based, the column counted in code
  points. Any input gives either a document or that message.
- **R56:** The gate's native C++ test programs link FreeType and HarfBuzz
  built natively, from the same pinned sources and with the same options in
  [Library options](../gui-toolchain/spec.md#library-options), as
  gui-toolchain R46 builds the native C++ runtime. The test programs' build
  builds them under `build/obj` before their first use, and rebuilds them
  only when one of their gui-toolchain R14 inputs changes, which
  `component_rebuilds.bats` checks. `make build` never builds them.
  Now: mutation-scope R36.

### Shipped settings

- **R57:** `build/solibre.img`'s main partition holds
  `/library/settings/machine/org.solibre.display/display.kdl`, whose only
  node is `display scale=2`. It is a byte-for-byte copy of
  `src/services/org.solibre.display/display.kdl`, file 0644, in folders 0755, all
  owned by uid and gid 0. That source file is an input of
  `build/solibre.img` under filesystem-hierarchy R20. Early boot's
  filesystem-hierarchy R26 leaves it in place.
- **R58:** filesystem-hierarchy's R18 lists the folders `library`,
  `library/settings`, `library/settings/machine` and
  `library/settings/machine/org.solibre.display`, and R57's file; its
  R20 lists `src/services/org.solibre.display/display.kdl` among the inputs; its
  R36 says each of the smoke test's boots runs on its own fresh scratch
  copy of `build/solibre.img` (R43); its `make smoke-test` row says
  the target boots fresh scratch copies headless; and its Assumptions line
  on testing `poweroff` says the direct boot is the last boot, not the
  second. Each has a change log row naming this spec's R58.

### SysRq and Ctrl-Alt-Del

- **R59:** `config/kernel.config` sets
  `CONFIG_MAGIC_SYSRQ_DEFAULT_ENABLE=0x0` (0, written as the merged config
  writes it, so R38's check covers it), so every SysRq function is off
  from boot. After console-shell R25's setup, unless the command line has
  `poweroff`, init calls `reboot(2)` with `RB_DISABLE_CAD` before it
  starts the helper (R32), so Ctrl-Alt-Del sends init `SIGINT`, which it
  ignores, and the machine doesn't restart. A failure prints
  `init: cannot disable Ctrl-Alt-Del: <strerror>`, and init carries on.
  Now: seat-helper-split init disables Ctrl-Alt-Del before it starts the device helper (R22).

## Interfaces

### Edition layout

Owned by uid and gid 0. `display-core` links our libudev, libinput,
xkbcommon, FreeType, HarfBuzz and the C++ runtime. `seat-helper` links only
the C++ runtime.

```text
services/                                         dir 0755
services/org.solibre.display/                     dir 0755
services/org.solibre.display/display-core         file 0755
services/org.solibre.display/seat-helper          file 0755
services/org.solibre.display/manifest.kdl         file 0644
services/org.solibre.display/themes/              dir 0755
services/org.solibre.display/themes/solibre.kdl   file 0644
```

Now: seat-helper-split R28, Edition layout (the device helper and the process helper in place of `seat-helper`).

Now: system-settings R21, R27: `display-core` also links the config library, whose
objects are part of it, so it needs no further library (the core's `NEEDED` entries
are as before).

### Runtime folder

Paths are relative to `/virtual/runtime/machine/`.

| Path | Type | Owner:group | Mode | Made by |
| --- | --- | --- | --- | --- |
| `org.solibre.display/` | folder | `root:root` | 0755 | helper |
| `org.solibre.display/seat/` | folder | `root:display` | 0750 | helper |
| `org.solibre.display/seat/socket` | `SOCK_SEQPACKET` socket | `root:display` | 0660 | helper |
| `org.solibre.display/core/` | folder | `display:display` | 0755 | helper |
| `org.solibre.display/core/frame-times` | file | `display:display` | 0644 | core |
| `org.solibre.display/core/windows` | file | `display:display` | 0644 | core |
| `org.solibre.display/apps/` | folder | `display:app` | 2750 | helper |
| `org.solibre.display/apps/socket` | `SOCK_SEQPACKET` socket | `display:app` | 0660 | core |
| `org.solibre.display/workers/` | folder | `display-worker:display` | 2770 | helper |
| `org.solibre.display/workers/<pid>` | `SOCK_SEQPACKET` socket | `display-worker:display` | 0660 | worker |

Now: seat-helper-split Runtime folder.

### Helper requests

The messages are those of the `seat` interface (scene-workers R8), and the
helper replies to each request in order.

| Request | Fields | Reply |
| --- | --- | --- |
| `open` | flags; a path of 1 to 255 bytes with no NUL | `opened`, a handle and one descriptor; or `reply` with `error` and an errno |
| `close` | a handle | `reply` with `ok`, or with `error` and `EBADF` |

`open` checks these in order:

| Case | errno |
| --- | --- |
| Flags other than an access mode (`O_RDONLY`, `O_WRONLY` or `O_RDWR`) and `O_NONBLOCK` | `EINVAL` |
| The path isn't absolute; or walking it (links followed, `.` and `..` worked out) reaches a place that is neither in `/virtual/devices/` nor above it, which is refused before anything there is read; or the longest prefix of the path that exists, with its symlinks resolved, isn't under `/virtual/devices/` | `EACCES` |
| Nothing is at the rest of the path | `ENOENT` |
| It isn't an allowed device | `EACCES` |
| The connection already holds 64 devices | `EMFILE` |
| `open(2)` fails | its errno |

The helper opens the device with `openat2` relative to a descriptor for `/virtual/devices/`, so the kernel refuses a path that leaves it (`RESOLVE_BENEATH`) and any symlink (`RESOLVE_NO_SYMLINKS`, `RESOLVE_NO_MAGICLINKS`), whatever the checks above say; that refusal is `open(2)` failing.

Now: seat-helper-split R3, R4.

### Theme file

KDL v2. Token and role names match `[a-z][a-z0-9]*([.-][a-z0-9]+)*`.
Lengths are in logical units.

| Node | Rules |
| --- | --- |
| `variant "<name>" { color "<token>" "<colour>" … }` | exactly one each for `light` and `dark`, defining the same colour tokens; a colour is `#rrggbb` or `#rrggbbaa`, in hex digits of either case |
| `radius "<token>" <n>` | `n` from 0 to 1000 |
| `spacing "<token>" <n>` | `n` from 0 to 1000 |
| `font "<token>" bundle="<bundle id>" file="<name>" size=<n> weight=<w>` | the file is `/system/current/fonts/<bundle id>/<name>`; the bundle id follows filesystem-hierarchy's bundle id rule, and the name holds no `/` and isn't `.` or `..`; `n` from 1 to 512; `w` from 1 to 1000 |
| `duration "<token>" <ms>` | `ms` from 0 to 10000; read but not yet used (toolkit-demo R60: a role names one) |
| `role "<role>" "<token>"` | names a token of the kind the role needs, defined anywhere in the file; every role in [The scene](#the-scene) appears; a role the scene doesn't use is checked only by the name rule and for `duplicate`, and is otherwise ignored |

A token name is unique within its kind, and a role and a variant each
appear once. An error
prints `display-core: <file>: <where>: <problem>` and nothing else, `<file>`
being the file's absolute path, and `<where>` being the problem's row in
the table below, `node <n>` counting from 1 among the node's siblings.
Invalid KDL prints
`display-core: <file>: ` and the parser's message. Only the first error is
reported: node errors in file order, then the whole-file checks
(`missing variant`, `missing in <variant>`, `unknown token <token>`,
`missing role`) in that order. Within a check, names are reported in file
order, `light` before `dark` for `missing variant`, every `missing in dark`
before any `missing in light`, and `missing role` in
[The scene](#the-scene)'s role order.

| Problem | `<where>` | Printed problem |
| --- | --- | --- |
| An unknown node, wrong arguments or properties, a type annotation, children where the table has none, or a font's bundle or file that breaks its rule | `node <n>` | `malformed node` |
| A name that breaks the name rule | that name | `invalid name` |
| A colour that isn't `#rrggbb` or `#rrggbbaa` | its token | `invalid colour` |
| A number outside its range, or not an integer | its token | `out of range` |
| A token, role or variant defined twice | that name | `duplicate` |
| `light` or `dark` missing | that variant | `missing variant` |
| A colour token in one variant only | that token | `missing in <variant>` |
| A role naming no token of its kind | the role | `unknown token <token>` |
| A role the scene uses, not mapped | the role | `missing role` |

Now: toolkit-demo R60 (Theme additions): the table gains `fallback
bundle="<bundle id>" file="<name>"`, at most 7, each a file no earlier
`fallback` names and counted among scene-workers' 8 distinct files, any fault
printing `malformed node`; roles name durations as well as colours, radii,
spacings and fonts; and `missing role` follows scene-workers' roles with
toolkit-demo's, in that spec's table order.

Now: desktop R59 (Theme additions): `missing role` also names the desktop's
roles, colours then fonts, after toolkit-demo's, in that spec's table order.

### Machine settings

Both files are in `/library/settings/machine/org.solibre.display/`, are
KDL v2, and are read once, at the core's start. Each holds exactly one node,
with no arguments, children or type annotations. A property that is
missing takes its default. Anything else in the file makes it invalid, and
then every property takes its default.

| File | Node | Properties | Default |
| --- | --- | --- | --- |
| `keyboard.kdl` | `keyboard` | strings `rules`, `model`, `layout`, `variant`, `options` | R14's |
| `display.kdl` | `display` | `scale`, a number from 1 to 4, integer or decimal | 1 |

Examples: `keyboard layout="gb"`, `display scale=1.5`.

### The scene

In logical units on a screen `W` by `H` units. Positions are rounded down.
`p` is the role `card.padding` and `g` is `card.gap`.

| Element | Box | Drawn with roles |
| --- | --- | --- |
| Background | the whole screen | `desktop.background`, drawn opaque (its alpha is ignored) |
| Card | 480 × 260, at ((W − 480) / 2, (H − 260) / 2) | fill `card.fill`, a 1-unit border `card.border`, radius `card.radius` |
| Title | `Solibre`, at the card's top-left inset by `p` | `font.title`, `text.title` |
| Label | `Type something:`, `g` below the title | `font.body`, `text.secondary` |
| Field | the card's width less 2`p`, 36 high, `g` below the label | fill `field.fill`, a 1-unit border `field.border`, radius `field.radius`; the typed text inset 8 from its left and centred on its height, in `font.body` and `text.body` |
| Button | 120 × 36, at the card's bottom-right inset by `p` | fill `button.fill`, `button.fill.hover` or `button.fill.pressed` (R21), radius `button.radius`; the label `Dark` in `light` and `Light` in `dark`, centred, in `font.body` and `button.text` |
| Cursor | the polygon (0, 0), (0, 16), (4, 12), (7, 18), (9, 17), (6, 11), (11, 11), from the hotspot; its bounds are the rectangle from (−1, −1) to (12, 19) | fill `cursor.fill`, a 1-unit border `cursor.border` |

Now: toolkit-demo R50 (Cursors): the cursor is also the I-beam and four
two-headed arrows, centred on the hotspot, which toolkit-demo's Cursors
section gives; the polygon above is the arrow's.
Now: system-settings R9: the Card, Title, Label, Field and Button rows are
removed: the scene is the background, then the cursor.
Now: toolkit-parts R74 (Cursors): the cursor is also the pointing hand, a
curved outline sampled to a polygon with three round-capped knuckle strokes
filled in `cursor.border` over it, which toolkit-parts' Cursors section gives.

A text's box is as high as its font's ascender less its descender, and its
baseline is the ascender below the box's top. Its width is the card's width
less 2`p` for the title and the label, the field's width less 16 for the
typed text, and the button's width for its label. The typed text's baseline
stays where its box, centred on the field, puts it; where its font is taller
than the field, only the clip is cut to the field's box, so that what the
text draws never lies outside the damage the field's changes make (R28).

The roles, by the kind of token each names:

- **Colour:** `desktop.background`, `card.fill`, `card.border`,
  `text.title`, `text.secondary`, `text.body`, `field.fill`,
  `field.border`, `button.fill`, `button.fill.hover`,
  `button.fill.pressed`, `button.text`, `cursor.fill`, `cursor.border`.
- **Radius:** `card.radius`, `field.radius`, `button.radius`.
- **Spacing:** `card.padding`, `card.gap`.
- **Font:** `font.title`, `font.body`.

### Damage

| Change | Damaged rectangles |
| --- | --- |
| The first frame, and a variant switch | the whole screen |
| The pointer moved to another device pixel | the cursor's bounds before and after |
| The cursor's shape changed | the old shape's bounds and the new one's, at the pointer (Now: toolkit-demo Cursors) |
| The button's state changed | the button's box |
| The field's text changed | the field's box |
| A window resized | its frame before and after (Now: toolkit-demo R47) |

Each set of damage rectangles, each buffer's and the kernel's, holds at
most 16. A rectangle inside one already held adds nothing, one that holds
others replaces them, and a 17th replaces them all with their bounding
rectangle.
Now: system-settings R9: the button's and the field's rows are removed
with the card.

### Frame times

Now: toolkit-demo (Frame times): the file gains the `worker-partial` and `worker-full` lines.

The core replaces `core/frame-times` (writing a new file and renaming it)
within 1 second of drawing a frame, and at most once a second. Each write
counts every frame drawn before it, and there is no write while no frame
was drawn since the last one. It
holds two lines, with counts since the core started and times in
milliseconds to one decimal place:

```text
partial <count> <p50> <p95> <max>
full <count> <p50> <p95> <max>
```

A kind with no frames prints `0 0.0 0.0 0.0`. The percentiles are nearest
rank, over every frame of that kind since the core started, each frame
time first rounded to 0.1 ms. A write that fails is skipped without a
message, and the next one, no sooner than 1 second later, tries again.

### Messages

| Program | Text | Then |
| --- | --- | --- |
| helper | `seat-helper: <path> is not a folder` | exits 1 |
| helper | `seat-helper: <path> is a folder` | exits 1 |
| helper | `seat-helper: cannot create <path>: <strerror>` | exits 1 |
| helper | `seat-helper: <what failed>: <strerror>`, for any other fatal error | exits 1 |
| helper | `seat-helper: cannot take back <path>: <strerror>`, when R7's `EVIOCREVOKE` or `DRM_IOCTL_DROP_MASTER` fails | closes the descriptor and carries on |
| core | `display-core: cannot reach the seat helper: <strerror>` | exits 1 |
| core | `display-core: lost the seat helper` | exits 1 |
| core | `display-core: no screen found` | exits 1 |
| core | `display-core: cannot set the mode: <strerror>` | exits 1 |
| core | the theme errors in [Theme file](#theme-file) | exits 1 |
| core | `display-core: font <token>: <path>: <FreeType's error string>` | exits 1 |
| core | `display-core: <file>: <problem>`, for an invalid settings file, `<problem>` being the parser's message or `invalid settings` | uses that file's defaults |
| core | `display-core: cannot compile the keymap; using the default` | uses the defaults |
| core | `display-core: <what failed>: <strerror>`, for any other fatal error (R20); for a failure of libudev, libinput or xkbcommon, which give no errno, `<strerror>` is their short description | exits 1 |

Now: seat-helper-split Messages.

### Reference cases

Each renders through the CPU renderer into a 256 × 160 pixel image at scale
1 unless the row says otherwise.

| Case | Draws |
| --- | --- |
| `fill` | opaque rectangles, one with edges between pixels |
| `blend` | a 50% alpha rectangle over two others |
| `rounded` | rounded rectangles of radius 0, 4, 12, and one larger than half its side |
| `border` | 1- and 2-unit borders on rounded rectangles |
| `text` | `Solibre` in Inter at 14 and 24 units, weights 400 and 700, clipped at a box's right edge |
| `cursor` | the cursor in the middle, and partly off the right and bottom edges |
| `scale 2` | `rounded` and `text` at scale 2, 512 × 320 |
| `scale 1.5` | `rounded`, `text` and `cursor` at scale 1.5, 384 × 240 |
| `damage` | a frame, then a second from damage over a canary-filled buffer that the core treats as holding the first frame: every pixel outside the damage keeps its canary value, and inside the damage the result is an offline match for the full redraw (R27, R28) |
| `scene light`, `scene dark` | the scene with the shipped theme, 1280 × 800, typed text `Hi`, the pointer at the centre, the button in its normal state |

Now: system-settings R29: `scene light` and `scene dark` are replaced by
`background light` and `background dark`: the screen with no window, the
pointer at the centre. The card, its text, its field and its button are gone,
so there is no `scene-boxes.txt`; `make update-references` writes
`settings-boxes.txt` and `desktop-boxes.txt` for the smoke test.

### Smoke test

Now: smoke-speed R2 (the config rows run between the kill rows).

As console-shell's [Smoke test](../console-shell/spec.md#smoke-test). The
rows' screendump limits are given in each row. Reference images are
`tests/smoke/references/<name>.png`, taken at 1280 × 800. QMP points are in
screen pixels. The steps take the button's and the field's boxes from
`tests/smoke/references/scene-boxes.txt`, which `make update-references`
writes from the scene's layout at 1280 × 800 and scale 1, and which the
gate's `scene light` case checks against that layout. It has a line for
each box, `<name> <x> <y> <width> <height>`, in screen pixels, `button`
first, then `field`.

Now: system-settings R30: the steps take no box from `scene-boxes.txt`,
which is gone. `cursor follows` moves the pointer to (1000, 560) and `relative
move` matches the background there; `button hover` and `button click` are
gone, and with them the `scene-dark` reference; `typing` and `keyboard
hotplug` type into `Two`'s field, which has the focus from the start;
`settings start`, new, follows `keyboard hotplug`; and `frame time` clicks
System Settings' switch ten times, then `Two`'s button ten times, where it
clicked the card's button and the top window's, so `Two` ends focused.

The rows run with the windows that scene-workers' R66 starts (`One` and
`Two`, and `Solibre` in the second boot), so the references show them.
`display restarts` and `seat restarts` also pass only when no worker or test
client from before the restart remains, their `scene-light` showing both
windows again, and `display falls back` only when no process then runs as
`display`, `display-worker` or `app`. A row that ends the core or the
helper starts as scene-workers' Smoke test says.

Now: toolkit-demo R71 (the second boot's window on top is the demo's, and
its rows follow `frame time at scale 2`).

| Label | Sends | Passes when |
| --- | --- | --- |
| `display at scale 1` | a shell line writing `display scale=1` to the display settings file and `keyboard layout="zz"` to the keyboard settings file, sending `SIGTERM` to the core, and printing the display settings file | the file's line is `display scale=1`, and a new core runs within 5 seconds |
| `scene shown` | screendumps | `scene-light` within 60 seconds |
| `display identities` | a shell line printing, for the processes whose `comm` is `seat-helper` and `display-core`, the `Uid`, `Gid`, `Groups`, `CapPrm`, `CapEff`, `CapBnd`, `CapAmb` and `NoNewPrivs` lines of their status, the owner, group and mode of each runtime folder entry, and the kernel log's lines that start with `display-core:` | the helper's uids and gids are 0, with no groups, `CapPrm` and `CapEff` `00000000000000c0` (`CAP_SETUID` and `CAP_SETGID`, scene-workers' R15), `CapBnd` and `CapAmb` 0, and `NoNewPrivs` 1 (R8). The core's are 100, with no groups and `CapPrm`, `CapEff` and `CapAmb` 0. The entries are as [Runtime folder](#runtime-folder) says. The kernel log holds R14's keymap message |
| `machine keys off` | `echo "keys $(</virtual/processes/sys/kernel/sysrq) $(</virtual/processes/sys/kernel/ctrl-alt-del)"⏎` | a line `keys 0 0` (R59) |
| `cursor follows` | an absolute move to (320, 200) | `cursor-moved` within 5 seconds, in the region of the cursor's bounds at the centre and at (320, 200) |
| `relative move` | a relative move of (200, 0) to the PS/2 mouse | within 5 seconds, a screen match for `scene-light` in the region of the cursor's bounds at (320, 200), outside which it isn't compared (the cursor has left) |
| `button hover` | a move to the button's centre | `button-hover` within 5 seconds, in the region of the button's box |
| `button click` | a left press, then a release | `scene-dark` within 10 seconds |
| `typing` | the keys of `Hi, there!`, then BackSpace | `typed` (`Hi, there`) within 5 seconds, in the region of the field's box |
| `keyboard hotplug` | `device_add usb-kbd,id=kbd2,display=gpu0`; after 3 seconds, the key `x` sent with QMP's `device` `gpu0` (which reaches `kbd2` alone), then Shift held the same way while `y` goes with no `device` (to the PS/2 keyboard); then `device_del kbd2` and a shell line listing the core's descriptors | `typed-hotplug` (`Hi, therexY`) within 10 seconds, in the region of the field's box, then none of the core's descriptors names an input device that no longer exists |
| `frame time` | 120 absolute moves alternating between (100, 100) and (150, 100), each at least 50 ms after the previous; then 10 clicks on the button, each a press and a release 100 ms apart, at least 500 ms after the previous click; 2 seconds later, `cat` of `core/frame-times` | `partial` counts at least 100 and `full` at least 10, within Q3 |
| `idle core` | a shell line that waits 2 seconds, prints the `utime` and `stime` of the core's `/virtual/processes/<pid>/stat`, waits 3 seconds and prints them again | both printings are equal (R29) |
| `display restarts` | a shell line sending `SIGKILL` to the core | a new core within 5 seconds, then `scene-light` within 30 seconds |
| `seat restarts` | a shell line sending `SIGTERM` to the helper | a new helper and a new core within 10 seconds, then `scene-light` within 30 seconds, and the kernel log holds `display-core: lost the seat helper` |
| `display falls back` | a shell line sending `SIGKILL` to the core, then to each new core as it appears, until R35's line appears, at most 4 times | R35's line, then within 10 seconds a `bash` whose controlling terminal is `tty1`, and no helper or core |
| `root listing after display` | as `root listing` | as `root listing` (R49) |

Now: seat-helper-split Smoke test (`display identities`, `seat restarts` and
`display falls back`).

The second boot's step (R43), at 2560 × 1600 and scale 2, where every
box from `scene-boxes.txt` is doubled:

| Label | Sends | Passes when |
| --- | --- | --- |
| `frame time at scale 2` | a shell line that waits up to 60 seconds for `core/frame-times` to exist; then `frame time`'s 120 moves at (200, 200) and (300, 200), and its clicks on the button, with its timings; 2 seconds later, `cat` of `core/frame-times` | `partial` counts at least 100 and `full` at least 10, within Q3's scale 2 limits |

Now: toolkit-demo Smoke test (the second boot clicks the demo's `Count` button and checks the record's title `Demo`).

Now: desktop Smoke test (the title is `Toolkit Demo`, the demo is started by a click on its tile before this row, and the second boot's other rows are the desktop's own).

## Quality requirements

- **Q1:** `scripts/check` and the full `scripts/audit` pass with no floor
  or limit lowered. That means Mull's 80% for every C and C++ test program,
  the 80% gcovr branch floor over our C++ outside tests and over the init,
  and every C++ test program run under AddressSanitizer and
  UndefinedBehaviorSanitizer. Code that needs a real DRM device, input
  device or QEMU display is left out of the floor, as gui-toolchain Q1
  left out gui-check's, and the smoke steps prove it. The design names
  that code. Three outcomes have no run that reaches them, and that is
  accepted: R7's revoke on every copy of a descriptor and its release of
  DRM master, R27's rectangles given to the kernel, and R30. The core's
  text code, which calls FreeType and HarfBuzz, stays under the floor
  (R56).
  Now: seat-helper-split R3, R4 (the unreached outcomes of the device helper's take-back).
- **Q2:** The audit runs a libFuzzer harness over each generated decoder
  (scene-workers Q2, which covers the helper's) and one over the KDL parser
  (R55), each for 60 seconds,
  under AddressSanitizer and UndefinedBehaviorSanitizer, from a committed
  seed corpus. A crash, leak, sanitizer report or timeout fails the audit.
  Now: seat-helper-split Q2, Q3.
- **Q3:** In the smoke boot at 1280 × 800 and scale 1, the `frame time`
  step reads a `partial` p95 of at most 16.0 ms and a `full` p95 of at most
  100.0 ms. In the second smoke boot at 2560 × 1600 and scale 2 (R43),
  `frame time at scale 2` reads a `partial` p95 of at most 33.0 ms and a
  `full` p95 of at most 150.0 ms.
  Now: system-settings R34: the clicks of `frame time` and `frame time at
  scale 2` land on System Settings' switch, the card's button being gone;
  the limits are unchanged.
- **Q4:** The seat helper's sources and `src/services/org.solibre.display/shared/`
  hold at most the lines scene-workers' Q4 gives, counting every line that
  is not blank and not a comment line.
  Now: seat-helper-split Q2, Q3.
- **Q5:** `make smoke-test` still meets console-shell Q1.
- **Q6:** Every new or changed file passes its guide's linters. Kinds with
  no guide, such as the theme, the reference images and the seed corpus,
  go on the scripts' `# No guide` lines.

## Constraints

- **Vendor rule, zero legacy folders and incremental builds** as
  console-shell and gui-toolchain say: no dependency source or generated
  file is edited, and a dependency is adapted only through its build
  options, then the Solibre layer, then a shim.
- **C++:** C++23 on musl with gui-toolchain's flags, `-fno-exceptions` and
  `-fno-rtti`; errors are `std::expected` values. Hierarchy paths come
  from `paths.h`, identities from `identities.h`, and bundle ids from the
  Makefile.
- **Init:** C99, static, on the container's glibc. Its step-import
  allowlist doesn't grow.
- **Earlier tasks:** identities come from `config/identities.kdl`; the
  sandbox helper stays `src/commands/org.solibre.sandbox`; our libudev is
  `src/libraries/org.solibre.udev`; Python tools import as `tools.<pkg>` and run as
  `python -m tools.<pkg>`.
- **Host:** as console-shell: QEMU 11.1 from Homebrew and Bash 4.4 or
  later, plus Docker.

## Assumptions

- The core drives DRM through the kernel's UAPI headers and its own code,
  with no libdrm, since gui.md vendors only libraries outside our core
  work.
- The cursor is drawn into the frame (R16) rather than on a cursor plane,
  as gui.md has the core draw it. QEMU's `screendump` doesn't show a cursor
  plane, so this is how the smoke test can see the cursor. Not chosen: a
  cursor plane, which is cheaper but can't be tested that way.
- The helper and the core write their messages to the kernel log, where
  console-shell R42's level keeps them off the consoles. Not chosen: the
  serial console, where they would break into the smoke session. The
  kernel log takes at most 10 lines in 5 seconds from one writer and drops
  the rest, so a message past that limit is lost.
- A display failure is three ends in a row within 10 seconds of each start.
  Init doesn't try the display again in that boot, as it gives up a
  console. Not chosen: retrying forever.
- When its helper connection ends, the core exits 1 and init starts it
  again (R9), since the helper may have taken its devices back (R7). Not
  chosen: carrying on with devices that may be dead; reconnecting and
  asking again for every device while running.
- The helper makes the runtime folder at its own start, before anything can
  connect. gui.md has it do this on the core's request, but the listening
  socket needs the folder to exist first.
- QEMU gets a USB tablet, so QMP sends absolute positions and `make run`
  needs no grab. A keyboard hotplugged with `device_add usb-kbd` proves
  hotplug.
- The frame-time budgets in Q3 were first estimates for TCG on Apple
  Silicon. The spike measured them, and the user settled them, as the Q3
  User decision says.
- The offline tolerance allows for floating-point differences between the
  gate's arm64 and amd64 builds. The smoke tolerance allows for QEMU's
  scaling and timing.
- The core starts in the `light` variant, and there's no key repeat.
- Spike risks, which the spike settled: DRM dumb buffers and
  damage on QEMU's virtio-gpu under OVMF (simpledrm or efifb may hold
  `card0` first); the core keeping DRM master through the passed
  descriptor, and fbcon drawing nothing over the scene; QMP screendumps and
  input through the USB tablet, and QMP keys sent to one chosen keyboard
  (`keyboard hotplug`); the kernel options R38 needs; Q3's numbers.
- User decision, the helper's decoder (R54, R53): written by hand now and
  fuzzed (Q2), then moved onto the schema generator in `scene-workers`.
  Not chosen: exempting it from the generator for good; bringing the
  generator forward into this task.
- User decision, reaching the helper (R2, R3, R9): the helper listens on
  the helper socket and takes only a peer with `display`'s uid, so the core
  can restart alone, and a restarted helper is reached by a restarted core
  (R9). Not chosen: a socket pair from init, which
  would restart both together and change init's spawn edge.
- User decision, the runtime folder ([Runtime folder](#runtime-folder),
  R53): a root-owned folder, with the helper's socket in `seat/`
  (`root:display` 0750) and the core's files in `core/` (`display` 0755).
  Not chosen: one folder owned by `display`, mode 0711.
- User decision, KDL at run time (R55): our own C++23 KDL v2 parser,
  fuzzed (Q2). Not chosen: vendoring ckdl; compiling the theme at build
  time.
- User decision, text in the gate (R56, Q1): FreeType and HarfBuzz are
  built natively for the gate, so the `text` and `scene` reference cases
  use real Inter. Not chosen: glyph masks made by the tests, with real text
  proven only by the smoke screendumps.
- User decision, the scene ([The scene](#the-scene), R21 to R23): a card
  with a title, a field showing typed text, and a Dark/Light button with
  hover and pressed states. Not chosen: a static card plus a key that
  switches the variant.
  Now: system-settings R9: the card is removed; the screen behind the
  windows is `desktop.background`.
- User decision, scale (R25, [Machine settings](#machine-settings)): a
  `scale` setting in machine settings that accepts fractional values and
  defaults to 1. Not chosen: scale 2 chosen automatically for modes at
  least 2560 pixels wide; always scale 1.
- User decision, `tty1` (R32, R35, R52): no shell runs on `tty1` while the
  display runs; one starts there only after a display failure, and
  console-shell is edited to match.

- User decision, `make run`'s scale (R57, R58, R40, R43): the build puts
  `display scale=2` on the image's main partition, so `make run`'s
  2560x1600 is right-sized out of the box. The smoke session writes
  `display scale=1` and restarts the core before its display steps, so
  they run at 1280x800 and scale 1. The core it stops has run well past 10
  seconds, so the restart doesn't count toward a display failure. Not
  chosen: `make run` defaulting to 1280x800; the smoke test booting at
  2560x1600.
- User decision, the host pointer (R40): it is hidden over `make run`'s
  window, so only the scene's cursor shows, by QEMU's
  `-display cocoa,show-cursor=off`, which the spike proved for the focused
  window; cocoa may show the pointer over an unfocused one, so R40
  requires it hidden only while the window is focused, as the user chose.
  Not chosen: recording that both pointers show; requiring it hidden over
  an unfocused window too.
- User decision, frame times at `make run`'s scale (Q3, R43): Q3 keeps its
  limits at 1280 × 800 and scale 1, and gains looser limits at 2560 × 1600
  and scale 2, measured in a second smoke boot. The spike's last round,
  with integer blending but without the design's cursor masks, damage
  bound and command skipping, measured `partial` p95 12.5 to 14.8 ms and
  `full` p95 22.9 to 24.7 ms at scale 1, and 17.2 to 18.4 ms and 49.1 to
  51.8 ms at scale 2. The scale 1 `partial` limit of 16.0 ms then had
  about 8% headroom, which those three are expected to widen; the user
  chose to keep 16.0 ms. Not chosen: Q3 at scale 1 only; Q3 at scale 2
  only; raising the scale 1 `partial` limit.
- User decision, input descriptors (R4): event devices are opened with the
  access mode libinput asks for, read-write, as systemd-logind's
  `TakeDevice` and seatd do, so libinput can set keyboard LEDs such as
  Caps Lock's; R7's `EVIOCREVOKE` still takes them back. Not chosen:
  read-only event devices, which stop a compromised core writing events
  into the kernel's input core but leave the LEDs dark.
- User decision, SysRq and Ctrl-Alt-Del (R59): both are turned off, so a
  compromised core that writes those keys into its read-write event
  devices can't reboot, crash or power off the machine. Event devices stay
  read-write and the LEDs work. Not chosen: keeping both keys and
  recording that cost.
- The helper keeps uid 0 after R8's drop, and uid 0 keeps powers that need
  no capability: it can signal any uid-0 process, including init, which
  acts on `SIGUSR1`, `SIGUSR2` and `SIGTERM` from any sender (a power-off,
  a halt or a reboot), and it can write any root-owned file with an owner
  write bit. A decoder bug could use them. This is accepted until the
  out-of-scope sandbox (a mount namespace or seccomp) closes it. Not
  chosen: a dedicated uid with only `CAP_DAC_OVERRIDE`, which trades the
  signals for wider file access.

## Open questions

None.

## Change log

| Date | Ids | Change | Why |
| --- | --- | --- | --- |
| 2026-11-13 | Q4 | Q4 is the plain count of every non-blank, non-comment line in the helper's sources and in `shared/`, at most 1,600. | user decision after batch 1: the helper and shared/ are 1,583 lines by the plain count. |
| 2026-11-12 | R39, `keyboard hotplug` | The graphics device is named `gpu0`. The hotplugged keyboard is `usb-kbd,id=kbd2,display=gpu0`, the first key and the Shift go with QMP's `device` `gpu0`, and `y` goes with none. | The spike found `input-send-event`'s `device` is a graphics device's id, not a keyboard's: `kbd2` is `DeviceNotFound`. Input with no `device` goes to the newest unbound keyboard handler, and input with `device` goes to the keyboards bound to that graphics device by `display=`. This reaches one chosen keyboard (the bound USB one) and the PS/2 one separately. |
| 2026-11-13 | R8, `display identities` | The helper sets `no_new_privs` and drops every capability once the runtime folder is made; the smoke step checks it. | spike-1 security-reviewer 3: a decoder bug would otherwise be full root. |
| 2026-11-13 | Messages | The helper gains `seat-helper: <what failed>: <strerror>` for any other fatal error. | spike-1 spec-reviewer 13: the helper's signalfd, listen and capability failures had no message. |
| 2026-11-13 | Theme file | A font's bundle follows the bundle id rule and its file isn't `.` or `..`; a role may name a token defined later, and `unknown token` is a whole-file check; a role the scene doesn't use is ignored; a variant defined twice is `duplicate`, its `<where>` its name. | spike-1 security-reviewer 4 (a path outside the fonts folder), spec-reviewer 24 (rules the table left open). |
| 2026-11-13 | The scene | The background is drawn opaque; each text's box has a width. | spike-1 bug-reviewer 12 (a translucent background makes R28 fail), spec-reviewer 23 and bug-reviewer 13 (R19's clip had no box). |
| 2026-11-13 | R27, Damage | Each damage set holds at most 16 rectangles, past which they become their bounding rectangle. | spike-1 performance-reviewer 2, resource-leak-reviewer 2: damage grew with input while a flip was pending. |
| 2026-11-13 | Frame times | Frame times are rounded to 0.1 ms before ranking; a failed write is retried no sooner than 1 second later. | spike-1 resource-leak-reviewer 1 (samples grew with uptime), spec-reviewer 11 and bug-reviewer 1 (a failed write spun). |
| 2026-11-13 | R42, Smoke test | The smoke steps take the button's and field's boxes from `tests/smoke/references/scene-boxes.txt`, written by `make update-references` and checked in the gate. | spike-1 architecture-reviewer 8, spec-reviewer 28, bug-reviewer 14: the field's box depends on Inter's metrics, which the smoke script can't compute. |
| 2026-11-13 | Smoke test | The file has a line for each box, `<name> <x> <y> <width> <height>`, `button` first, then `field`. | The rebuild: the file's format was left open, and the smoke script reads it. |
| 2026-11-13 | Assumptions | The kernel log's rate limit is noted. | spike-1 spec-reviewer 30. |
| 2026-11-13 | R40, Assumptions | The host pointer is hidden over `make run`'s window; the assumption that the spike confirmed it is dropped; a User decision entry. | spike-1 spec-reviewer 14: the spike couldn't prove it; the user chose to require it. |
| 2026-11-13 | Q3, R43, Smoke test, Assumptions | Q3 gains limits at 2560 × 1600 and scale 2 (`partial` p95 33.0 ms, `full` p95 150.0 ms), measured by `frame time at scale 2` in a second smoke boot; a User decision entry. | spike-1 performance-reviewer 1, spec-reviewer 29: `make run`'s scale had no limit; the user chose both scales with separate limits. |
| 2026-11-13 | Assumptions | A User decision entry: event devices stay read-write. | spike-1 security-reviewer 2, rejected by the user so keyboard LEDs work. |
| 2026-11-13 | R43, R58, Scope | Each smoke boot runs on its own fresh scratch copy of the image; R58 edits filesystem-hierarchy's R36 and `make smoke-test` row to match. | spike-2 spec-reviewer 1: the second boot needs the shipped settings, which contradicted filesystem-hierarchy's one scratch copy. |
| 2026-11-13 | R40, Assumptions | The host pointer is hidden while the window is focused; the User decision names `-display cocoa,show-cursor=off`. | spike-2 spec-reviewer 2 and 3: the spike proved the focused window only, and found the option; the user confirmed the focused-window rule. |
| 2026-11-13 | Assumptions | The Q3 User decision records the spike's last-round numbers, the scale 1 `partial` limit's thin headroom, and the user's choice to keep 16.0 ms. | spike-2 spec-reviewer 4, answered by the user. |
| 2026-11-13 | Theme file | Each problem names its `<where>`. | spike-2 spec-reviewer 5: `unknown token`'s `<where>` was left open. |
| 2026-11-13 | Definitions | A full frame is one whose damage covers more than half the screen. | spike-2 performance-reviewer 2: a burst's bounding rectangle, nearly the whole screen, counted as partial. |
| 2026-11-13 | Messages | The helper prints `cannot take back <path>` when `EVIOCREVOKE` or `DROP_MASTER` fails, and carries on. | spike-2 security-reviewer 2: R7's take-back rests on a kernel detail nothing checked. |
| 2026-11-13 | R59, R46, R52, Scope, Smoke test, Assumptions | SysRq is off from boot and init disables Ctrl-Alt-Del; `machine keys off` checks both; console-shell's Ctrl-Alt-Del line follows; a User decision entry. | spike-2 security-reviewer 3, decided by the user: a compromised core could write those keys into its read-write event devices. |
| 2026-11-13 | Assumptions | The helper's remaining uid-0 powers are recorded as accepted until the sandbox work. | spike-2 security-reviewer 1. |
| 2026-11-13 | R43, R58, Scope | The second UEFI boot gets the whole-log checks and the direct boot runs last; R58 edits filesystem-hierarchy's direct-boot assumption to match. | spec-4 spec-reviewer 1: the boot order and the second boot's checks were open. |
| 2026-11-13 | R7 | R7's take-back outcome holds unless the take-back fails, as Messages says. | spec-4 spec-reviewer 2. |
| 2026-11-13 | Theme file | The order within one whole-file check is given. | spec-4 spec-reviewer 3. |
| 2026-11-13 | Assumptions | The Q3 budget and spike-risk lines are in the past tense, settled by the spike. | spec-4 spec-reviewer 4. |
| 2026-11-13 | R51, R52 | `make run`'s serial port is `-serial mon:stdio`: the README says Ctrl-C interrupts the command and Ctrl-A then X quits QEMU; console-shell's R36 and R40 follow. | User decision: serial Ctrl-C goes to the guest. |
| 2026-11-13 | R15 | An absolute fraction is multiplied by the screen's width and height, not by one less, so the tablet's range (which libinput scales to under 1) reaches the last pixel and QMP's pixel points land on their pixel. | rebuild-1 bug-reviewer 1: the pointer lagged the host pointer by up to 2 pixels and `cursor follows`' boxes missed its left column and top row. |
| 2026-11-13 | R16, Damage | Pointer motion that stays on one device pixel gives no frame; the Damage row says the pointer moved to another pixel; the button's state still follows the pointer. | rebuild-1 spec-reviewer 3 (the code's choice was sound and the spec silent), bug-reviewer 4 (a move within one pixel can cross a fractional button edge). |
| 2026-11-13 | The scene | The typed text's box is cut to the field's box. | rebuild-1 bug-reviewer 3: a body font taller than the field drew outside the damage, so a partial frame differed from a full redraw. |
| 2026-11-13 | `open` table | Row 2 first refuses a path that doesn't begin with `/virtual/devices/` by its components, before any link is read, so the helper reads nothing outside that folder as root. | rebuild-1 security-reviewer 2: `/root/x/../../virtual/devices/...` told a compromised core whether `/root/x` exists. |
| 2026-11-13 | R3 | The helper sends its replies without waiting, and ends a connection whose reply can't be sent. | rebuild-1 security-reviewer 1: a peer with the display's uid that never read its replies could hold the root helper in `sendmsg` and stop it honouring SIGTERM. |
| 2026-11-13 | R8 | R8's list of what the helper opens includes the two folders it resolves the runtime folder's entries and the devices from. | rebuild-1 spec-reviewer 7. |
| 2026-11-13 | Messages | A failure of libudev, libinput or xkbcommon, which give no errno, prints their short description in place of `<strerror>`. | rebuild-1 spec-reviewer 5, architecture-reviewer 1. |
| 2026-11-13 | R26 | The DRM code may zero a new buffer before its first frame. | rebuild-1 spec-reviewer 6: `Screen::Start` clears buffer 0 with a memset, which the kernel's zero fill can't be relied on to make unnecessary. |
| 2026-11-13 | Smoke test | `frame time` and `frame time at scale 2` send 120 moves, not 100, and the minimum of 100 `partial` frames stays: the first move after start draws a whole-screen buffer, and the first press, so a perfect run gave 101 with one frame of margin. The limits of Q3 are unchanged. | rebuild-1 spec-reviewer 2, bug-reviewer 2. |
| 2026-11-14 | `open` table | Row 2 refuses a walk that reaches a place neither in `/virtual/devices/` nor above it before reading anything there (so `..` in the request, or in a link, can't make the helper read outside), in place of the check of the request's first components; the open itself is `openat2` beneath the devices folder with `RESOLVE_BENEATH`, `RESOLVE_NO_SYMLINKS` and `RESOLVE_NO_MAGICLINKS`. | rebuild-2 bug-reviewer 1: `/virtual/devices/../../root/x/../../virtual/devices/...` passed the component check and told the core whether `/root/x` exists. |
| 2026-11-14 | R16 | Motion within one device pixel gives no frame for the cursor; a change of the button's state still damages the button's box. | rebuild-2 spec-reviewer 1: R16 read as no frame at all, against the Damage table. |
| 2026-11-14 | Scope | Scope lists test-scaffolding's R20 (the audit containers' capabilities), which display-core edits for Q1. | rebuild-2 spec-reviewer 2. |
| 2026-11-14 | The scene | Only the typed text's clip is cut to the field's box; its box and so its baseline are not, and stay where the font centres them. | rebuild-2 bug-reviewer 2: cutting the box moved the typed text down when the font was taller than the field. |
| 2026-11-14 | R8 | R8's list of folders the helper opens includes `/virtual/devices/`, which each open takes a descriptor for. | rebuild-4 spec-reviewer 1. |
| 2026-11-15 | Runtime folder, R60 | The table gains `apps/`, `apps/socket`, `workers/`, `workers/<pid>` and `core/windows`, as scene-workers' Runtime folder gives them; the helper makes `apps/` and `workers/` and empties `workers/`. | scene-workers R14 and R60. |
| 2026-11-15 | R6, R54 | R6 and R54 point to scene-workers' R4, R5 and R8: the helper's messages are decoded by the `seat` interface's generated decoder, and a message that it rejects or that R5 doesn't allow ends the connection. | scene-workers R60. |
| 2026-11-15 | Helper requests | The section names the `seat` interface's messages (`open`, `close`, `opened`, `reply`) in place of its own byte layout; the `open` table is unchanged. | scene-workers R60. |
| 2026-11-15 | R8, `display identities` | R8 points to scene-workers' R15 for what the helper starts, signals and opens, and for the two capabilities it keeps; the `display identities` row expects `CapPrm` and `CapEff` `00000000000000c0`. | scene-workers R60. |
| 2026-11-15 | Q4 | Q4's limit is the one scene-workers' Q4 gives. | scene-workers R60, and the user's decision to raise it to 2,250. |
| 2026-11-15 | Q2, R53 | Q2's harness over the helper's decoder becomes scene-workers' Q2, one for each generated decoder; R53's Protocol line is removed by scene-workers R61. | scene-workers R60. |
| 2026-11-16 | R13 | R13 points to scene-workers' R19: the core also holds the app socket, app connections, core channels and the descriptors workers send it. | scene-workers R60. |
| 2026-11-16 | R25 | The core rounds the scale to the nearest 1/256 once, and the card, the windows and the `theme` message use the rounded scale. | scene-workers R60, and the Definitions' scale. |
| 2026-11-17 | Smoke test | The rows run with scene-workers' startup windows; the restart rows check that no worker or test client remains, and `display falls back` that no process runs as a display identity; rows that end the core or the helper wait as scene-workers says. | scene-workers R60 and R66. |
| 2026-11-19 | see Now lines | The requirements that name the seat helper gain `Now: seat-helper-split ...` lines, as that spec's Requirement map says. | seat-helper-split R32. |
| 2026-11-15 | R32 | Init starts the config server before the seat helper. | config-service R71. |
| 2026-11-22 | Frame times | The file gains `Now: toolkit-demo` for its two lines over every worker's `draw-time`. | toolkit-demo R68 (build batch 1). |
| 2026-11-23 | Theme file | The table gains `fallback` nodes and duration roles, and `missing role` the new roles, as a `Now: toolkit-demo R60` line says. | toolkit-demo R68 (build batch 2). |
| 2026-11-26 | Out of scope, Damage | Out of scope names the core's resizing of windows, and Damage gains the row for a resize, as `Now: toolkit-demo R47` lines say. | toolkit-demo R68 (build batch 6, entry 6.5). |
| 2026-11-26 | R43 | The second boot's steps gain the demo's rows, as a `Now: toolkit-demo R71` line says. | toolkit-demo R68 (build batch 7, entries 7.3 and 7.4). |
| 2026-11-26 | R42 | `make update-references` also rewrites the demo's images and `demo-boxes.txt`, as a `Now: toolkit-demo R70` line says. | toolkit-demo R68 (build batch 7, entry 7.1). |
| 2026-11-26 | R16, The scene, Damage | The cursor takes the I-beam and the two-headed arrows as well as the arrow, and a change of shape damages the old and new bounds, as `Now: toolkit-demo R50` lines say. | toolkit-demo R68 (build batch 5). |
| 2026-11-26 | Smoke test | The introduction gains a `Now: toolkit-demo R71` line: the second boot's window is the demo's, and the demo's rows follow. | toolkit-demo R68 (build batch 7, entry 7.8). |
| 2026-11-27 | Smoke test | The second boot's row gains a `Now: toolkit-demo` line: it clicks the demo's `Count` button and checks the title `Demo`. | toolkit-demo R68 (rebuild-1 project-docs-reviewer 2). |
| 2026-11-28 | Theme file | A `Now: desktop R59` line: `missing role` also names the desktop's additions, after toolkit-demo's. | desktop R67 (rebuild-1 entry 8). |
| 2026-11-30 | R40, R43, Smoke test | `Now: desktop` lines: `make run` ends showing the desktop over the card; the second boot's rows gain the desktop's, and the demo's title is `Toolkit Demo`. | desktop R67 (rebuild-6 entries 43, 44 and 47). |
| 2026-12-06 | Q2 | Each fuzz harness explored runs at least 60 seconds from its seed corpus and its fuzz corpus, and an unchanged harness replays them instead; `FUZZ_ALL=1` explores every harness | fuzz-memory R1 to R6, R20. |
| 2026-12-09 | R16, R18, R21 to R24, R40, R43, Out of scope, The scene, Damage, Q3, User decisions | `Now: system-settings` lines: the card is removed, the variant is kept in the config server and the core starts in it, and the smoke test's clicks land on System Settings' switch | system-settings R27. |
| 2026-12-12 | Edition layout | A `Now: system-settings R21` line: the core links the config library statically and needs no library more | system-settings R21, R27 (build batch 5). |
| 2026-12-13 | R47, R48, R56 | Each gains `Now: mutation-scope R36.` (every bats test, and the checks that ran them, were removed) | mutation-scope R40 |
| 2026-12-13 | R44, Smoke test | Each gains `Now: smoke-speed` (R4: the comparisons go to one image comparer; R2: the row order) | smoke-speed smoke-speed R15. |
| 2026-12-13 | Reference cases, Smoke test | `Now: system-settings` lines: `background light` and `background dark` replace `scene light` and `scene dark`, `scene-boxes.txt` is gone, and the first boot's steps aim at `Two`'s field, System Settings' switch and the background | system-settings R29, R30, R27 (build batch 6). |
| 2026-12-13 | Scope, R50, R51, R57, R58, Q4, Constraints | Paths moved by source-layout. Renamed by source-layout. | source-layout R14, R36. |
| 2026-12-16 | R16, The scene | Each gains a `Now: toolkit-parts R74` line: the cursor is also the pointing hand | toolkit-parts R2, R74. |
| 2026-12-18 | R16 | The curved outline reworded, with a `Now: toolkit-parts` line | toolkit-parts R2 (rebuild-1 project-docs-reviewer) |
