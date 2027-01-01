# Architecture: the Solibre GUI

The agreed design for Solibre's graphical system: the display service, the
widget toolkit and the desktop. Every GUI task builds from this document.
A task that finds part of it can't work raises that as an open question
for the user, and changes this document first.

## Goals

- **Built in house:** the display service, the widget toolkit and the
  desktop environment are ours. Third-party libraries are used only
  outside our core competencies, such as glyph rasterizing, text shaping,
  input devices and SVG. They're vendored pristine, never modified.
- **Themeable:** the whole system's look comes from one theme, and
  changing it repaints every app at once.
- **GUI first:** the interface stays responsive when an app is busy, hung
  or crashed, as on Apple's systems. A button still reacts when pressed,
  a list still scrolls, and a dead app's window stays on screen until it's
  closed. A busy or hung app's fields, text areas and grids take no typing
  until it handles the keys, which wait for it in order, as on macOS. Its
  sliders, pointer areas, switches, checkboxes, radio groups and dividers
  wait the same way: nothing they show changes until it handles the clicks,
  presses, drags, releases and keys kept for it.

## Layers

From the hardware up:

| Layer | Process | Job |
| --- | --- | --- |
| Linux | kernel | DRM/KMS for display output, evdev for input |
| Display core | `org.solibre.display`, one process | Owns the screen and input; composites; draws the cursor and window decorations; routes input between windows; runs window-level animations; broadcasts the theme; watches the workers |
| Scene workers | `org.solibre.display`, one sandboxed process per app connection | Holds one app's scene; does its layout, theme resolving and service-side behaviors; draws its windows into shared buffers, the text the toolkit edited and placed the caret in included |
| Toolkit | `org.solibre.toolkit`, a library in each app | Gives apps window kinds (normal, panel window, About and pop-up), the stock widgets (among them the sidebar list, split view, page stack and stack sidebar, checkbox, radio group and select, the slider and the pointer area, progress bar, group box, collapsible section and number field, and a tooltip on any widget), the pop-up menu, dialogs (input and progress dialogs among them), the hooks that use the undo library's stack (ready-made Undo and Redo, fields joining it) and every UI part more than one app could use (ADR 0021), edits the text of fields, text areas and grids and lays it out, with the worker's code, to place the caret, and turns them into scene descriptions and protocol messages |
| Memory library | `org.solibre.memory`, public, one header with no shared library | The memory port, which says when it can't give memory, and the containers over it that report the same; the toolkit, the apps and the libraries below them allocate through it (ADR 0036) |
| Undo library | `org.solibre.undo`, public, a shared library with no UI | The undo stack: steps that reverse a change and register their redo, grouped by turn, with names, a limit and a clean mark; the toolkit ends its turns and shows its names in the Edit menu, and any app may use it alone |
| App framework | `org.solibre.app-framework`, public, a shared library | The document layer (open documents, the `File` and `Edit` menus, saving, closing) and the Save and Open windows, over the toolkit, the undo library and the two file libraries; Text Editor and Spreadsheet link it and none of the file libraries |
| File chooser | `org.solibre.file-chooser`, a public library in each app that shows folders; the file-operations library below it is public too | A shared UI part outside the toolkit: the folder list, path bar, sidebar, Go to Folder and the ready-made Save and Open windows, which an app reaches through the app framework's `MakeFileChoosers` (its `FileChoosers` port, so the file portal can answer in their place, ADR 0030, 0035), or directly by linking the two libraries |
| Apps | one process each | App logic: what a click does, what text means |
| Desktop | `org.solibre.desktop`, one client with extra rights | The menu bar and the dock, drawn from what the core tells it of the apps and the focused app's menus |

The display core and the scene workers together are the display service.
The service draws every pixel of the UI; apps describe it.

## Scene and theme model

- **Retained scene tree:** an app, through the toolkit, sends each
  window's composition as a tree of nodes: boxes, shapes, fills, borders,
  text, images and raw surfaces. It also sends regions that report
  interactions, such as clicks within a boundary. The worker keeps the
  tree and draws it whenever needed, without asking the app.
- **Layout:** the worker lays a window out as CSS flexbox does, for the
  properties the scene lists (direction, justify, align, gap, padding, grow,
  shrink, size bounds and alignment of one item), so its behaviour is known
  and testable. A child may also be overlaid on its parent's bottom leading
  corner, outside the flow and drawn above its siblings, as the short
  status bar is (Now: toolkit-polish R27).
- **Atomic commits:** an app batches changes to its tree and commits them
  as one transaction, so the service never draws half an update.
- **Theme tokens:** node properties name theme tokens or roles, such as
  `fill: accent` or `border: control.border`, not concrete values. The
  worker resolves them against the current theme. An app may give a
  concrete value for one property when it needs to, as an explicit
  opt-out.
- **Themes are KDL files:** named tokens for colours, radii, spacing,
  fonts and motion durations, with light and dark variants, and a map
  from roles to tokens.
- **A theme change** is broadcast by the core to every worker, which
  resolves, lays out and repaints its app again. Hung apps change too,
  because the app takes no part. The chosen variant, light or dark, is
  kept in the config service, so the core starts in it, and only an app
  holding the theme right, claimed in its built-in manifest, may change it.
- **Layout runs in the worker:** apps declare structure and constraints
  in a flexbox-like model, and the worker computes positions and sizes.
  So a theme, font or scale change lays out every app again, hung ones
  included. The toolkit in the app lays out text too, with the worker's
  code, to edit it: it needs the caret's place, and the worker draws.
- **Logical units:** apps and themes work in logical units. The service
  renders at each display's scale, fractional scales included, crisply,
  since it draws everything itself.
- **Raw surfaces:** a node can hold a buffer the app draws itself, for
  games, video, web views and custom canvases. It's composited like any
  other node. There's no Wayland or X11 compatibility.
- **Accessibility is designed in:** nodes carry roles and labels from the
  first milestone, which theming needs anyway, and focus moves by
  keyboard. The screen-reader API comes in a later phase, from the same
  tree.

## Service-side behaviours and bindings

The worker runs these for its app with no round trip to the app:

- **Visual states:** hover, pressed, focus and disabled.
- **Scrolling:** of content the worker holds, with momentum. The app fills
  in more content on demand, such as the rows of a long list.
- **Animations:** transitions and timed animations the app declares.
- **Tooltips:** the worker shows a widget's tooltip after a delay, inside
  the window, placed to stay within its edges.

Actions still need the app. What a click does, such as saving a file, is
the app's job, so a hung app's button lights up but does nothing.

**Sliders, pointer areas, switches, checkboxes, radio groups and dividers
are the toolkit's, in the app; the worker draws and forwards.** The toolkit
decides a slider's value from the presses, drags, releases and keys the
worker sends it, and the worker draws the slider as the app last sent it,
holding no value. It decides in the same way whether a switch is on, what a
checkbox or radio group holds, from clicks and a group's arrow keys, and
how wide a divider makes its pane, from its presses and drags. Of a pointer
area the worker only forwards the events, for the app to act on. None of
them changes until the app handles them (ADR 0039, ADR 0048).

**Text editing is the toolkit's, in the app; the worker draws.** Caret,
selection, typing and undo steps in text fields, multi-line text areas and
grids are edited by the toolkit, which lays the text out with the worker's
code to place the caret, and tells the worker what to draw. The worker draws
the caret and selection and scrolls, keeps the blink and hover, and edits
nothing; the toolkit counts every press, a grid's too, by its time (ADR
0039). Keys, presses and focus reach the app in order,
so a busy or hung app takes no typing until it handles them, as on macOS.
The app can amend or reject an edit, such as a number field that refuses
letters. Text is edited with Super and Alt as on a Mac, Ctrl being left to
apps. Input methods stay deferred.

- **Bindings:** a small, bounded declarative binding language runs in the
  worker for state that follows other state it holds, such as a shadow that
  shows once a list is scrolled from its top. It's limited so it never
  becomes a general programming language.
- **Full control:** editors that need it, such as code editors, use a raw
  surface, every text model now being the app's.
- **Not responding:** when an app doesn't answer within a timeout, the
  service marks its window as not responding, in its title bar, and the
  window can still be closed. The timeout is 5 seconds, counted from a ping
  that follows a message to the app, and the marked window stays live: hover,
  scrolling and animation go on, since the worker does them; typing,
  sliders, pointer areas, switches, checkboxes, radio groups and dividers
  wait for the app.

## Isolation, uids and crash survival

- **One worker per app connection.** When an app connects, the core starts
  a scene worker for it and hands it the app's socket. Apps never hold a
  connection to the core. A worker has the same blast radius as its app:
  a malformed message, a hostile font or a huge SVG can only crash that
  app's worker. The core keeps the window's last frame, marks it, and can
  start a new worker.
- **Separate system user ids:** the display core, the scene workers and
  apps each run as their own system uid and gid, with no extra groups.
  While everything runs as uid 0, an app could `ptrace` the core or read
  any worker's memory, which would defeat the isolation. So these ids
  come before the GUI. They're a slice of the accounts work: there's no
  login. There is one built-in user, `user`, whose home folder, owned by
  `app`, holds the folders of filesystem-hierarchy.
- **Init starts services as a given identity:** init can start a service
  as a given uid and gid, with no supplementary groups. Init itself stays
  uid 0.
- **Two helpers hold the root powers, split by the powers each needs:** the
  display core runs as `display` with no capabilities. What it can't do as
  an ordinary user is done by two small separate programs in the display
  bundle, each started and supervised by init as root, each with its own
  socket that only the core can reach, its own versioned interface and its
  own fuzzer. A crash of either leaves the other, the core and the windows
  on screen running, and the core reconnects to it.
  - The **device helper** opens the screen (DRM) and input devices and
    passes their file descriptors to the core, including devices
    plugged in later, takes them back when the core asks or goes away, and
    creates the display's runtime folder,
    `/virtual/runtime/machine/org.solibre.display/`, with the owners and
    modes the core and workers need. It holds
    `CAP_CHOWN` only while it makes the folder, then no capability at all.
    It sets `no_new_privs`, makes itself non-dumpable (so the process helper,
    also root, can neither trace it nor take its descriptors) and enters a
    seccomp allow-list that closes signals, owner and mode changes and any
    process start. It stays uid 0 because devtmpfs makes every DRM and input
    node `root:root` 0600 at boot and on hotplug, so only their owner opens
    them; opening, taking master, `EVIOCREVOKE` and the opener's
    `DRM_IOCTL_DROP_MASTER` need no capability. A crash of it leaves the
    core its screen and input descriptors; the core opens its input again
    through the new helper.
  - The **process helper** alone keeps `CAP_SETUID` and `CAP_SETGID`. It
    starts scene workers as `display-worker`, apps as `app` and the desktop as
    `desktop`, each with no extra groups, signals and kills those and no
    other process, and sweeps
    the leftovers. A new process helper claims the workers and apps the core
    lists, so a crash of it ends none of them.

  The process helper, holding `CAP_SETUID`,
  can in effect do anything root can, and is kept safe only by its size, its
  fuzzer and its narrow interface; the device helper's seccomp list and path
  rules confine it instead. Those Landlock rules allow it only to read, write
  and run device `ioctl`s on the nodes beneath `/virtual/devices/dri` and
  `/virtual/devices/input`, and to remove a file in `seat/`, its own socket
  and the process helper's included; it reads `/virtual/kernel` with no rule,
  and everything else it opens to read or write, makes, removes or truncates
  fails with `EACCES`. As uid 0 it can still write events into any input node
  (the reason `CONFIG_MAGIC_SYSRQ_DEFAULT_ENABLE` is `0x0`) and unlink
  `seat/processes`.

  Neither does anything else, so each stays small enough to review and fuzz
  in full. It's the seatd and logind model, and how Chrome launches its
  sandboxed processes. Not chosen: init taking those requests itself, which
  would put a request socket in PID 1, whose crash panics the kernel; the
  core keeping `CAP_SETUID`, `CAP_SETGID` and `CAP_KILL`, since `CAP_SETUID`
  lets it become root; one helper with both jobs, whose crash would end
  the core and every window, and which would hold `CAP_SETUID` beside the
  device descriptors; and a private mount namespace for the device helper,
  whose path rules (Landlock) confine it without one.
- **Sandboxed workers:** a worker drops to a fixed seccomp syscall
  allow-list once it's set up. It holds no files beyond what it was given,
  no other app's data and no input from other windows. The desktop's worker
  is the one exception to "no other app's data": it holds only the found
  apps, their states and window counts, the focused app's menus and
  Settings state, and `dismiss`, nothing more; it stays sandboxed, and the
  core validates everything it sends. A sandbox helper in
  `src/` does the dropping, for use by any of our processes.
- **The core trusts no worker:** it validates every size, count and
  buffer a worker sends, since a compromised worker is untrusted.
- **A stuck worker is caught:** the core's watchdog notices a worker that
  misses its frame deadlines, and can kill it. It can't freeze the screen.
- **Bounded core:** the core's allocations are bounded, so a flood of
  requests can't kill it. A worker that runs out of memory only takes its
  app's UI with it.
- **Core crash survival (M2, designed in from M1):**
  - workers outlive the core, and init, as PID 1, adopts and reaps them;
  - each worker publishes a reconnect socket in the service's runtime
    folder, `/virtual/runtime/machine/org.solibre.display/`;
  - the core keeps a small state record in that folder: window stacking,
    focus and positions;
  - a restarted core takes the display again (DRM master), re-adopts the
    workers, restores the stacking and focus, and asks every worker for a
    fresh frame;
  - each window comes back in place, with its app still running.

- **Leftovers in M1:** until M2 lets workers outlive the core, the process
  helper ends every `display-worker`, `app` and `desktop` process when the core's
  connection ends or it is told to stop, and init ends the `display`
  identity's processes before it restarts the core, and all four
  identities' before it gives `tty1` a shell. A restart of a helper alone
  is preceded by no sweep.

M1 already does the socket handoff and has the runtime folder, so M2 needs
no protocol change.

## Protocol

- **Defined by a schema:** our own interface description, in KDL, from
  which a generator emits the C++ encoders and decoders. Every parser of
  untrusted data comes from the one generator, so it can be reviewed and
  fuzzed in one place. The one exception for now is the config service's
  protocol, hand-written in its bundle and fuzzed, until a later task moves it
  onto the generator.
- **Versioned interfaces:** each interface has an explicit version, and
  the two sides agree on versions when they connect. The `app` interface
  is at version 14 and the `worker` interface at version 13 (Now:
  canvas-slider Interfaces; steadier-speed-checks R19, R21;
  controls-state-in-app-part-1 Interfaces).
- **Transport:** a Unix socket for messages. Bulk data, such as images,
  raw surfaces and long text, goes in `memfd` shared memory, whose file
  descriptors are passed with `SCM_RIGHTS`.
- **Clipboard and drag and drop** are brokered by the core, since they
  cross apps. The text clipboard comes later, in a task of its own. Drag
  and drop comes later, with its protocol designed now.

## Input and output

- **Output:** the core drives the screen through DRM/KMS.
- **Input:** libinput and xkbcommon, third-party and unmodified.
  - libinput expects `libudev`, so we write our own `libudev`-compatible
    library in `src/`, backed by `/virtual/kernel` and `/virtual/devices`.
    It works out udev's `ID_INPUT_*` properties from each device's
    capabilities and gives hotplug events.
  - libinput's quirks data and xkbcommon's keymap data are pointed into
    bundles through their build options only.
- **Input routing:** the core works out which window is under the pointer
  and which has keyboard focus, and hands each event to that window's
  worker. Only the focused window's worker gets key events. Each pointer
  event carries the time of the input event that made it, and the worker
  counts a window's clicks by those times, so a double click is two clicks
  of count 1 and 2 however busy the app is.
- **Startup:** init starts and supervises the device helper, then the
  process helper, both as root, and then the display core as `display`,
  which starts only while both helpers run, restarting each on its own as it
  does the shells. The core owns the screen. The
  serial shell stays. If the core can't start or keeps crashing, init
  falls back to the `tty1` text shell. There's no virtual terminal
  switching yet.
- **Windows:** floating, moved and resized by the pointer. The service draws
  the decorations, so they're always themed and a hung app can always be
  closed. Snapping and tiling come later.
- **App lifecycle:** apps are bundles under `/applications` (and the
  edition's) with a `manifest.kdl` that gives their id, name, icon and entry
  point, and any rights they claim. The core finds them at its start, starts them through the process
  helper (the desktop's dock asks it to) and knows each by its manifest, and
  starts each one's worker as it connects.

## Desktop

- **App-centric:** an app is one process with one
  event loop for all its windows. The toolkit isn't thread-safe, though an
  app may run threads for background work.
- **Apps outlive their windows:** quitting an app closes all its windows.
  Its last window closing leaves it running, in the dock and the menu bar,
  until it quits.
- **A global menu bar** shows the focused app's menus. The app declares
  them, and they're drawn without it, so they open while it hangs.
- **A dock** shows every app.
- **About:** the app menu's About opens the app's own About window.
- **Desktop shortcuts use Super,** leaving Ctrl to apps.
- **Apps may open documents:** an app asks the core to open one, and the
  core picks the found app by the document's format: the one whose manifest
  says it opens that format, text or CSV. Files asks the core this way to
  open a document.
- **Icons are SVG files,** rasterised on the host at build time at 1× and
  2×, and shown through surface nodes.

## Text and fonts

- **Third-party:** FreeType rasterizes glyphs and HarfBuzz shapes text.
  Layout, line breaking, bidi and rendering are ours, using light
  libraries for line breaking and bidi rather than ICU: libunibreak for line,
  word and grapheme breaks and SheenBidi for bidi.
- **Fonts:** Inter (OFL) for the UI, Noto Sans for other scripts, Noto
  Color Emoji, and JetBrains Mono (OFL) for monospace. Each is a font
  bundle.

## Rendering

- **A CPU renderer first,** behind a renderer interface, so it works in
  QEMU on Apple Silicon, which emulates x86 and gives the guest no 3D. A
  Vulkan backend, through Mesa, comes later for real hardware.
- **Damage tracking from the start:** only regions that changed are
  redrawn. QEMU runs at a modest resolution for now.
- **Worker output** stays behind the renderer interface: pixels now, and
  later validated draw lists for one GPU process, since a GPU context per
  worker would be too heavy.

## Language and code

- **C++23** for the service, the toolkit and the desktop, built with
  `-fno-exceptions`. Errors are `std::expected` values.
- **Safety rests on engineering:**
  - a libFuzzer harness for every generated decoder, run time-boxed in the
    audit;
  - tests also run under AddressSanitizer and UndefinedBehaviorSanitizer;
  - a clear line between untrusted client data and the service's own
    state.
- **Settled by `gui-toolchain`:** the C++ runtime on musl is LLVM's libc++
  and libc++abi 18.1, built with Clang 18 as one shared `libc++.so.1`;
  RTTI is off; and the third-party libraries are built from source with our
  toolchain, as musl, Bash and toybox are: out of tree as shared libraries
  that find one another through absolute `RUNPATH` entries.

## Testing and quality bars

- **The CPU renderer** is tested offline against reference images.
- **The smoke test** boots QEMU, sends mouse and key events through QMP,
  and compares screendumps with references, within a tolerance.
- **Kept bars:** Mull's 80% and the 80% branch coverage floor, for C++ as
  for C.
- **Frame time:** measured in QEMU at a fixed resolution, against a budget
  each rendering task sets.
- **Every task ends** with `make run` showing its visible progress.

## Milestones

- **M1, proving the model:**
  - the core on DRM/KMS with the CPU renderer and a cursor;
  - per-app workers, with the socket handoff and the runtime folder;
  - one demo app, `org.solibre.demo`, in a resizable window: a heading, a
    paragraph in several scripts, a text field with its echo, a digits field,
    a counting button, a button that freezes the app, a progress bar and a
    list of 1,000 rows, laid out by its worker;
  - basic typing and editing;
  - the app frozen or killed while its window stays on screen and the
    button still reacts, and the service marking it as not responding.
- **M2:** core crash survival, input methods and bindings.

## Task sequence

Each is one vibe, merged before the next starts, except that 6 started
before 5 merged.

| # | Task | Size | Delivers | Spike first |
| --- | --- | --- | --- | --- |
| 1 | `process-identities` | medium | System uids for the display core, workers and apps; init starting a service as a given uid and gid; the seccomp sandbox helper | — |
| 2 | `gui-toolchain` | large | The C++23 toolchain on musl; vendored FreeType, HarfBuzz, libevdev, mtdev, libinput and xkbcommon; our `libudev`; the fonts. A command in the booted OS lists input devices and shapes text | libc++ on musl; our `libudev` satisfying libinput |
| 3 | `display-core` | large | The seat helper's device side (opening the screen and input devices and passing them to the core, hotplug included) and the runtime folder; DRM/KMS, the CPU renderer with damage tracking, the cursor, libinput input, a built-in themed scene; renderer reference tests; QEMU screendumps and QMP input in the smoke test | DRM dumb buffers on QEMU's virtio-gpu; the core keeping DRM master through a passed descriptor; screendump and input injection |
| 4 | `scene-workers` | large | The seat helper's process side (starting workers and apps as their identities, and killing them); the schema and generator, the socket handoff, sandboxed per-app workers, the scene tree, the watchdog, decorations | The socket handoff; seccomp under our uids |
| 5 | `toolkit-demo` | large | Layout, text, service-side states, scrolling, animation, basic editing, the toolkit, the demo app and the freeze test. Completes M1 | — |
| 6 | `desktop` | large | The app-centric desktop: the core finding and starting app bundles through the process helper, the focused app, a global menu bar drawing each app's declared menus without it, a dock of every app, Super shortcuts, alpha surfaces and build-time SVG icons; the built-in user's home folders; Files, a simple file browser; the demo as its own dock app | — |
| 7 | `text-editor` | large | Text Editor, multi-line editing, a File menu, opening a text file from Files | — |
| 8 | `system-settings` | medium | System Settings, the `Switch` widget, the theme right, the variant kept in the config service, the card removed | — |
| 9 | `files-app` | large | Files managing files, the Trash, pinned folders, remembered windows, and the toolkit's field focus and list scrolling | — |
| 10 | `spreadsheet` | large | Spreadsheet, the toolkit's `Grid` widget, a formula engine, CSV documents, the toolkit's dialogs and document layer | — |
| 11 | `toolkit-parts` | large | The toolkit's window kinds, stock widgets, pop-up menu, About window, undo stack and shared helpers, with Files, the desktop, Text Editor and Spreadsheet moved onto them | — |
| 12 | `toolkit-showcase` | large | The sidebar list, split view, page stack and stack sidebar, checkbox, radio group and select, tooltips, the demo as a showcase of every widget, and the file chooser's sidebar on the sidebar list | — |
| 13 | `terminal` | large | Terminal, a pseudo-terminal, a minimal escape-code parser, a monospace grid, the shell's identity | — |

## Open items

- Multiple monitors.
- `CONFIG_IA32_EMULATION` gives every process, sandboxed or not, the 32-bit
  system call entry, only so that `sandbox-check` can prove the helper kills
  it. Revisit once that proof is not needed: drop the option and the
  `32-bit call` case, or default the emulation to disabled.
- The exact owners and modes in the display's runtime folder, which the
  device helper makes at each start, holding only `CAP_CHOWN`, are settled.
  `display-core` settled `org.solibre.display/` (root, 0755), `seat/`
  (root:display, 2750, holding both helpers' sockets, `devices` made by the
  device helper and `processes` by the process helper, each root:display
  0660 through the folder's set-group-id bit) and `core/` (display:display,
  0755, the core's own files). `scene-workers` settled the rest: `apps/`
  (display:app, 2750) holds the core's app socket, which `app` reaches
  through its own gid with no supplementary group; `workers/`
  (display-worker:display, 2770), which the core empties at its start, holds
  the reconnect socket each `display-worker` binds as `<pid>`; and the core's
  `windows` file sits in `core/`, beside the core's `apps` file.
- A dedicated test-only app for the smoke test's frame times and variant
  switches, which never ships in a production build. Since `system-settings`
  removed the card, the smoke boots click System Settings' switch for them.
  As System Settings grows, that ties the smoke test to an app that's
  increasingly complex, so a later task moves those rows to the test app.

## Deferred

- Graphical notifications.
- SVG drawn at run time, by lunasvg with plutovg or by ThorVG, each to be
  checked against the `-fno-exceptions -fno-rtti` runtime.
- Logins, accounts, more than one user, and the user's `applications` and
  `components` folders; installing apps. Files keeps the Trash in the
  user's `library` folder; documents apps keep their state in
  `library/state`, and the rest of `library` waits for accounts.
- Minimising and hiding apps, Force Quit, and settings of the
  system other than the variant, a clock and status items in the menu bar, keyboard navigation of
  menus, submenus for pop-up menus, and dragging from a title into a menu.
- Arranging, pinning or removing tiles, names shown on hover, launch
  animations, and a translucent or rounded dock.
- In Files: live updates, copying or moving
  between folders, deleting outright other than emptying the Trash, and
  icon and column views, opening a
  document in an app other than the one the core picks, and opening a link
  or a folder's contents in an app.
- In spreadsheets: the clipboard (copy, cut, paste); range selection (drag,
  Shift+arrows) and fill-down; inserting or deleting rows and columns, and
  the reference shifting this needs; absolute references (`$A$1`), more than
  one sheet, and references between sheets; number formats, cell styling,
  resizing columns and freezing panes; sorting, filtering, charts, and
  `.xlsx` or `.ods` import or export; a native file format of our own.
- In text editing: the text clipboard (cut, copy, paste), the clipboard
  items of the Edit menu (Text Editor's and Spreadsheet's Edit menus hold
  Undo and Redo), drag and drop; find and replace, line numbers,
  printing, autosave and versions, encodings other
  than UTF-8, rich text and syntax colouring; input methods; horizontal
  scrolling and unwrapped lines; limiting `raise-window` to an app the user
  has just acted on, such as by an activation token.
