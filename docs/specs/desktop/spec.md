# Spec: desktop

## Summary

The GUI gains Solibre's desktop, the first of three desktop MVP tasks (6
`desktop`, 7 `text-editor`, 8 `terminal`). It is application-centric, like
macOS: an app is one process with one event loop for all its windows,
known by its manifest; it runs once, keeps running after its last window
closes, and quits as a whole. `org.solibre.desktop`, a privileged client,
draws a global menu bar for the focused app and a dock of every app, with
a blue background behind each running app and a green one behind the
focused app. Each app declares its menus to its scene worker, and the
desktop draws them from that declaration, so a hung app's menus still open
and its Quit force quits it. The core starts any app bundle through the
process helper, and the startup file starts the desktop. One built-in user
with no login gets filesystem-hierarchy's `/users/<name>/` folders, which
"Files", a simple Finder-like browser, shows. The demo stays as its own
dock app, "Toolkit Demo". gui.md changes first (R1). The users are app
authors, through the toolkit, the next two desktop tasks, and the
developer through `make run` and `make smoke-test`.

Now: file-tracking R29, R36, R42, R43: the menus may hold submenus one level deep and any number of items, sent in batches; the core holds only the focused app's shortcuts, and the desktop's worker draws, scrolls and opens them.

## Scope

**In scope:**

- `docs/architecture/gui.md`, changed first (R1) and settled last (R2).
- `src/services/org.solibre.display/`: the `app`, `worker` and `processes`
  interfaces' version 3; the core's app finding, app identity, focused
  app, desktop windows, menu relaying, shortcuts and `core/apps`; the
  worker's menus and alpha surfaces; the process helper's bundle and
  desktop starts; the startup file and the theme.
- `src/libraries/org.solibre.toolkit/`: the stay-open default, menus, quit, reopen,
  Settings, the scale, alpha images and the desktop's calls.
- New bundles `src/services/org.solibre.desktop/` and `src/applications/org.solibre.files/`;
  `src/applications/org.solibre.demo/` renamed in its manifest and given an icon.
- `src/commands/org.solibre.init/`: the built-in user's folders and the `desktop`
  identity's sweep; `config/identities.kdl`.
- Icon SVGs and their build-time rasterising; the dev image's rasteriser.
- Component docs, `docs/README.md`, the Makefile, `scripts/check`,
  `scripts/audit`, the smoke test, tests, references and fuzz seeds, the
  README, and the edits to earlier specs that R67 names.

**Out of scope** (each goes on gui.md's Deferred list, R2):

- Graphical notifications; SVG drawn at run time; the live theme switch.
- Logins, accounts, more than one user, and the user's `library`,
  `applications` and `components` folders; installing apps.
- Minimising and hiding apps, Force Quit and Settings windows of the
  system, a clock and status items in the menu bar, keyboard navigation of
  menus, submenus, and dragging from a title into a menu (checked items
  are in scope since toolkit-polish R46).
  Now: file-tracking R29, R36: submenus are in scope, one level deep, opened
  by the pointer; keyboard navigation of them and dragging stay out.
- Arranging, pinning or removing tiles, names shown on hover, launch
  animations, and a translucent or rounded dock.
- In Files: opening files (task 7), dates, live updates, going above the
  home folder, copying, moving, renaming, deleting, and icon and column
  views.
  Now: files-whole-filesystem R1: going above the home folder is in scope:
  Files reaches the whole filesystem, and the Save and Open windows keep to
  the home folder.
- Text Editor and multi-line editing (task 7); Terminal (task 8).

## Definitions

- **gui.md, display-core, scene-workers, seat-helper-split, gui-toolchain,
  filesystem-hierarchy, process-identities, console-shell, config-service,
  toolkit-demo:** as toolkit-demo defines them; "toolkit-demo R57" is its
  R57.
- **Core, worker, test client, process helper, app socket, app connection,
  core channel, window, content box, frame, unresponsive, not responding,
  protocol error, scale, logical unit, variant, screen match, offline
  match, the card, the record (`core/windows`), started process, toolkit,
  boot 1, boot 2:** as those specs define them.
- **App, app id, bundle, manifest, found app, focused app, desktop,
  desktop window, menu bar, dock, tile, System menu, app menu, further
  menus, item, shortcut, quit, force quit, reopen, built-in user, home
  folder:** as `GLOSSARY.md` defines them, with these specifics:
  - an app is **running** from the helper's `ok` for its start until the
    helper's `ended` for that pid;
  - the **focused app** is set by R15 and R16;
  - **Files** is the app `org.solibre.files`; **the demo**,
    `org.solibre.demo`; **the desktop**, the program of R31.
- **Unidentified connection:** an app connection the core took on the app
  socket rather than made for a start (R7), such as the test client's.
- **Display text:** valid UTF-8 holding no control character and no bidi
  embedding, override or isolate character (U+202A to U+202E, U+2066 to
  U+2069).
- **Dock order:** Files first, then the other found apps by name, comparing
  code points after lowering ASCII letters, then by app id.
- **Super:** either Super key, Linux's `KEY_LEFTMETA` and `KEY_RIGHTMETA`
  (xkb's `Super_L` and `Super_R`, on Mod4): the Command key of a Mac
  keyboard, and the Windows key of a PC's (source:
  research/command-key.md). **Super+K** is key K pressed while Super is
  held, and **Super+Shift+K** while Shift is too. The key is K when the
  first of its level-1 and level-2 keysyms in the active layout that is a
  letter `A` to `Z` (either case), a digit or `,` is K, or, when none
  is, the first such in the first layout of the keymap that gives one: so
  Super+Shift+1 on a US layout and Super+1 on AZERTY, whose level 1 there
  is `&`, are both K = `1`, and Super+Q and Super+, work with a Cyrillic
  layout active.

## Requirements

### Documents first

- **R1:** The task's first commit changes only gui.md, before any other
  change of the task:
  - a section `## Desktop`, after `## Input and output`, says the desktop
    is application-centric, like macOS: an app is one process with one
    event loop for all its windows, the toolkit not thread-safe though an
    app may run threads for background work; quitting an app closes all
    its windows; its last window closing leaves it running, in the dock
    and the menu bar, until it quits; a global menu bar shows the focused
    app's menus, which the app declares and which are drawn without it, so
    they open while it hangs; a dock shows every app; desktop shortcuts
    use Super, leaving Ctrl to apps; icons are SVG files
    rasterised on the host at build time at 1× and 2× and shown through
    surface nodes;
  - Task sequence gains rows 6 `desktop` (large: this spec's Summary), 7
    `text-editor` (Text Editor, multi-line editing in the worker, a File
    menu, opening a text file from Files) and 8 `terminal` (Terminal, a
    pseudo-terminal, a minimal escape-code parser, a monospace grid, the
    shell's identity), and the line under its heading notes that 6 started
    before 5 merged;
  - a section `## Deferred`, after `## Open items`, lists graphical
    notifications; SVG drawn at run time, by lunasvg with plutovg or by
    ThorVG, each to be checked against the `-fno-exceptions -fno-rtti`
    runtime; and the live theme switch, which leaves M1's list.
- **R2:** At the end of the task, gui.md also says: the Layers row of the
  desktop names the menu bar and dock, one client with extra rights; App
  lifecycle says the core finds the apps, starts them through the process
  helper and knows each by its manifest (R5 to R9); Isolation names the
  `desktop` identity (R11), and its line "there's no login and no home
  folder" says instead that there is one built-in user, `user`, with no
  login and a home folder owned by `app` (R3); Open items' runtime folder
  line puts the core's `apps` file in `core/` beside `windows` (R21);
  Isolation's "Sandboxed workers" line says the desktop's worker is the one
  exception to "no other app's data": it holds only the found apps, their
  states and window counts, the focused app's menus and Settings state,
  and `dismiss`, nothing more; it stays sandboxed, and the core validates
  everything it sends; and Deferred also lists every item of Out of scope
  above but tasks 7 and 8.

### The built-in user

- **R3:** At each boot, unless the command line has `poweroff`, before the
  display's helpers first start, init makes the folders of
  [Built-in user](#built-in-user) match that table: it creates each that
  is missing and gives each its owner, group and mode, following no
  symlink and leaving their contents as they are. A failure, a path that
  isn't a folder (`ENOTDIR`) included, prints
  `init: cannot make <path> for the user: <strerror>`, and init carries
  on.
- **R4:** The folders are on the main partition, so what an app writes in
  them is kept across boots until `make build` replaces
  `build/solibre.img` (filesystem-hierarchy R20).

### Apps and their identity

- **R5:** An app bundle's `manifest.kdl` holds one node, as
  [Manifest](#manifest) says. The gate checks every shipped manifest by
  those rules, and that its `entry` and icon files are in the bundle.
  Now: text-editor R13: a manifest may also have `opens="text"`.
  Now: spreadsheet R31: `opens` is a list of one or more of `text` and `csv`.
  Now: system-settings R7: a manifest may also have `rights="theme"`.
- **R6:** At its start, the core reads `/system/current/applications/`,
  then `/applications/`, each one's entries in byte order of their names,
  following no symlink. An entry whose name doesn't end in `.app` is
  skipped, printing nothing. One that does but is not a folder, a symlink
  included, prints `display-core: <path>: not a bundle folder`, and one
  whose name is over 128 bytes `display-core: <path>: name too long`; each
  is skipped. A bundle folder whose `manifest.kdl` can't be read, isn't a
  regular file (a FIFO included, which the core never waits on), is over
  4 KiB or breaks [Manifest](#manifest)'s rules prints
  `display-core: <manifest path>: <problem>` and is skipped. Of two with
  one id, the `/applications/` one is kept, or within one folder the first
  read, and the other prints
  `display-core: <manifest path>: duplicate app id`; past 16, those last
  in dock order print `display-core: <manifest path>: too many apps`. The
  apps kept are the **found apps**, fixed until the core restarts.
- **R7:** The core starts an app only through `start-bundle`
  ([Process interface](#process-interface)), handing it an app connection
  the core made, so each connection made for a start is that app's.
  The started process holds it as fd 3, and the toolkit's `Connect` uses
  fd 3 when it is a connected `SOCK_SEQPACKET` socket, else connects to
  the app socket. `Connect` at once moves a connection on fd 3 to a
  close-on-exec descriptor, closing fd 3, and makes one to the app socket
  close-on-exec, so no program the app starts holds it; and it makes the
  process not dumpable (`PR_SET_DUMPABLE` 0), as scene-workers R21 makes
  each worker, so from `Connect` on no other `app` process can trace it
  or take its descriptors (ptrace, `pidfd_getfd`,
  `/virtual/processes/<pid>/fd`), while its `status` and `stat` stay
  readable for the sweeps and the smoke test. Before `Connect` runs, from
  the helper's `exec` (which makes it dumpable again), it holds fd 3
  unguarded, as does a started process that never calls `Connect`. A
  connection the core makes for a found app counts in
  scene-workers R17's 16; the desktop's connection, worker and process
  are apart from scene-workers' 16s, as [Limits](#limits) says.
- **R8:** An unidentified connection keeps scene-workers' and
  toolkit-demo's behaviour, and has no app, so no app menu and no tile.
  The core takes one only while it holds fewer than 8 unidentified
  connections, closing any other at once as scene-workers R17 closes the
  17th, so at least 8 of the 16 stay for found apps.
- **R9:** A found app runs at most once: activating it (R17) while it runs
  starts nothing.

### Starting apps

- **R10:** For `start-bundle`, the process helper starts
  `<root>/<folder>/<entry>` as `app` (a started process) with no argument
  and the request's descriptor as fd 3, opening each path segment beneath
  the root with no symlink followed. `root` `edition` is
  `/system/current/applications`, `machine` `/applications`. A `folder`
  that doesn't end in `.app`, or a `folder` or `entry` that is `.` or `..`
  or holds `/`, gives `EINVAL`; a symlink segment `ELOOP`; an entry that
  isn't a regular file `EACCES`; a missing one `ENOENT`; each closing the
  descriptor. Its replies, limits and `ended` are `start-app`'s
  (scene-workers R10). The helper reads no manifest.
- **R11:** For `start-desktop`, the helper starts
  `/system/current/services/org.solibre.desktop/desktop` as the new
  identity `desktop` ([Identities](#identities)) with the request's
  descriptor as fd 3, replying as R10 does; a second while one runs gives
  `EBUSY`. The helper's and init's sweeps (scene-workers R13, R52, R53)
  also end `desktop`'s processes. In each `claim` (seat-helper-split R10,
  R19) the core lists the desktop's pid, while it runs, under `desktop`,
  which the helper claims with `desktop`'s uid, and each running found
  app's under `apps`.
- **R12:** `start-test-client` starts the test client as `start-app` did.
  The helper starts no other program: the demo's fixed path goes.
- **R13:** A start that fails prints
  `display-core: cannot start <app id>: <strerror>`, or
  `display-core: cannot start the desktop: <strerror>`, and the app isn't
  running. Activating a found app (R17) while the core holds 16 app
  connections (R7) starts nothing and fails so, with `EMFILE`'s
  `<strerror>`.

### Focus and the app model

- **R14:** A window's app is the found app whose start made its
  connection, while that start's process runs; once it stops running, its
  windows that remain have none, as the desktop's windows and an
  unidentified connection's have none. So an app's window count and R17's
  windows are its current run's only.
- **R15:** A window getting keyboard focus, by a press (scene-workers R39),
  by being shown (scene-workers R34) or by R16, R17 or R72, makes its app
  the focused app, an unidentified connection's window making it none. One
  of the desktop's windows getting it, an About window or an open menu,
  leaves the focused app as it was, and so does a press over no window.
  Now: text-editor R14, R16: an app's `raise-window` for its own window
  also raises it and focuses it, so it too gets this rule.
- **R16:** The focused app stays the last R15 or R17 set, its last window
  closing included, until it stops running. Then the topmost window whose
  app is running is focused, as R15 says; with none, the focused app
  becomes none and keyboard focus stays where it is.
- **R17:** **Activating** a found app (a click on its tile, or a startup
  `app` node):
  - with no start pending (from `start-bundle` until the helper's reply)
    and not running, starts it, and it becomes the focused app once its
    first window is shown (R15);
  - with its start pending, or running with no window shown yet, does
    nothing;
  - running with windows, raises all its windows above every other app's,
    keeping their order, and focuses its topmost;
  - running with none, having shown one, leaves no window focused, makes
    it the focused app and sends it `reopen`.

  Now: text-editor R14: the core also activates a found app that opens text
  when an app asks to open a document and it isn't running, and sends it
  `open` once its first `environment` is sent.
- **R72:** When the focused window goes, keyboard focus moves to the
  focused app's topmost remaining window, else to no window; an open
  menu's closing returns it as R26 says instead.
- **R18:** A window closed by its close button or Super+W (R29) goes as
  scene-workers R40 and R41 say, but R41's kill when a removal leaves a
  worker with no window applies only to an unidentified connection's
  worker: a found app's or the desktop's worker and connection stay, and
  the app keeps running, whatever windows remain.
- **R19:** **Quitting** a running app sends it `quit`, with no timeout.
  Quitting one that is not responding, or whose connection has ended,
  **force quits** it: the helper sends it `SIGKILL`, and the core removes
  its windows at once and ends their worker.
- **R20:** When an app stops running, its tile loses its background; its
  windows that are still there stay, unresponsive, until closed
  (scene-workers R31), unless R19 removed them.
- **R21:** The core keeps `core/apps` as [Apps record](#apps-record) says.

### Menus

- **R22:** An app declares its further menus with `set-menu` and
  `remove-menu`, and whether it handles Settings with `set-app`
  ([App interface](#app-interface)), each taking effect at the next
  `commit`. Its worker keeps them and the core relays them to the desktop,
  so they need no answer from the app. One that breaks
  [Limits](#limits) is a protocol error.
  Now: file-tracking R29, R42: a menu's items cross in batches (`menu-items`,
  then `menu-items-end`) after its `set-menu`, which carries their `count`,
  and a submenu item's items follow as a list of their own; the 32-item limit
  is gone.
- **R23:** The menu bar shows, left to right, the System menu's title,
  then, with a focused app, the app menu's title (its name) and its
  further menus' titles in order, as [Menu bar](#menu-bar) draws them.
- **R24:** The System menu, titled `Solibre`, holds one item,
  `About Solibre`, which shows that [About window](#about-windows).
  Now: toolkit-parts R27: the System menu is a toolkit `PopUpMenu` of the
  bar.
- **R25:** The app menu holds `About <name>`, a separator, `Settings…`
  (Super+,), a separator, and `Quit <name>` (Super+Q), which reads
  `Force Quit <name>` while the app is not responding. About shows the
  app's [About window](#about-windows), needing nothing from the app;
  Settings, enabled only while the app's `set-app` says it handles
  Settings, sends it `settings`; Quit quits it (R19).
  Now: toolkit-parts R32, R33: About asks the app, which shows its own
  [About window](#about-windows) from what it knows of itself (the manifest's
  About values), so it needs the app to be running; the item is disabled
  while the app is gone.
- **R26:** A left click on a menu title opens that menu below it, as
  [Menus](#menus) draws it, closing any other, and a click on the open
  menu's title closes it. While one is open, the pointer moving onto
  another title opens that one instead. Escape, a press anywhere but on
  the open menu or a title (which goes nowhere else: a press on a tile
  activates nothing), a change of the focused app, or a change of the
  bar's titles closes it, and keyboard focus returns to the window that
  had it, or moves as R72 says when that window has gone. A change of
  keyboard focus the core would make while a menu is open (a window shown,
  R16's move, R17's raise or R72's move) first closes the menu as Escape
  does, and focus then goes where that change says.
  Now: file-tracking R36: the pointer on an enabled submenu item opens its
  submenu in a menu window beside it; a press outside every menu window
  closes the menu and its submenu.
- **R27:** A left click on an enabled item closes its menu and picks it: an
  app's own item sends that app `picked` with its id; the System menu's
  and app menu's act as R24 and R25 say. A click on a disabled item or a
  separator does nothing.
  Now: file-tracking R36: a click on a submenu item picks nothing and
  closes nothing; a click on an item of a submenu picks it as for any item.
- **R28:** A menu of an app that is not responding, paused (`SIGSTOP`) or
  gone still
  opens, and its items still pick: About and Quit act at once, and a
  `picked` or `settings` waits for the app. A busy or hung app keeps one
  each of `quit`, `reopen` and `settings`, and up to 32 `picked`, in order;
  a later pick is dropped, as is a second of the others.
  Now: text-editor R15: a busy or hung app also keeps up to 8 `open`s, in
  order, a later one being dropped.
  Now: toolkit-parts R32: About acts through the app, so a busy or hung app
  also keeps one `about`, a second being dropped; About Solibre still acts
  at once.
- **R29:** The core takes each of these key presses, with its repeats and
  release, before the focused window would get it, so they act on an app
  that is not responding: Super+Q, quitting the focused app; Super+W,
  closing the focused window as its close button does; and, while
  enabled, Super+, (the focused app's Settings) and each shortcut of the
  focused app's items, picking it. With no focused app, Super+Q and
  Super+, and with no focused window Super+W, go on as any other key
  does, as does a shortcut whose item is disabled and Super alone. A
  shortcut matches only with exactly its modifiers held: Super for
  Super+K, Super and Shift for Super+Shift+K, and none with Ctrl or Alt
  held too. A taken press acts once; its repeats and release do nothing.
  While a menu is open, a taken press first closes it as Escape does
  (R26), then acts on the focused app and the window that had focus.
  Ctrl combinations are never taken, so Ctrl stays the apps'
  (toolkit-demo's field keys; Terminal's shell in task 8).
  Now: text-editor R43: Ctrl stays the apps', and Super's text keys the
  fields' and text areas'; the key presses taken here come first, so a
  Super key of the focused app's enabled item never reaches a field or
  text area.
- **R30:** No app's key reaches its window while a menu is open (R26).

### The desktop

- **R31:** The desktop is the program `desktop` in the service bundle
  `/system/current/services/org.solibre.desktop/`, built from
  `src/services/org.solibre.desktop/` with gui-toolchain's flags, linking the
  toolkit, and meeting gui-toolchain R40. It uses only the toolkit's
  public API, its `Desktop` calls included (R51).
- **R32:** The [Startup file](#startup-file) takes `desktop`, for which the
  core starts the desktop through `start-desktop`, in file order as
  scene-workers R20 says; the shipped `startup.kdl` holds only `desktop`.
- **R33:** When the desktop's connection ends, the core removes all the
  desktop's windows at once, About windows included, ends their worker,
  and has the helper send the desktop `SIGKILL` if it still runs. Now:
  toolkit-parts R33, R34: the About windows of the apps are the apps' own,
  closing when their app quits, so only About Solibre is among them. When the
  desktop ends, a failed `start-desktop` (R13) included, the core starts it
  again after 1 second;
  a fourth end within 60 seconds of the first of three prints
  `display-core: the desktop keeps failing`, and it isn't started again
  until the core restarts. Apps and their windows go on meanwhile, and a
  new desktop is sent the current apps, focus and menus.
- **R34:** Only the desktop's connection may create desktop windows or send
  the desktop's messages ([App interface](#app-interface)); another's is a
  protocol error. The desktop is sent the found apps, each one's state and
  window count, the focused app with its menus and Settings state, and the
  screen's size and scale, each as it changes, and nothing else of other
  apps. In the desktop's `activate`, `quit-app`, `open-settings` and
  `pick`, an `app` past the found apps is a protocol error; the core
  ignores `quit-app` or `open-settings` for an app that isn't running,
  `open-settings` for one whose `set-app` doesn't handle Settings, and a
  `pick` for an app that isn't the focused one or of an item that is
  disabled, a separator or not one of that app's.
- **R35:** A **desktop window** (`create-window` `kind` `bar`, `dock` or
  `menu`) has no decorations, isn't moved, resized, raised or focused by
  the pointer, and is drawn above every other window, `menu` above the
  rest, at the place the desktop gives or, for an anchored `menu`, below
  its anchor as [Menus](#menus) says, kept on screen. A press on it goes
  to its worker and changes neither the focused window nor the focused
  app, but a press on the `dock` while a `menu` window is shown goes to no
  worker (R26); an open menu takes keyboard focus (R26). Desktop windows aren't in
  the record.
  Now: toolkit-parts R11, R13, R25: an app's panel windows and its open
  pop-up menu stack as toolkit-parts R13 says: panel windows below the
  `bar` and `dock`, a pop-up menu with the `menu` windows at the top, one
  open per app; a pop-up menu is in no record.
- **R36:** The menu bar and the dock are drawn as [Menu bar](#menu-bar) and
  [Dock](#dock) say, in both variants, at every scale; when the screen's
  size changes, the desktop makes both again for it, closing an open menu
  as R26 says. display-core's card
  stays the background behind every window, its button still switching
  light and dark.
  Now: system-settings R9: the card is gone; the bar and the dock stand over
  `desktop.background`.
- **R37:** The dock shows a tile for each found app, in dock order, with
  the icon its manifest names, or the desktop's own `app` icon when it
  names none or the files can't be read (Now: toolkit-parts R29: the
  generic `app` icon is the toolkit's). A tile's background is
  `dock.active` while its app is the focused app, `dock.running` while it
  is unfocused and its `app-state` isn't `stopped` (a pending start
  included), and none otherwise.
- **R38:** A left click on a tile activates its app (R17).
- **R39:** [About windows](#about-windows) are the desktop's ordinary
  windows, at most one open: picking its About again raises and focuses
  it, and picking another About closes it and opens that one. Its close
  button closes it, and it stays open when its app stops running.
  Now: toolkit-parts R32, R34: only About Solibre is the desktop's window;
  an app's `About <name>` asks the app (`Desktop::ShowAbout(app)`, the core's
  `open-about`, which the app is sent as `about`, as `settings` is) and is
  disabled while the app is gone (R28).

### Screen edges and windows

- **R40:** The menu bar's band, the top 28 units, is reserved: no window's
  frame is placed, moved (scene-workers R40) or resized (toolkit-demo R47)
  above its bottom edge. The dock isn't reserved: windows may be moved
  behind it, but [Placement](#placement) keeps new windows clear of it.

### Surfaces, scale and icons

- **R41:** A `surface` with `alpha` true holds premultiplied ARGB8888
  pixels, drawn over what lies below it by source-over blending; with
  `alpha` false, XRGB8888 as before.
- **R42:** The worker sends its app `environment` after the matching
  `join` and whenever the scale or screen size changes. Every icon (tiles,
  About windows, Files' rows) is drawn from its 1× raster at scale 1 and
  its 2× raster at any other, so at scales 1 and 2 each icon pixel is one
  device pixel.
- **R43:** Each icon is an SVG file in its bundle's source folder, which
  the build rasterises on the host into its two [Icon files](#icon-files):
  `rsvg-convert --width <n> --height <n>` renders a PNG of exactly n × n
  pixels, and the package `tools.icongen`, run as
  `python -m tools.icongen` under the Python gates and using only
  Python's standard library, turns it into the PAM. It takes 8-bit RGBA
  (PNG colour type 6, straight alpha) as it is, and gives 8-bit RGB
  (colour type 2), which `rsvg-convert` writes for a fully opaque image,
  alpha 255 (source: research/rsvg-convert.md). Any other PNG, and one whose
  pixel data is damaged, fails the step with
  `icongen: <png path>: unsupported PNG`, and a PNG that can't be read with
  `icongen: <png path>: <the system's reason>`, both with exit 1. A no-change build runs no
  rasterising; editing an SVG rerasterises only it.
- **R44:** The dev image gains `rsvg-convert` from Ubuntu 24.04's
  `librsvg2-bin` (librsvg 2.58.0), pinned as its other packages are
  (source: research/rsvg-convert.md).
- **R45:** The icons are original SVGs drawn for this task: the desktop's
  `app`, Files' `files`, `folder` and `document`, and the demo's `demo`
  (Now: toolkit-parts R29: `app` is the toolkit's, in its bundle; Now:
  file-libraries R30: `folder` and `document` are the default icon theme's).
  They hold no text, so their rasters don't depend on the host's fonts
  (source: research/rsvg-convert.md).
- **R71:** No check needs the build's icon rasters to be the same bytes on
  every host, since `rsvg-convert`'s pixels may differ between amd64 and
  arm64 (source: research/rsvg-convert.md): the reference cases that draw
  an icon draw fixed test rasters kept with the tests; the smoke test's
  screen matches take the shipped ones; and a build test checks each
  shipped PAM's header and size only.

### Toolkit

- **R46:** `Run` returns the code `Quit` gives, or 1 when the connection
  fails or ends; the last window closing no longer ends it (replacing
  toolkit-demo R57's first sentence; the rest of R57 stands).
- **R47:** On `quit`, the toolkit calls the `Application`'s `OnQuit`; with no
  handler, or when it returns true, it closes every window and `Run`
  returns 0; when it returns false, nothing happens.
- **R48:** On `reopen` it calls `OnReopen`, and on `settings` `OnSettings`;
  with no handler, nothing happens. Setting `OnSettings` sends `set-app`
  with `settings` true.
- **R49:** An app's further menus are the toolkit's `Menu` and `MenuItem`
  objects ([Toolkit API](#toolkit-api)), retained and changed only through
  their calls, sent at the next commit (toolkit-demo R52); `picked` calls
  its item's `OnPicked`. A call that would break [Limits](#limits) returns
  the error [Toolkit API](#toolkit-api)'s `Error` row names for that rule
  and changes nothing.
- **R50:** On a new session (toolkit-demo R54), the toolkit also sends the
  menus and `set-app` again, in the replay's transactions (toolkit-demo
  R54).
- **R51:** `Application::Scale`, `ScreenSize`, `BundleFolder` and
  `OnEnvironment` give the latest `environment`; `Image::SetPixels` takes an alpha mode, sending
  premultiplied pixels with `alpha` true. `Connect` returns once the first
  `environment` has come. The `Desktop` calls work only on the desktop's
  connection, as that `environment`'s `desktop` says, giving
  `Error::kNotDesktop` elsewhere. The desktop's messages that come before
  their handler is set, from `Connect` on, are kept: setting `OnFoundApp`
  first calls it with each found app, `OnAppState` with each app's latest
  state, and `OnFocusedApp` with the latest focused set. A `dismiss` that
  comes before `OnDismiss` is set is dropped, since no menu the desktop
  opened can be shown then.

### Files

- **R52:** Files is the program `files` in the built-in app bundle
  `/system/current/applications/files.app/`, built from
  `src/applications/org.solibre.files/`, linking the toolkit, using only its public API
  and meeting gui-toolchain R40. Its manifest is
  `app id="org.solibre.files" name="Files" entry="files" icon="files"`.
- **R53:** At its start, and on `reopen`, Files opens a
  [Files window](#files-window) on the home folder; `reopen` always opens
  a new one. Its `File` menu's items are `New Window` (Super+N), then
  `Close Window`. New Window opens another, never disabled, and Close
  Window, disabled while Files has no window, closes the Files window that
  last had keyboard focus.
  When the display refuses a window (its limits of
  windows and device pixels, scene-workers' Limits), New Window or `reopen` opens nothing
  and Files carries on, its windows unaffected. Each window keeps its own folder and history. Files doesn't
  handle Settings.
  Now: files-app R32, Menus: Files' menus are `File`, `Edit`, `View` and
  `Go`, with the items of files-app's Menus table, which the target window,
  the window that last had keyboard focus, acts on.
  Now: files-app R29: at its start Files opens a window for each window
  it remembered, on its folder, in place of the one on the home folder;
  `reopen` is as above.
- **R54:** Files lists a folder's entries as [Files window](#files-window)
  says, and shows only the home folder and folders below it.
  Now: files-app R24: a window shows hidden entries, those whose names
  begin with `.`, only after Show Hidden Files, and each window keeps its
  own choice.
  Now: files-whole-filesystem R1: Files shows any readable folder, the
  whole filesystem from `/`, not only the home folder and below.
- **R55:** A click on a row selects it; a second click on it, a click of
  count 2 (R73), or Enter, opens a selected folder in that window, adding it to the
  window's history; Up and Down move the selection one row, Down with none
  selecting the first row and Up the last, each doing nothing at its end.
  A click on a sidebar place shows it, adding it to the history. A folder
  or place added to the history goes after the shown one, dropping every
  later one. Back and Forward move through the history, each disabled at
  its end.
  Now: files-app R45, R15: in Files, a click of count 2 or Open opens a
  selected folder, and Enter and a second click on it start a rename; Go
  to Folder shows a folder typed in the path bar's place.
  Now: text-editor R17: a second click on a selected document row, a click
  of count 2 on one, or Enter with one selected sends `open-document` with
  its path, and a path that isn't valid UTF-8, a link and any other row send
  nothing.
- **R56:** In place of the list, a folder that can't be read shows
  `This folder can't be opened: <strerror>`, and an empty one
  `This folder is empty`.
  Now: files-app R8, R30: the Trash, when empty, shows `The Trash is empty`,
  and a filter that nothing matches shows `No items match`, in place of the
  list.

### Toolkit Demo

- **R57:** The demo's manifest is
  `app id="org.solibre.demo" name="Toolkit Demo" entry="demo" icon="demo"`,
  and its window is titled `Toolkit Demo`.
- **R58:** Closing the demo's window no longer exits it (changing
  toolkit-demo R58); on `reopen` it opens its window again in its initial
  state. It has no further menus and doesn't handle Settings.

### Theme

- **R59:** The shipped theme gains [Theme additions](#theme-additions);
  display-core's and scene-workers' theme rules hold with them.

### Build, docs and documents

- **R60:** The edition image gains exactly the entries in
  [Edition layout](#edition-layout); `tests/build/edition_image.bats`
  checks them.
  Now: mutation-scope R36.
- **R61:** A no-change build runs no step of the desktop, Files or the
  icons; editing a toolkit source relinks only what links it.
- **R62:** `make run` ends showing the desktop over the card, its menu bar
  and dock working under the host's mouse and keyboard, with Files and
  Toolkit Demo launching from their tiles and every behaviour of R14 to
  R58 and R72 working, the Super shortcuts within QEMU's grab (Assumptions).
  Now: system-settings R23: `make run` shows the desktop over
  `desktop.background`, with a System Settings tile.
- **R63:** The README says `make run` shows the desktop and how to launch
  the apps; that on a Mac, Command is Super, and reaches Solibre only once
  the pointer is in QEMU's window or has clicked in it, Cmd+Q otherwise
  asking to quit QEMU; and its layout section names
  `src/services/org.solibre.desktop/` and `src/applications/org.solibre.files/`.
- **R64:** `src/services/org.solibre.desktop/docs/` and `src/applications/org.solibre.files/docs/`
  each hold `README.md`, `tutorial.md`, `how-to.md`, `reference.md` and
  `explanation.md`, as [Component docs](#component-docs) says; the
  toolkit's, the demo's and the display bundle's pages cover this task's
  changes; and `docs/README.md` links the new pages and this spec's folder,
  as config-service R78 says.
- **R65:** The toolkit's `Doxyfile` covers its new public headers by
  toolkit-demo R76's rules.
- **R66:** gui.md's other sections hold: no Wayland or X11 path, no
  exceptions, and no new library in the core or the helpers.
- **R67:** Each earlier spec requirement or section this task changes gains
  a `Now: desktop R<n>` line and a change log row naming this spec's
  requirement:
  - toolkit-demo R4, R5, R6, R8, R9, R54, R57, R58, R63, R64, R65, R71,
    Demo window, Process interface, App interface, Worker interface,
    Toolkit API, Accessibility roles, Theme additions, Messages, Edition
    layout and Smoke test, and its Assumptions' line that shortcuts use
    Ctrl as QEMU's keyboard has no Command key, which becomes: Ctrl is the
    field keys', Command reaching the guest as Super within QEMU's grab,
    and desktop shortcuts use Super (R29);
  - scene-workers R10, R13, R15, R17, R20, R34, R39, R40, R41, R43, R52,
    R53, R66, Scene nodes, Startup file, Placement, Window record, Limits
    and Smoke test;
  - seat-helper-split R9, R10, R11, R14, R19, R24, Interfaces and messages
    and Runtime folder;
  - display-core R40, R43, Theme file and Smoke test; process-identities'
    Identities;
  - console-shell Q1, whose `make smoke-test` limit becomes 7 minutes
    (Q5), its change log row giving the base commit's timed run, and the
    lines that restate its 5 minutes: gui-toolchain Q4,
    filesystem-hierarchy Q1, process-identities Q3 and toolkit-demo's
    Assumptions line on a third boot, which becomes "about two minutes of
    Q5's limit, five minutes then";
  - and each other the design finds.

### Testing

- **R68:** Native tests cover the manifest rules and app finding (R5, R6),
  app identity and its limits (R7 to R9, R13), the helper's starts and
  their errors (R10 to R12) as scene-workers R64
  tests the helper, the focus and app model (R14 to R21, R72), menus and
  shortcuts (R22 to R30), desktop windows and rights (R34, R35, R40), alpha
  surfaces (R41), the toolkit's additions (R46 to R51 and
  [Toolkit API](#toolkit-api)) against a fake
  worker, the desktop's and Files' state against fakes, init's R3
  against its fakes, and R43's script against fixed PNGs of colour types
  6 and 2 and one it rejects.
- **R69:** The gate runs [Reference cases](#reference-cases) natively;
  `make update-references` rewrites them and
  `tests/smoke/references/desktop-boxes.txt`.
- **R70:** Both boots start the desktop, so every full-screen reference of
  both is retaken with the menu bar and dock, and they run
  [Smoke test](#smoke-test)'s rows.
- **R73:** Each `pointer` message the core sends a worker carries the time of
  the input event that made it, in microseconds as the input library gives
  it, so no click is timed by when a program handles it. The display worker
  counts clicks: a `clicked` on the same node as the last `clicked`, whose
  press came at most 500 ms (by those times) after that last click's press,
  has that count plus 1, up to 255; any other `clicked` has count 1, a click
  on another node and one made with Space or Enter included. `pressed` and
  `released` carry count 0. Nothing is held back or delayed: a double click
  reaches the app as two `clicked`, counts 1 then 2, however long the app
  takes to handle the first. A toolkit program gets the count from
  `Button`'s `OnClicked` ([Toolkit API](#toolkit-api)); Files opens a folder
  on a click of count 2 (R55). Now: toolkit-parts R4: the count arrives in
  the `Click` the handler is given, with the modifiers.
  Now: controls-state-in-app-part-1 R6: a `clicked` of a switch, a checkbox or
  a radio option always has count 1, and leaves the count of a button's clicks
  as it was.

## Interfaces

### Built-in user

The user's name is `user`. Paths below `/users/user/`:

| Path | Owner:group | Mode |
| --- | --- | --- |
| `.`, the home folder | `app:app` | 0700 |
| `desktop`, `documents`, `downloads`, `music`, `pictures`, `videos` | `app:app` | 0700 |

### Identities

`config/identities.kdl` gains `identity "desktop" uid=105 gid=105`.

### Manifest

KDL v2: one node `app`, with no argument or child, and these properties:

| Property | Rule |
| --- | --- |
| `id` | required; the bundle id rule |
| `name` | required; 1 to 64 bytes of display text |
| `entry` | required; 1 to 255 bytes, not `.` or `..`, no `/` |
| `icon` | optional, as `entry`: the bundle's `icons/<icon>-1x.pam` and `icons/<icon>-2x.pam` |
| `opens` | optional, a list of one or more of `text` and `csv` separated by single spaces, none twice (Now: text-editor R13, spreadsheet R31); another value is `invalid opens` |
| `rights` | optional, `theme` only (Now: system-settings R7); another value is `invalid rights` |
| `version`, `build`, `developer`, `summary`, `copyright`, `license`, `credits` | optional, display text of 1 to 32, 32, 64, 255, 128, 64 and 512 bytes (Now: toolkit-parts R31); another value is `invalid <property>` |
| `website`, `support`, `issues` | optional, 9 to 255 bytes starting `https://` (Now: toolkit-parts R31); another value is `invalid <property>` |

Problems: the read's `<strerror>`, `not a regular file`, `too large` (over 4 KiB), the KDL
parser's message, `missing <property>`, `invalid <property>`,
`unknown property <name>`, `malformed node`.

### Icon files

PAM (netpbm `P7`) with `WIDTH`, `HEIGHT`, `DEPTH 4`, `MAXVAL 255` and
`TUPLTYPE RGB_ALPHA`, then rows of straight (not premultiplied) RGBA. An
app icon is 48 units, so 48 × 48 pixels at 1× and 96 × 96 at 2×; Files'
`folder` and `document` are 16 units, 16 and 32 pixels. Another header,
size (`SetIcon`'s `size`) or length, or a path that isn't a regular file
(a FIFO included, which the toolkit never waits on), makes the file
unreadable (R37).

Now: file-libraries R12, R30: Files' `folder` and `document`, and the other
kind icons, are the default icon theme's, `org.solibre.icons`, reached as the
toolkit's stock icons, read from the theme's folder in the same way (R31).

### App interface

`app`, version 3. Version 2's messages stay, with these changes:

| Message | From | Fields |
| --- | --- | --- |
| `create-window` | app | version 2's, and `kind` (`normal`, `bar`, `dock`, `menu`); `x`, `y` (0 to 8192, used for `bar`, `dock` and an unanchored `menu`); `anchor` (a node, or none). An anchored `menu` gives width and height 0 and an `anchor` naming a node of the desktop's `bar` window, and is placed and sized as [Menus](#menus) says, its `x` and `y` ignored. A protocol error: an `anchor` naming no node, or a node outside the `bar` window or before it exists, or with a width or height other than 0, or on another kind; a width or height of 0 anywhere else, a `menu` with no `anchor` included; a second `bar` or `dock`, or a third `menu`, while the others exist ([Limits](#limits)) |
| `set-surface` | app | version 2's, and `alpha` (R41) |
| `set-button` | app | version 2's, and `hover-events`: true when the app asks for `hovered` for this button (`Button::OnHovered` set) |
| `set-menu` | app | `menu` (0 to 7, at most the app's count of further menus: replacing that menu, or adding one at the end; a higher one is a protocol error); `title` (1 to 64 bytes of display text); `items`, at most 32, each `item` (0 for a separator, else 1 to 2³¹ − 1), `title` (at most 64 bytes of display text, empty for a separator), `enabled` and `shortcut` (empty, or as [Limits](#limits) says). Now: file-tracking R42: no `items`; `count` says how many `menu-items` entries follow |
| `remove-menu` | app | `menu`: removes it and every later one |
| `set-app` | app | `settings` |
| `set-title` | app | `window`; `title`, as `create-window`'s: the window's new title, in its title bar and the record, at the next `commit` |
| `environment` | worker | `scale` (in 1/256); `width`, `height` (the screen, in units); `desktop`, true on the desktop's connection; `bundle`, the path of the bundle folder whose start made the connection (the desktop's service bundle for the desktop), empty for an unidentified connection, at most 255 bytes. Now: text-editor R14: also `opening`, true when an `open` waits for the app's start as `environment` is sent |
| `region` | worker | version 2's, and `count` (0 to 255): 0 for `pressed` and `released`, and for `clicked` the click count of R73 |
| `hovered` | worker | `window`, `node`, `inside`: the pointer came onto (`inside` true) or left a button whose `hover-events` is true |
| `picked` | worker | `item` |
| `settings`, `quit`, `reopen` | worker | none |

Now: controls-state-in-app-part-1 R6 (`region` row): it also names a switch, a
checkbox or a radio option, whose `clicked` has count 1.

The desktop's messages, which only its connection sends or gets (R34):

| Message | From | Fields |
| --- | --- | --- |
| `found-app` | worker | `app` (its place in dock order, 0 to 15); `count` (the number of found apps, 1 to 16); `id`; `name`; `bundle` (its folder's path, at most 255 bytes); `icon` (empty for none); one for each found app |
| `app-state` | worker | `app`; `state` (`stopped`; `starting`, from its start's request until its first window is shown; `running`; `not-responding`); `windows` (0 to 256, scene-workers' Limits) |
| `focused-app` | worker | `app` (−1 for none); `settings` (R25) |
| `focused-menu`, `focused-menus-end` | worker | the focused app's further menus, as `set-menu`'s fields, then their end. Now: file-tracking R42: with a `count` of items, which follow as `focused-menu-items` and `focused-menu-items-end` |
| `dismiss` | worker | none: while a `menu` window is shown, a press outside the desktop's windows or on the `dock`, a change of keyboard focus the core would make, or a taken press (R26, R29) |
| `activate`, `quit-app`, `open-settings` | desktop | `app` |
| `pick` | desktop | `app`; `item` |
| `raise-window` | desktop | `window`, a `normal` window of the desktop's own (else a protocol error): raised above every other normal window and focused, as R15 says (R39). Now: text-editor R16: any app's connection may send it, for its own `normal` window |

Now: toolkit-parts R14, App interface: the `app` interface is version 8 and
`worker` version 7: `create-window` gains `buttons`, `owner` and kind `panel`;
the app opens a pop-up menu and gets its answer; the worker sends `about`
(R32) for the desktop's `open-about`.

The `worker` interface's version 3 carries these between the worker and
the core, and each app's menus and `set-app` to the core; the design names
its messages. Its `pointer` also gains `time` (a `u64`, the input event's
time in microseconds, R73). Both interfaces are at version 3 for this task,
which is not yet released, so these fields join version 3 and neither goes to
version 4.

### Process interface

`processes`, version 3. Version 2's messages stay but `start-app`, which
these replace, and `claim`, which gains a list:

| Message | From | Fields |
| --- | --- | --- |
| `claim` | core | version 2's `workers` (now at most 17, [Limits](#limits)) and `apps`; `desktop`, at most 1 `process` (R11) |
| `start-test-client` | core | `title`, 1 to 64 bytes |
| `start-bundle` | core | `root` (`edition`, `machine`); `folder`, `entry` (1 to 255 bytes); one `fd` (R10) |
| `start-desktop` | core | one `fd` (R11) |

### Startup file

At most 8 nodes: `desktop`, at most once; `test-client "<title>"` as
before; and `app "<id>"`, at most once per id, which the core activates
(R17). Anything else makes the file invalid (`invalid startup file`); an
`app` naming no found app prints `display-core: <file>: unknown app <id>`
and is skipped.

### Apps record

`core/apps`, a file `display:display` 0644 made by the core, a row of
seat-helper-split's [Runtime folder](../seat-helper-split/spec.md#runtime-folder)
table beside `core/windows`; replaced as the record is, within 1 second
of a change, one line per running app in dock order:

```text
<app id> <pid> <state> <focused> <windows>
```

`state` is `starting` (no window shown yet), `running` or
`not-responding`; `focused` is `0` or `1`.

### Placement

scene-workers' [Placement](../scene-workers/spec.md#placement) holds, a
window also going back to (40, 72) when its frame would reach into the
screen's bottom 68 units, the dock's band, whether or not a dock is shown.

### Menu bar

A `bar` window at (0, 0), the screen's width by 28 units, fill
`menubar.fill`, with a 1-unit line in `menubar.border` along its bottom.
Each title is a button 27 high, above the line, with `padding-left` and
`padding-right` 10, its text centred in `font.menu` and `menubar.text`, the app menu's in
`font.menu.app`; the titles start 8 units from the left with no gap. The
open menu's title has fill `menubar.title.fill.open`. A press on the bar
outside a title reaches the desktop, for R26.

Now: toolkit-parts R28 (Menu bar): the line along its bottom is a toolkit
`Separator` in `menubar.border`; the look is unchanged.

### Menus

Now: toolkit-showcase R25: an app's pop-up menu with a checked item has a
16-unit column before every title, holding `✓` in `menu.text` for a checked
item and nothing for the others; the desktop's own menus have none.

Now: toolkit-polish R46, R48, R49: a menu bar menu may have checked items
too, and the check gutter is kept by every item of any menu, a menu bar menu
or a pop-up menu, that holds a checkable item: a 16-unit column for the mark,
then the item's 16-unit gap, before the title. A checked item draws `✓` there
in its title's color in each state (`menu.text`, `menu.text.hover` while
hovered, `menu.text.disabled` while disabled), and no title moves when a mark
is set or cleared. A menu with no checkable item has no gutter. This replaces
the column drawn only while an item is checked.

A `menu` window with its left at its title's left and its top at 28, moved
left to stay on screen, as wide as its widest item plus 32 units, at
least 160: an item's width is its title's, plus a 16-unit gap and its
shortcut's when it has one, so the widest title and shortcut plus 48. The
desktop gives its title as `anchor` and width and height 0, and its
worker places it at the anchor's left, just below the bar, from the bar's
layout at the commit that makes it, and sizes it to its content, which
gives that width (borders take no layout space, toolkit-demo's box
model). It stays at that place until it is destroyed, whatever becomes of
its anchor. The
root has fill `menu.fill`, a 1-unit border `menu.border` and padding 4. An item is a button 24 high, padding 12 at
left and right, its title at the left in `menu.text` and its shortcut at
the right in `menu.shortcut`, both `font.menu`; hovered, its fill is
`menu.item.fill.hover` and its texts `menu.text.hover` and
`menu.shortcut.hover`; disabled, `menu.text.disabled` and
`menu.shortcut.disabled`. A separator is 9 high, a 1-unit line in
`menu.separator` across its middle, inset 8. Shortcuts read as `Super+Q`,
`Super+Shift+N` and `Super+,`, Super being the key's name in Linux and xkb
for both the Command and the Windows key.

Now: toolkit-parts R24, R27 (Menus): the desktop gives a `menu` window its
items in `create-window`, no widgets, and the worker builds the menu from them
in this look; a menu is at most 480 units wide, an item's title, then its
shortcut, cut to fit ending in an ellipsis. The worker reports a pick and
Escape as `pop-up-answer`, and the desktop closes the window.

Now: file-tracking R36, R42, R43: a submenu item draws `›` in its shortcut's
place and opens its submenu beside it, the submenu's top level with the
item's; a menu has any number of items, and one taller than its room on
screen scrolls with `▲` and `▼` rows, by the wheel, and while the pointer
rests on an arrow row.

Now: toolkit-parts R27 (Menus): each menu is a `PopUpMenu` over
`Desktop::CreateMenuWindow(anchor, menu)`, whose answer is the row picked or
none for Escape or any other closing the worker reports; the item titles are
cut to the pop-up menu's 64 bytes and its shortcuts to 16. A menu window has
its items, and none is built from widgets.

### Dock

A `dock` window centred along the screen's bottom, 4 units above its edge,
64 units high and `8 + 56n + 4(n − 1)` wide for `n` found apps, made once
the desktop has every found app (`found-app`'s `count`), and none with no
found apps, with fill
`dock.fill`, a 1-unit border `dock.border`, square corners, padding
4 and gap 4. Each tile is a button 56 × 56, radius 12, filled as R37 says,
its icon 48 × 48 centred and its accessible label (`SetLabel`) the app's
name. A tile with no
background has fill `dock.tile.hover` while hovered and
`dock.tile.pressed` while pressed.

Now: toolkit-parts R30 (Dock): each tile is a toolkit `IconTile` over the
app's `AppIcon`, 48 units across, with the look above unchanged: its side the
icon's and 8, radius 12, padding 4, and its fill set from R37's background.

### About windows

320 × 220, not resizable, titled `About Solibre` or `About <name>`, holding
a column centred both ways, gap `card.gap`, fill `card.fill`:

| Window | Content |
| --- | --- |
| About Solibre | `Solibre` in `font.title`, `text.title`; then `Edition <edition id>`, left out when the command line names no edition, and `Linux <release> <machine>`, from the kernel command line and `uname`, in `font.body`, `text.secondary` |
| About an app | its icon, 48 × 48; its name in `font.title`, `text.title`; its id in `font.body`, `text.secondary` |

Now: toolkit-parts R33, R34: the desktop keeps only About Solibre. An app's
About is the app's own window, shown by the toolkit in the app's process when
the app is sent `about` (R39's `open-about`), as toolkit-parts' About window
says; the row "About an app" is that window's, not the desktop's.

Now: adoption R9: the window's column is the toolkit's card layout
(`SetCardContent`) with its justify and align set back to centered, so it
also has padding `card.padding` (24); no line moves.

### Files window

Titled with the shown folder's display name: `Home` for the home folder;
`Desktop`, `Documents`, `Downloads`, `Music`, `Pictures` and `Videos` for
its six; else the folder's name, which, when over 128 bytes, is cut at
the last UTF-8 character boundary within 125 bytes and ends in `…`, in
the title and the toolbar alike. In every name Files shows, in a row, the
title and the toolbar, each byte that isn't part of valid UTF-8 shows as
U+FFFD, before that cut. 720 × 480, minimum 480 × 320, resizable.
A row of:

- a sidebar 168 wide, fill `sidebar.fill`, padding 8: a column of the
  seven places in that order, each a button 28 high with the `folder` icon
  and its display name, the shown place's filled `sidebar.item.fill.selected`;
- a column growing to the rest: a toolbar 40 high with `‹` (Back) and `›`
  (Forward) buttons and the title in `font.body`, `text.title`; a header
  row `Name`, `Kind`, `Size` in `text.secondary`; then the list.

The list's rows are 28 high: the `folder` or `document` icon, the name
(growing, one line with an ellipsis), the kind 96 wide and the size 88
wide, aligned `end`. Names starting with `.` are left out. Folders come
first, then the rest, each by name as dock order compares names. Kind and
size are, for a folder, `Folder` and `—`; a regular file, `Document` and
its size; a symlink, never followed, `Link` and `—`; anything else, `Other`
and `—`. A size below 1,000 bytes reads `<n> bytes` (`1 byte`), else one
decimal, rounded half up, of the first of KB, MB, GB and TB (powers of
1,000) that keeps it below `1000.0`, or of TB: `1.5 KB`, and `1.0 MB` for
999,999 bytes. Files reads at most a folder's first 10,000 entries, in
the order the file system gives them, names starting with `.` counted
among them; a folder with more ends its list with the row
`More items not shown`. The selected row's fill is
`list.row.fill.selected` and its texts `list.row.text.selected`.

Now: files-app, Window, R8, R14, R20 to R27, R29, R30: the window is
800 × 480, minimum 600 × 320; the sidebar holds the places, the pinned
folders and the Trash; the toolbar holds Back, Forward, a path bar of
crumbs and a filter field; the header is buttons that sort, and a Modified
column and a kind icon from the extension join the rows; a folder's size is
its count of entries; a status bar 24 high shows the counts and the
selection; entries whose names start with `.` show by window setting; and
Files starts with the windows it remembered. Where this section's text
differs, files-app's wins.

Now: text-editor R17: a document row activated as R55 says sends the
document's path to the core, and Files' folder list is the `browse/`
library, its `FolderView` the sidebar and the column beside it, which Text
Editor's Save and Open windows show too; the window is the toolbar and the
title around it.
Now: file-libraries R8, R9: that folder list is the file-chooser library's,
and Files' `browse/` folder is gone.

Now: files-whole-filesystem R1, R4, R5: the sidebar starts with a `Computer`
place, the folder `/`, above Home, and a window showing `/` is titled
`Computer`; outside the home folder and the Trash the path bar's buttons
start at `Computer`, not `Home`.

### Toolkit API

Added to toolkit-demo's [Toolkit API](../toolkit-demo/spec.md#toolkit-api):

| Class | Calls |
| --- | --- |
| `Application` | `OnQuit(→ bool)`, `OnReopen`, `OnSettings`; `AddMenu(title) → Menu`; `Scale()`, `ScreenSize()` (the screen's size in units), `BundleFolder()` (`environment`'s `bundle`; Now: toolkit-parts R37: a `std::optional<std::string>`, none when no bundle started the connection), `OnEnvironment` |
| `Menu` | `AddItem(title, shortcut) → MenuItem`, `AddSeparator`, `SetTitle`; `Remove`, which removes this menu alone, destroying it and its items: later menus move up one place, their objects and items still valid |
| `MenuItem` | `SetTitle`, `SetEnabled`, `SetShortcut`, `OnPicked` |
| `Image` | `SetPixels` gains an `Alpha` mode: `kOpaque`, `kStraight`, `kPremultiplied`; `SetIcon(folder, name, size)` reads both rasters of the bundle folder's icon `name` ([Icon files](#icon-files)) at the call, needing them `size` × `size` and 2`size` × 2`size` pixels, and shows it `size` × `size` units from the raster R42 picks, at each scale change too; when `size` is outside 1 to 48 units, `name` breaks the manifest's `icon` rule or either raster can't be read, it gives `Error::kIconUnreadable` and changes nothing. The desktop gives 48, Files 16 |
| `Column`, `Row`, `Box` | `Remove(child)` (toolkit-demo's) takes `child` and its subtree out of the container and of the window's scene at the next commit, and gives it back to the caller, who destroys it or adds it elsewhere; for a widget that isn't its child it gives null and changes nothing |
| `List` | `OnRowDropped(row)`, called with a row's number just before the list destroys the widget its builder made for that row, as the worker stops wanting it or a smaller `SetRowCount` takes it, and for a widget the list can't place, whose destruction has begun by then; so an app holding that widget can forget it; not called when the list itself is destroyed |
| `Button` | `OnClicked(handler(count))` as well as toolkit-demo's `OnClicked(handler)`, the handler taking a `std::uint32_t` click count (R73: 1 for a click, 2 for the second of a double click, up to 255), each click delivered at once; the handler given last, of either form, is the one that runs, and the plain one runs once per click whatever its count (Now: toolkit-parts R4: the handler is given a `Click` holding the count and the held `Modifiers`); `SetContent(widget)`, replacing the button's text with `widget` (such as a `Row` of an image and a label), which `SetText` replaces again; a control anywhere in it gives `kControlUnderButton`; `SetFill` (as `Column`'s, its hovered, pressed and disabled looks resolved from that role as the worker resolves a button's), `SetRadius`, `SetPadding`; `OnHovered(bool)`, called with true when the pointer comes onto the button and false when it leaves (`hovered`) |
| `Window` | `SetTitle(title)` (`set-title`; a title `create-window` wouldn't take gives `kOutOfRange`); `OnKey` (the `key` message's `keysym`, `text`, `pressed` and `repeat`, for each key toolkit-demo R26 and this spec's R29 don't take, while it has keyboard focus), `OnFocused` (`focus`'s `focused`, false too when an open menu takes keyboard focus, R35) |
| `Desktop` (`solibre/toolkit/desktop.h`) | made from a connected `Application`; `OnFoundApp`, `OnAppState`, `OnFocusedApp` (the focused app, its Settings state and its further menus), each first given what came before it (R51), and `OnDismiss`; `Activate`, `QuitApp`, `OpenSettings`, `ShowAbout(app)` (Now: toolkit-parts R32: `open-about`), `Pick`; `RaiseWindow(window)` (`raise-window`, R39; a `bar`, `dock` or `menu` window gives `kOutOfRange`); `CreateWindow(kind, at, size)` making a `bar` or `dock` window at a place; `CreateMenuWindow(anchor, menu)` (Now: toolkit-parts R27: the call has no form without a pop-up menu) making a `menu` window anchored to a widget of the `bar` window ([Menus](#menus)), giving `kAnchorNotInBar` for a widget outside it; a second `bar` or `dock`, or a third `menu`, gives `kTooManyDesktopWindows` ([Limits](#limits)); each failing call making nothing |
| `Error` | gains `kNotDesktop` (R51), `kIconUnreadable`, `kAnchorNotInBar` and `kTooManyDesktopWindows`; for R49, `kTooManyMenus` (a ninth further menu), `kMenuTitleInvalid` (a menu title that isn't 1 to 64 bytes of display text), `kTooManyMenuItems` (a 33rd item, separators counted), `kMenuItemInvalid` (an item id above 2³¹ − 1, or a title that isn't at most 64 bytes of display text, or isn't empty for a separator), `kMenuItemRepeated` (an item id another item of the app has), `kShortcutInvalid` (a shortcut [Limits](#limits) doesn't allow, `Super+Q` and `Super+W` included) and `kShortcutRepeated` (one another item of the app has); `kWindowTooSmall` (a `bar`, `dock` or unanchored `menu` window of width or height 0, or a normal one below its minimum size, R35) |

Now: text-editor (Toolkit API): `TextArea`, `AreaText`, `Application`'s
`OnOpen`, `StartedToOpen` and `OpenDocument`, and `Window::Raise` are added
by text-editor's [Toolkit API](../text-editor/spec.md#toolkit-api).

Now: files-app R37, R38, R42 to R44: `TextField` gains `Focus`, `SetFirstFocus`,
`OnFocusChanged` and `HasFocus`, `List` gains `ScrollTo`, and `Window` gains
`ClearFocus`.

### Theme additions

| Kind | New roles |
| --- | --- |
| Colour | `menubar.fill`, `menubar.border`, `menubar.text`, `menubar.title.fill.open`, `menu.fill`, `menu.border`, `menu.text`, `menu.shortcut`, `menu.text.hover`, `menu.text.disabled`, `menu.shortcut.hover` (as `menu.text.hover`), `menu.shortcut.disabled` (as `menu.text.disabled`), `menu.item.fill.hover`, `menu.separator`, `dock.fill`, `dock.border`, `dock.running` (`accent`, blue), `dock.active` (a new token `active`, green: `#2fa84f` light, `#3cc463` dark), `dock.tile.hover`, `dock.tile.pressed`, `sidebar.fill`, `sidebar.item.fill.selected`, `list.row.fill.selected`, `list.row.text.selected` |
| Font | `font.menu` (a new token `menu`: Inter 13, weight 400), `font.menu.app` (a new `menu-bold`: Inter 13, weight 700) |

Accessibility roles gain `menu-bar`, `menu`, `menu-item` and `toolbar`.

### Limits

| Limit | Value |
| --- | --- |
| An app's further menus | 8; 32 items each; titles of at most 64 bytes of display text. Now: file-tracking R42: any number of items, bound only by memory |
| Item ids | unique among one app's menus, separators' 0 aside |
| A shortcut | `Super+` or `Super+Shift+`, then `A` to `Z` or `0` to `9`; not `Super+Q` or `Super+W`; unique among one app's items |
| Desktop windows | the desktop's only: one `bar`, one `dock`, at most 2 `menu`. Now: file-tracking R36: at most 3, the third a submenu |
| `open`s kept for a busy or hung app | Now: text-editor R15: 8 |
| Found apps | 16 |
| Unidentified connections | 8 of the core's 16 app connections (R8) |
| The desktop's connection, worker and process | one each, counted in none of scene-workers' 16s, so the core holds 16 app connections and the helper 16 workers and 16 apps besides them (R7) |
| About windows | one open (R39); Now: toolkit-parts R33: each app's own About window is one of the app's 256 windows |
| Messages kept for a busy or hung app (R28) | one each of `quit`, `reopen` and `settings`, and up to 32 `picked`; a later `picked`, or a second of the others, is dropped |

### Messages

| Program | Text | Then |
| --- | --- | --- |
| core | `display-core: <manifest path>: <problem>` | skips the bundle |
| core | `display-core: cannot start <app id>: <strerror>`, `display-core: cannot start the desktop: <strerror>` | carries on |
| core | `display-core: <file>: unknown app <id>` | skips the node |
| core | `display-core: the desktop keeps failing` | R33 |
| desktop | `desktop: cannot connect to the display` | exit 1 |
| desktop | `desktop: cannot make the menu bar` | exit 1 |
| desktop | `desktop: <cause>` (`Application::LastFailure()`, as the demo's) | exit 1, after `Run` |
| files | `files: cannot connect to the display` | exit 1 |
| files | `files: cannot make the window` | exit 1 |
| files | `files: <cause>` (`Application::LastFailure()`, as the demo's) | exit 1, after `Run` |
| files | `files: turn <n> ms`, for an event-loop turn of 100 ms or more (`Now: files-app Q2`) | carries on |
| files | `files: cannot watch the <name> config` and `files: cannot keep the <name> config: <message>` (`Now: config R10, R11`) | carries on |
| init | `init: cannot make <path> for the user: <strerror>` | carries on |

### Edition layout

Owned by uid and gid 0:

```text
applications/demo.app/icons/                     dir 0755
applications/demo.app/icons/demo-1x.pam          file 0644
applications/demo.app/icons/demo-2x.pam          file 0644
applications/files.app/                          dir 0755
applications/files.app/files                     file 0755
applications/files.app/manifest.kdl              file 0644
applications/files.app/icons/                    dir 0755
applications/files.app/icons/<icon>-<1x|2x>.pam  file 0644, for files, folder, document, text, image, pdf, audio, video, archive and trash
services/org.solibre.desktop/                    dir 0755
services/org.solibre.desktop/desktop             file 0755
services/org.solibre.desktop/manifest.kdl        file 0644, a comment only, as display-core R50
services/org.solibre.desktop/icons/              dir 0755
services/org.solibre.desktop/icons/app-1x.pam    file 0644
services/org.solibre.desktop/icons/app-2x.pam    file 0644
```

Now: toolkit-parts R29: the desktop's `icons/` and its two files are not in
the edition; the toolkit's bundle, `libraries/org.solibre.toolkit/0/`, holds
`icons/` (dir 0755) with `app-1x.pam` and `app-2x.pam` (file 0644), the
generic app icon, in their place. The desktop's tiles and About window fall
back on it.

Now: text-editor R31: the edition also holds `applications/text-editor.app/`
(dir 0755) with `text-editor` (file 0755), `manifest.kdl` (file 0644) and
`icons/` (dir 0755) holding `text-editor-1x.pam` and `text-editor-2x.pam`
(file 0644).

Now: system-settings R21: the edition also holds
`applications/system-settings.app/` (dir 0755) with `system-settings` (file 0755),
`manifest.kdl` (file 0644) and `icons/` (dir 0755) holding `system-settings-1x.pam`
and `system-settings-2x.pam` (file 0644); its tile is the dock's second, between
Files and Text Editor, by dock order.

Now: files-app R8, R25: Files' `icons/` also holds the `<icon>-<1x|2x>.pam` of text,
image, pdf, audio, video, archive and trash (file 0644).

Now: file-libraries R30: Files' `icons/` holds `files-1x.pam` and
`files-2x.pam` alone; the kind icons' rasters are the default icon theme's,
`icons/org.solibre.icons/<icon>-<1x|2x>.pam` (file 0644).

Now: spreadsheet R43: the edition also holds `applications/spreadsheet.app/`
(dir 0755) with `spreadsheet` (file 0755), `manifest.kdl` (file 0644) and
`icons/` (dir 0755) holding `spreadsheet-1x.pam` and `spreadsheet-2x.pam`
(file 0644); its tile is the dock's second, between Files and System Settings,
by dock order.

### Component docs

The desktop's pages are for users and app authors: what the bar, menus
and dock do, how an app's menus, Quit, reopen and Settings reach it, and
why the desktop draws menus without the app. Files' are for its users:
browsing, its windows, and what waits for task 7. Each `README.md` is as
toolkit-demo's Component docs say.

### Reference cases

Now: toolkit-parts R64 (Reference cases): `about` shows About Solibre only, and
the cases of toolkit-parts' Reference cases are new; every other case keeps
its look.

| Case | Draws |
| --- | --- |
| `menu bar` | 1280 × 200: the bar with the demo focused and its app menu open |
| `menus` | 320 × 240: an app menu with Settings disabled, an item hovered and `Force Quit`; Files' `File` menu |
| `dock` | 200 × 72: two tiles, one `dock.running`, one `dock.active`, at scales 1 and 2 |
| `alpha surface` | 128 × 64: an alpha icon over two fills |
| `about` | About Solibre (Now: toolkit-parts R34: an app's About is its own, the toolkit's `about window` case) |
| `files home`, `files empty`, `files error` | Files' window on a fake folder, each drawn twice: as first shown, which is the reference, and after the window has shown another of the three and come back, which is the same below the toolbar (its Back and Forward buttons say where the window has been), so the header row and the list or message are each there once; the home case also writes `files-boxes.txt`, the `documents` row, the `‹` button and the sidebar's `Documents` by name, in screen pixels at scale 2 from the window's content box's corner, as `files browse` clicks them |
| `desktop scale 2` | 1280 × 800 units, the smoke boot's screen, at scale 2: the bar, the dock and Files' window; writes `desktop-boxes.txt`, each tile, bar title and menu item by name. Now: text-editor R40: the dock has three tiles, Files, Text Editor and the demo in dock order, and the boxes file names `tile-text-editor` too. Now: system-settings R29: four tiles, Files, System Settings, Text Editor and the demo, and the boxes file names `tile-system-settings` too. Now: spreadsheet R43: five tiles, Files, Spreadsheet, System Settings, Text Editor and the demo, and the boxes file names `tile-spreadsheet` too |

### Smoke test

Now: toolkit-showcase R44 (Smoke test): every reference showing the demo's
window, the focus color or the bar over them is taken again (`focus-demo`,
`app-menu`, `hung-menu`, `frozen-menu`, `about-demo`, `about-solibre`,
`dock-launched`, `system-menu`, `panel-*`, `dialog-above`); the rows keep their
sends, and `hung quit` shows the Behavior page before it stops the demo.

Now: toolkit-parts R65 (Smoke test): `about-demo` is the demo's own window, and
every reference showing the bar while the demo is focused, `focus-demo`,
`app-menu`, `hung-menu` and `frozen-menu`, reads `Toolkit Demo  Edit`;
`desktop-boxes.txt` is unchanged. Four rows follow `app about`: `demo parts`,
`dialog above`, `panel hides` and `demo undo`.

Now: text-editor R41: before boot 2's rows the smoke test writes `notes.txt` in the user's downloads, and after `app about` boot 2 has Text Editor's rows `editor open`, `editor typing`, `editor hung typing`, `editor save` and `editor quit`; every reference showing the dock shows its third tile.

Now: system-settings R30: every reference showing the dock shows its fourth tile, System Settings' second.

Now: spreadsheet R47: every reference showing the dock shows its fifth tile, Spreadsheet's second. Before boot 2's rows the smoke test also writes `sums.csv` in the user's downloads, and after `editor quit` boot 2 has Spreadsheet's rows `sheet open`, `sheet edit`, `sheet hung`, `sheet save` and `sheet quit`; `files-boxes.txt` names `row-sums` too. Boot 1 gains `settings start` after `keyboard hotplug` (a click on its tile, then a drag of its window to (840, 120)), and its `windows shown` lists `One`, `System Settings` and `Two`; boot 2 starts System Settings from its tile in `frame time at scale 2` and quits it by Super+Q, and gains `settings open`, `settings dark`, `settings hung`, `settings keyboard` and `settings kept` after `worker frame times`. Boot 1's tile clicks read `desktop-boxes.txt` at half its scale 2 pixels.

Now: canvas-slider R35: boot 2 gains the rows `demo slider` and
`demo pointer area` just before `hung quit`.

Boot 1's startup file is `desktop`, `test-client "One"`,
`test-client "Two"`; its rows pass as before, their references retaken,
its `idle core` row holds for the desktop and its worker too, and it gains
`desktop identity` (the desktop's status: `Uid` and `Gid` 105, no groups,
capabilities 0, `NoNewPrivs` 1) and `user folders` (each path of
[Built-in user](#built-in-user) with its owner, group and mode).

Each row's `PASS` or `FAIL` line stays as filesystem-hierarchy R36 says,
and is followed by a line `  time  <label>  <n> s`, which no check reads;
each boot ends with `boot <name>: <n> s` and the run with
`smoke test: <n> s`, the total Q5 is read from, then, when that is over
360, `smoke test: near the 420 s limit`, so a run creeping towards Q5's
limit shows before it fails. A check's limit runs from
the send before it, and the checks after one send share that limit: a
row's second check never starts a limit of its own. A launch row
(`dock launch`, `demo relaunch`, `files launch`) whose conditions all
hold, but more than 20 seconds after its click, fails as
`  FAIL  <label>  (expected: within 20 seconds, not <n>)` (Q5).

Boot 2 runs the shipped startup file. `desktop shown` and `dock launch`
come before `frame time at scale 2`; the demo's rows follow as before but
for their references; `demo frozen` also, once marked, clicks the bar's
`Toolkit Demo` title and passes on `frozen-menu` (the menu open with
`Force Quit Toolkit Demo`) within 5 seconds, then sends Escape; and
`demo killed` also passes only when `core/apps` loses the demo within 5
seconds. The new rows, the first two as placed above and the rest after
`demo killed`. A row's Super+K is QMP's `send-key` of qcode `meta_l`
then K, which needs no grab (source: research/command-key.md).

| Label | Sends | Passes when |
| --- | --- | --- |
| `desktop shown` | screendumps | `desktop-shown` (bar `Solibre`, both tiles bare) within 30 seconds; `core/apps` empty |
| `dock launch` | a click on the demo's tile | `dock-launched` within 30 seconds; `core/apps` the demo `running`, focused, 1 window |
| `demo relaunch` | a click on the demo's tile | its window within 30 seconds, its tile green |
| `demo stays open` | a click on its close button | within 5 seconds its window gone, `core/apps` the demo `running`, focused, 0 windows, and `demo-no-windows` (tile green, bar `Toolkit Demo`) |
| `demo reopen` | a click on its tile | its window back within 5 seconds |
| `files launch` | a click on Files' tile | `files-home` (six folders) within 30 seconds; Files green, the demo blue |
| `files browse` | a double click on the `documents` row (two clicks in a row, R73, the second pressed 30 ms after the first is released, 5 ms over the 25 ms within which libinput 1.32.0 drops a press that follows a release as a switch bounce); a click on `‹`; a click on `Documents` in the sidebar; a click on `‹` | after each, within 5 seconds: `files-documents` (titled `Documents`, one header row, `This folder is empty` once); `files-home` (titled `Home`, one header row); `files-documents`; `files-home` |
| `files new window` | Super+N | `files-two` within 5 seconds; `core/apps` Files with 2 windows |
| `focus by window` | a click in the demo's content, clear of its controls | `focus-demo` (the demo green, Files blue, bar `Toolkit Demo`) within 5 seconds |
| `system about` | a click on `Solibre`; on `About Solibre`; on its close button | `system-menu`; `about-solibre`; it gone; within 5 seconds each |
| `app about` | the same through `Toolkit Demo` and `About Toolkit Demo` | `app-menu`; `about-demo`; it gone |
| `files quit` | a click on Files' tile; Super+Q | within 5 seconds both its windows gone, Files gone from `core/apps` with no `files:` line in the kernel log (Files prints one when it ends other than by its quit, so this reads its exit as 0), the demo focused, and `files-quit` (its tile bare) |
| `hung quit` | `SIGSTOP` to the demo; a click on `Count`; once `not-responding`, a click on the bar's `Toolkit Demo`, then on `Force Quit Toolkit Demo` | `hung-menu` (the bar and the menu open, within 5 seconds of the first click); then within 5 seconds of the second click the demo's process gone, which a stopped process does only on `SIGKILL`, its window gone, `core/apps` empty, and `hung-quit` (bar `Solibre`, tiles bare) |

## Quality requirements

- **Q1:** `scripts/check` and the full `scripts/audit` pass with no floor
  or limit lowered, as toolkit-demo Q1 says, over the new and changed C++:
  the desktop, Files, the toolkit and the display's changes.
  The audit's `image vulnerabilities` step is left out of this requirement
  for this task. Its findings come from the base image's Ubuntu packages and
  are mostly on master: with the image's pins bumped to the archive's
  current versions, the scan finds 1009 findings in 72 packages, and
  master's dev image 1263 findings in 74 packages. Eight packages are
  vulnerable on the branch and not on master, all libraries that
  `librsvg2-bin`, the one package the branch adds, depends on: `libcairo2`,
  `libcairo-gobject2`, `libgdk-pixbuf-2.0-0`, `libgdk-pixbuf2.0-common`,
  `libglib2.0-0t64`, `libharfbuzz0b`, `libjpeg-turbo8` and
  `libpixman-1-0`. Every other audit step must still pass, and no floor
  or limit is lowered.
  Unattended decision: the exclusion also covers `librsvg2-bin`'s
  dependencies. They live only in the development container, never in the
  OS image: icons are converted at build time from the project's own
  trusted SVGs, and the OS has its own FreeType and HarfBuzz from
  `vendor/`. Updating the dev image's pins belongs to its pin-update
  routine, `scripts/apt-pin-versions`, not to this task. Option not
  chosen: pin or upgrade the eight packages on this branch. Since master
  commit 0126fed4 the dev-image scan is no longer a step of
  `scripts/audit` but the scheduled `scripts/scan-dev-image`, so the audit
  does not run it.
- **Q2:** The audit's harnesses cover version 3 of `app`, `worker` and
  `processes`, by seat-helper-split Q2's rules; one more takes any bytes
  of at most 4 KiB as a manifest (R5), and another any bytes of at most
  40 KiB as an [icon file](#icon-files), since a machine install's bundles
  supply them.
- **Q3:** display-core Q3's and scene-workers Q3's limits hold in both
  boots with the desktop on screen.
- **Q4:** toolkit-demo Q4's frame budgets hold in boot 2.
- **Q5:** `make smoke-test` meets console-shell Q1 as this task raises it
  (R67, Assumptions' user decision), under 7 minutes (420 seconds) after
  an up-to-date `make build` on the user's Mac, as its printed total
  shows ([Smoke test](#smoke-test)), with no check cut; each launch row passes within 20
  seconds of its click, the smoke test failing one that takes longer,
  though the row waits its 30 seconds, so a slow launch is told from a
  broken one.
- **Q6:** Each helper still holds at most seat-helper-split Q3's 2,000
  lines.
- **Q7:** Every new or changed file passes its guide's linters; manifests,
  SVGs and PAM files go on the scripts' `# No guide` lines.
- **Q8:** With no input and no app changing, the desktop and its worker use
  no CPU time over `idle core`'s 3 seconds.

## Constraints

- As toolkit-demo's Constraints say: C++23 on musl with `-fno-exceptions`,
  `-fno-rtti` and `std::expected`; vendored code pristine; zero legacy
  folders, with paths only from `config/paths.kdl`; incremental builds.
- No SVG library or image decoder in the OS: the host rasterises icons.
- The process helper's interface stays narrow: it reads no manifest (R10).
- Written against the toolkit's public headers and the protocol schemas,
  since toolkit-demo may still change in its review; this task rebases on
  it at each phase boundary.

## Assumptions

- **User decision (window limit, 2026-11-30):** Files has no cap of its
  own. The display server's limit on the windows of one app connection goes
  from 8 to 256 (scene-workers' Limits, `Now: desktop R53`), and its 64 Mi
  device-pixel budget per connection stays. When the display refuses a
  Files window, by either limit, New Window or `reopen` opens nothing and
  Files carries on, its windows unaffected. Not chosen: a cap in Files.
- The desktop's program is a service, not an `.app`, so it is never a found
  app; the test client stays a developer tool, off the dock.
- About Solibre reads the edition id from the kernel command line's last
  `solibre.edition=`, as init does (filesystem-hierarchy R22).
- The desktop's restart rule (R33) follows scene-workers R47's for workers.
- The task's menus that "the server draws" are met by the desktop drawing
  the server's copy of each app's declaration (R22, R34), not by the app,
  so they need nothing from the app and open while it hangs.
- At a fractional scale an icon's 2× raster is scaled nearest neighbour,
  as any surface is (R42).
- Surfaces gain alpha (R41), since an icon over its tile's background needs
  it; windows stay opaque. Not chosen: opaque square icons, which hide the
  tile's background.
- Every app learns the screen size and scale (R42), so any raw surface, not
  only the desktop's icons, can be drawn for the scale.
- The demo's window takes the app's new name as its title (R57), so the
  record's title checks read `Toolkit Demo`.
- Names compare by code point after lowering ASCII letters (dock order,
  Files), as localised collation would need more than this task.
- `core/apps` is a new file rather than a column of `core/windows`, so the
  record's format and its readers don't change.
- **QEMU's grab limits Super in `make run`.** In QEMU 11.1's cocoa window,
  Command reaches the guest as Super only while the window holds QEMU's
  grab, from the pointer entering the window while it is the key window,
  or a click in it, until the pointer leaves or the window loses focus.
  Ungrabbed, Cmd+Q opens QEMU's quit alert, and Cmd+W, Cmd+, and Cmd+N
  reach neither QEMU nor Solibre; no QEMU option changes that (source:
  research/command-key.md). The smoke test is unaffected (Smoke test).
  Not chosen: Ctrl, which apps need.
- **The desktop's worker sees other apps' data (user's decision).** The
  task's "privileged client" overrides gui.md's "Sandboxed workers" rule
  for the desktop's worker only, within the limits R2 writes into gui.md.
  Not chosen: the core drawing the menus itself; each app's worker drawing
  its own open menus.
- The core's key events carry no modifier state yet (source:
  research/command-key.md), so R29's Super and Shift come from the key
  presses and releases the core reads.
- **Unattended decision:** the desktop's worker places and sizes a `menu`
  window from its `anchor` (App interface, [Menus](#menus)), and the
  toolkit gains `Desktop::CreateMenuWindow`, `Image::SetIcon`,
  `Window::OnKey`, `Window::OnFocused` and their errors
  ([Toolkit API](#toolkit-api)), since apps couldn't do what these need:
  the desktop can't measure text to place or size a menu (R26), the
  desktop and Files need icons (`SetIcon`: R37, R39, R42), the desktop
  needs Escape (`OnKey`: R26), and Files its keys and the window that last
  had focus (`OnKey`, `OnFocused`: R53, R55). Not chosen: a toolkit call that measures text,
  a round trip to the worker every time; the worker reporting node boxes
  to every app; the desktop and Files each reading PAM themselves, two
  readers of one format.
- **Unattended decision (R7):** an app is not dumpable from `Connect` on,
  not from its `exec`. Not chosen: the kernel's Yama with
  `ptrace_scope` 1, a new kernel feature, which would close the time
  before `Connect`.
- **Unattended decision (R46):** R46 replaces only toolkit-demo R57's first
  sentence, so `Application::LastFailure()` and "the library never prints"
  stand. Not chosen: striking all of R57.
- **Unattended decision (R50):** R50 says the menus and `set-app` are sent
  "in the replay's transactions (toolkit-demo R54)", since a replay of
  more than 4,096 changes is several transactions. Not chosen: keeping
  "in that transaction".
- **Unattended decision (the desktop's and Files' failure lines):** the
  desktop and Files say why they failed as the demo does
  ([Messages](#messages)), through a run that tests check as `run_demo`
  is, since the toolkit prints nothing now (toolkit-demo R57's
  `LastFailure()`). Not chosen: no lines, so a desktop or Files that dies
  says nothing in the log; only the `<cause>` line.
- **Unattended decision (About Solibre without an edition):** when the
  kernel command line names no edition (or an empty one), About Solibre
  leaves its edition line out and shows the `Linux` line alone. Not chosen:
  showing `Edition ` with nothing after it; showing `Edition unknown`,
  which says something the command line didn't.
- **Unattended decision (Files' selection):** `List::OnRowDropped` lets
  Files restyle a selected row in place, so a double click's second
  press lands on the same row. Not chosen: rebuilding the list at each
  selection, which loses its scroll and the second press; a `List` call
  giving a built row's widget, which Files would have to downcast.
- **Unattended decision (smoke times):** the smoke test's seconds go on a
  `  time` line of their own after each row's check line, so
  filesystem-hierarchy R36's `  PASS  <label>` and
  `  FAIL  <label>  (expected: <text>)` lines, and the smoke test's bats
  cases that match them, stay as they are. Not chosen: changing R36's
  format through R67, giving `  PASS  <label>  (<n> s)`.
- **User decision (Q5, smoke test time):** the spike's full run took 387
  seconds, over console-shell Q1's 5 minutes, with launches of 2 to 4
  seconds and the time in rows that were there before. At the rebuild's
  start the base commit's `make smoke-test` is timed (267 seconds); then
  console-shell Q1's limit is raised to 7 minutes, the change noted in that
  spec (R67), and no check is cut. Not chosen: cutting or merging rows;
  keeping 5 minutes.

## Open questions

None.


## Change log

| Date | Ids | Change | Why |
| --- | --- | --- | --- |
| 2026-11-27 | R25 to R27, R37, R39, R42, R53, R55; App interface, Menus, Toolkit API, Assumptions | `create-window` gains `anchor` and a fitted `menu`; the toolkit gains `CreateMenuWindow`, `SetIcon`, `OnKey`, `OnFocused` and `kIconUnreadable` | Design open question 1, an unattended decision: the interfaces were short of what these need |
| 2026-11-27 | Menus | An item's title and shortcut are 16 units apart, not 14, and an item with no shortcut counts its title alone | spec-3 spec-reviewer 1, 4: the gap gave 46 under the box model |
| 2026-11-27 | App interface | `create-window`'s anchor rules and protocol errors; `x`, `y` ignored for an anchored `menu` | spec-3 spec-reviewer 2 |
| 2026-11-27 | Toolkit API, Icon files | `SetIcon` takes a `size`, reads both rasters at the call and rejects a bad `name`; `CreateMenuWindow` gains `kAnchorNotInBar` and `kTooManyMenuWindows`; `OnKey` and `OnFocused` say what they carry | spec-3 spec-reviewer 2, 3, 5 |
| 2026-11-27 | R35, R51; Assumptions | R35 places an anchored `menu` below its anchor; `Connect` returns once the first `environment` has come; the Assumption says which requirement needs which call | spec-3 spec-reviewer 6, 7, 8 |
| 2026-11-27 | Menus | An anchored `menu` is placed from its anchor at each layout of the bar, and stays at its last place once its anchor is removed | spec-4 spec-reviewer 1 |
| 2026-11-27 | App interface | `create-window`: a second `bar` or `dock`, or a third `menu`, is a protocol error | spec-4 spec-reviewer 2 |
| 2026-11-27 | Toolkit API | `SetIcon`'s `size` is 1 to 48 units, any other giving `kIconUnreadable` | spec-4 spec-reviewer 3 |
| 2026-11-27 | App interface, Dock | `found-app` gains `count`; the desktop makes its dock once it has every found app, and none with no found apps | design-1 architecture-reviewer 8: the dock was made again for each `found-app` |
| 2026-11-27 | Placement | The dock rule's band is the screen's bottom 68 units whether or not a dock is shown, not the dock's top edge | spec-5 spec-reviewer 1: with no dock, or before it is made, the edge had two readings |
| 2026-11-28 | Smoke test, Q5 | Rows print their seconds on a `  time` line, boots and the run their totals; checks after one send share its limit; a launch row past 20 seconds fails, its wait staying 30 | rebuild-1 entry 2 (spike-1 spec-reviewer 12, performance-reviewer 1, 3; spike-spec-1 spec-reviewer 2) |
| 2026-11-28 | Smoke test, Assumptions | Row times on a `  time` line of their own, R36's check lines unchanged (unattended decision) | rebuild-1 entry 2 (spike-spec-1 project-docs-reviewer 1) |
| 2026-11-28 | Q5, R67, Smoke test, Assumptions | Q5's limit is 7 minutes: the base commit's run took 267 seconds, then console-shell Q1 is raised, with the lines restating it, and no check is cut; a run over 360 seconds prints a near-limit line | The user's answer on Q5; rebuild-1 entry 1 |
| 2026-11-28 | Definitions, Manifest, App interface, Limits | Names and menu titles are display text | rebuild-1 entry 5 (spike-1 security-reviewer 5) |
| 2026-11-28 | R49, Toolkit API | Each menu rule's error named; two the spike did not name are added: `kMenuItemRepeated`, since an item id another item has is a Limits rule that needs an error of its own, and `kWindowTooSmall` for the window floors of `CheckWindowSize`, which toolkit-demo's `kMinimumOutOfRange` does not cover for the desktop's windows | rebuild-1 entry 5 (spike-1 spec-reviewer 10); toolkit-core `TestEveryRuleMapsToItsOwnError` needs one error for each rule |
| 2026-11-28 | Menus, Theme additions | The shortcut's text has `menu.shortcut.hover` and `menu.shortcut.disabled` | rebuild-1 entry 8 (spike-1 spec-reviewer 14) |
| 2026-11-28 | R6, Manifest, Icon files | A manifest or icon that isn't a regular file is refused without waiting | rebuild-2 entry 12 (spike-1 security-reviewer 4, resource-leak-reviewer 4) |
| 2026-11-28 | R14 | A stopped app's windows have no app, so counts and raises take the current run's | rebuild-2 entry 13 (spike-1 bug-reviewer 1, 8) |
| 2026-11-28 | Definitions | Super+K's key is the first letter or digit of its level-1 and level-2 keysyms, in the active layout, else the first layout that gives one | rebuild-2 entry 16 (spike-2 spec-reviewer 6, bug-reviewer 4) |
| 2026-11-28 | Definitions | `,` is a shortcut key too, found as letters and digits are, so Super+, matches | rebuild-2 entry 16 (spike-spec-3 spec-reviewer 1) |
| 2026-11-28 | R8, Limits | At most 8 unidentified connections | rebuild-3 entry 20 (spike-1 security-reviewer 6) |
| 2026-11-28 | R68 | Native tests cover R7 to R9 and R13 | rebuild-3 entry 20 (spike-spec-1 spec-reviewer 8) |
| 2026-11-28 | R26 | A tile press with a menu open activates nothing; a focus change the core makes closes the menu first | rebuild-3 entry 21 (spike-1 bug-reviewer 2) |
| 2026-11-28 | R35 | A press on the `dock` while a `menu` window is shown goes to no worker | rebuild-3 entry 21 (spike-spec-1 spec-reviewer 1) |
| 2026-11-28 | App interface | `environment` gains `bundle`, the path of the bundle folder whose start made the connection | rebuild-3 entry 22 (spike-1 architecture-reviewer 10) |
| 2026-11-28 | Menus | An anchored `menu` is placed once, from the bar's layout at the commit that makes it, and stays there until it is destroyed | rebuild-3 entry 22 (spike-1 spec-reviewer 13, architecture-reviewer 3) |
| 2026-11-29 | R39, App interface | The desktop's `raise-window`, which raises and focuses a normal window of its own; the toolkit's `Desktop::RaiseWindow` comes with the toolkit | rebuild-3 entry 26 (spike-1 spec-reviewer 4) |
| 2026-11-29 | R35, App interface | `dismiss` is sent for every R26 case: a press outside the desktop's windows or on the dock, a core focus change, a taken press | rebuild-3 entry 26 (spike-spec-1 spec-reviewer 1) |
| 2026-11-29 | App interface | `set-title`, which Files uses to follow its folder; its `Window::SetTitle` comes with the toolkit | rebuild-3 entry 27 (spike-1 spec-reviewer 2, architecture-reviewer 5) |
| 2026-11-29 | R26, App interface | `hovered`, so the desktop can switch open menus; its `Button::OnHovered` comes with the toolkit | rebuild-3 entry 27 (spike-1 spec-reviewer 3, architecture-reviewer 4) |
| 2026-11-29 | App interface | `set-button` gains `hover-events`, which `hovered` follows | rebuild-3 entry 27 (spike-spec-1 spec-reviewer 5, spike-design-1 architecture-reviewer 3) |
| 2026-11-29 | R7 | `Connect` moves fd 3 to a close-on-exec descriptor and makes the app not dumpable; R2's gui.md says identity isn't a boundary between apps | rebuild-4 entry 29 (spike-1 security-reviewer 1, 2, bug-reviewer 7) |
| 2026-11-29 | R7 | fd 3 closed only when it was the connection; the app socket's connection made close-on-exec; the not-dumpable checks named, after scene-workers R21 | rebuild-4 entry 29 (spike-spec-1 spec-reviewer 3, 4) |
| 2026-11-29 | R7, Assumptions | The not-dumpable guard holds from `Connect` on, the time before it stated; the path is `/virtual/processes/<pid>/fd` | rebuild-4 entry 29 (spike-spec-2 spec-reviewer 1, project-docs-reviewer 1; spike-2 security-reviewer 1) |
| 2026-11-29 | R46, Assumptions | R46 replaces only toolkit-demo R57's first sentence; the rest of R57 stands. Unattended decision, not chosen: striking all of R57 | rebuild-4 entry 28 (Spec changes waiting on the main agent, item 1) |
| 2026-11-29 | R51, Toolkit API | `Application::ScreenSize` and `BundleFolder` give the latest `environment`'s size and `bundle` | rebuild-4 entry 28 (spike-1 architecture-reviewer 10) |
| 2026-11-29 | R68 | The toolkit's tests cover the Toolkit API's additions that no requirement id names | rebuild-4 entry 28 (spike-spec-3 spec-reviewer 4) |
| 2026-11-29 | R50, Assumptions | R50 says "in the replay's transactions (toolkit-demo R54)". Unattended decision, not chosen: keeping "in that transaction" | rebuild-4 entry 30 (Spec changes waiting on the main agent, item 2) |
| 2026-11-29 | Toolkit API | `Menu::Remove` removes that menu alone, later ones staying valid | rebuild-4 entry 30 (spike-1 bug-reviewer 15, resource-leak-reviewer 2) |
| 2026-11-29 | Toolkit API | `Application::RemoveMenu` goes; `Menu::Remove` removes one menu | rebuild-4 entry 30 (spike-spec-1 spec-reviewer 7) |
| 2026-11-29 | Toolkit API | `Button` gains `SetFill`, `SetRadius`, `SetPadding` and `OnHovered`; `Window::SetTitle`; `Remove(child)` is in the table | rebuild-4 entry 32 (spike S1: the tiles, titles and menu items need a button with its own fill and content) |
| 2026-11-29 | Toolkit API | `Button::SetContent(widget)` replaces the button's text, which `SetText` replaces again; a control anywhere in the content gives `kControlUnderButton` | rebuild-4 entry 32 (spike S6, spike-1 spec-reviewer 9, architecture-reviewer 9) |
| 2026-11-29 | Toolkit API, Assumptions | `List::OnRowDropped`, so Files can restyle a selected row in place (unattended decision) | rebuild-4 entry 32 (spike S38: spike-2 spec-reviewer 4, bug-reviewer 1) |
| 2026-11-29 | Toolkit API | `List::OnRowDropped` is also called for a built widget the list can't place, after its destruction has begun | rebuild-4 entry 32 (spike S45: spike-spec-3 architecture-reviewer 2) |
| 2026-11-29 | R51, Toolkit API | The desktop's messages before their handler are kept from `Connect` on and given when it is set: each found app, each app's latest state, the latest focused set | rebuild-4 entry 33 (spike S8: spike-1 spec-reviewer 11, architecture-reviewer 6) |
| 2026-11-29 | R51, Toolkit API | A `dismiss` before `OnDismiss` is set is dropped | rebuild-4 entry 33 (spike S31: spike-spec-1 spec-reviewer 6) |
| 2026-11-29 | Toolkit API | `Desktop::RaiseWindow`, `CreateWindow` and `CreateMenuWindow` in the table; `kTooManyMenuWindows` becomes `kTooManyDesktopWindows`, also for a second `bar` or `dock` | rebuild-4 entry 33 (spike-1 spec-reviewer 4, 9) |
| 2026-11-29 | R43 | A damaged PNG fails with the same line as an unsupported one; a PNG that can't be read fails with the system's reason; both exit 1, never a traceback | rebuild-4 entry 34 |
| 2026-11-29 | R37 | `dock.running` from a pending start | rebuild-5 entry 36 (spike S14: spike-1 spec-reviewer 22) |
| 2026-11-29 | R36 | The bar and dock are made again when the screen's size changes | rebuild-5 entry 36 (spike S15: spike-1 architecture-reviewer 7) |
| 2026-11-29 | About windows, Assumptions | About Solibre leaves its edition line out when there is no edition (unattended decision). Not chosen: `Edition ` bare; `Edition unknown` | rebuild-5 entry 37 (builder 5b; entry 36's decision 8) |
| 2026-11-29 | Menu bar | Titles are 27 high, above the line; a press on the bar outside a title reaches the desktop | rebuild-5 entry 37 (spike S12: spike-1 spec-reviewer 18, bug-reviewer 2) |
| 2026-11-29 | Messages, Assumptions | The desktop's failure lines, as the demo's (unattended decision). Not chosen: no lines; only the `<cause>` line | rebuild-5 entry 37 (Spec changes waiting on the main agent, item 3) |
| 2026-11-30 | Files window | The 10,000 entries are read in the file system's order, dot names counted | rebuild-5 entry 38 (spike S13: spike-1 spec-reviewer 19, bug-reviewer 10) |
| 2026-11-30 | Files window | A folder name over 128 bytes is cut, ending in `…`, so it fits a title | rebuild-5 entry 38 (spike S39: spike-2 bug-reviewer 5) |
| 2026-11-30 | Files window | Each byte of a name that isn't valid UTF-8 shows as U+FFFD, before the 128-byte cut | rebuild-5 entry 38 (spike S42: spike-spec-3 spec-reviewer 2) |
| 2026-11-30 | Reference cases, Smoke test | The Files cases are each drawn twice to one reference, as first shown and after another folder and back; `files browse` goes into a folder by its row and back, and into the empty one by the sidebar | rebuild-5 entry 40 (spike S25: spike-1 user-findings 1, bug-reviewer 7) |
| 2026-11-30 | Smoke test, Reference cases | "header row" throughout, as Files window says | rebuild-5 entry 40 (spike S40: spike-2 spec-reviewer 3) |
| 2026-11-30 | Messages, Assumptions | Files' failure lines, as the demo's and the desktop's (unattended decision). Not chosen: no lines; only the `<cause>` line | rebuild-5 entry 40 (Spec changes waiting on the main agent, item 3) |
| 2026-11-30 | R53, Assumptions | Files has no window cap: New Window is never disabled and `reopen` always opens a window; the display's windows per app connection go from 8 to 256 (scene-workers Limits, a `Now: desktop R53` note), its device-pixel budget staying; a window the display refuses opens nothing and Files carries on. User decision, not unattended | The user, 2026-11-30 (rebuild-5 entry 40) |
| 2026-11-30 | Smoke test | `files browse` opens the `documents` row by a click and Return, not a double click: in the real run two clicks 17 ms apart (a press and release take 17 ms, measured) opened nothing: the second probably reached Files before the first's selection had, and Return after the selection shows opens it (reported to the main agent for a decision). Not chosen: a pause between the two clicks, which is a fixed sleep | rebuild-6 entry 44 (the batch's instruction on `files browse`) |
| 2026-11-30 | Smoke test | `hung quit` waits for the menu (`hung-menu`) before it clicks `Force Quit`, with no fixed sleep; it reads signal 9 from a stopped process's going, which only `SIGKILL` does; `files quit` reads Files' exit 0 from the absence of a `files:` failure line, as the core prints no line for an app's end | rebuild-6 entry 44 (spike-1 spec-reviewer 8: signal 9 checked) |
| 2026-11-30 | Reference cases | `desktop scale 2` is drawn on the smoke boot's own screen, 1280 × 800 units, so its boxes are the tiles, titles and items where boot 2 clicks them (the 800 × 600 of batch 5 put the dock elsewhere) | rebuild-6 entry 44 (the first boot 2 run) |
| 2026-11-30 | Reference cases, Smoke test | The Files home case also writes `files-boxes.txt`, so `files browse` clicks by the renderer's boxes as boot 2's other rows click by `desktop-boxes.txt`'s and the demo's by `demo-boxes.txt`'s | rebuild-6 entry 44 (spike-1 spec-reviewer 8: coordinates from the reference boxes) |
| 2026-11-30 | App interface (`app-state`), Messages (`kWindowTooSmall`), R53, Open questions | `app-state`'s `windows` reads 0 to 256, as the user's decision and the protocol have it; `kWindowTooSmall` names its floors; R53 points to scene-workers' Limits; the three decisions under Open questions move to Assumptions | rebuild-1 (spec-reviewer 1, 7, 8, 9: spec faults) |
| 2026-11-30 | R28, Limits | R28 gains the clause, and Limits the row, for the messages kept for a busy or hung app: one each of `quit`, `reopen` and `settings`, up to 32 `picked`, later ones dropped. This writes down the cap the code has. User decision | The user, 2026-11-30 (rebuild-1 spec-reviewer 2) |
| 2026-11-30 | R73, App interface | New R73: `pointer` gains `time` (the input event's own time) and `region` gains `count`; the display worker counts clicks (same node, presses within 500 ms of input time, 1 to 255), and a click made with a key counts 1. Interfaces stay at version 3, which this task has not yet released. R55's second click within 500 ms becomes a click of count 2 when Files uses it. User decision | The user, 2026-11-30 (rebuild-1 bug-reviewer 3, test-reviewer 1, spec-reviewer 5: a worker busy restyling a row made the second click late) |
| 2026-11-30 | Toolkit API | `Button::OnClicked` gains a form whose handler is given the click count (an overload; the plain form is unchanged and runs once per click) | The user, 2026-11-30 (R73) |
| 2026-11-30 | R55, Smoke test | R55's second click within 500 ms is a click of count 2 (R73), which Files is given and no longer times itself; `files browse` opens `documents` by a real double click again, not a click and Return. Undoes the 2026-11-30 Smoke test row's workaround. User decision | The user, 2026-11-30 (rebuild-1 bug-reviewer 3, test-reviewer 1, spec-reviewer 5) |
| 2026-12-01 | Smoke test | `files browse`'s double click waits 25 ms between the first click's release and the second's press. Sent with no gap, the first full boot-2 run lost the second click: libinput drops a press that follows a release within 25 ms as a switch bounce, so Files was given one click of count 1 (found by title: only `r1c1` reached Files). A hand never clicks that fast, so the product is unchanged and R55 and R73 stand | rebuild-2 audit run on 941a854e (`FAIL files browse`) |
| 2026-12-01 | Smoke test | `files browse`'s double click waits 30 ms, not 25: a gap of exactly libinput 1.32.0's 25 ms bounce timeout left no margin. User decision | The user, 2026-12-01 (rebuild-3 spec-reviewer, smoke gap) |
| 2026-12-02 | Q1 | The audit's `image vulnerabilities` step is left out of Q1 for this task: its findings come from the base image's Ubuntu packages and are mostly on master (branch, after the pins were bumped to the archive's current versions: 1009 findings in 72 packages; master's dev image: 1263 in 74). Eight packages are vulnerable on the branch and not on master, all dependencies of `librsvg2-bin`, the one package the branch adds. A later task decides on them. Every other step must pass and no floor is lowered. User decision | The user, 2026-12-01 (rebuild-3 spec-reviewer, Q1; evidence in `.vibes/desktop/image-vulns-evidence.md`, re-run on 2026-12-02) |
| 2026-12-02 | Q1 | Unattended decision: the exclusion of the `image vulnerabilities` step also covers the eight `librsvg2-bin` dependencies. They are only in the development container, never in the OS image, and the fix belongs to the dev image's pin-update routine (`scripts/apt-pin-versions`). Not chosen: pin or upgrade the eight packages on this branch. Master's 0126fed4 moved that scan out of `scripts/audit` into the scheduled `scripts/scan-dev-image`. Replaces "a later task decides on them" | Unattended decision, fix-q1-librsvg; evidence in `.vibes/desktop/image-vulns-evidence.md` |
| 2026-12-06 | Q2 | Each fuzz harness explored runs at least 60 seconds from its seed corpus and its fuzz corpus, and an unchanged harness replays them instead; `FUZZ_ALL=1` explores every harness | fuzz-memory R1 to R6, R20. |
| 2026-12-07 | R5, R15, R17, R28, R29, Manifest, App interface (`raise-window`, `environment`), Toolkit API, Limits | `Now: text-editor` lines: a manifest may have `opens="text"`; an app's `raise-window` raises its own window; the core opens a document in the found app that opens text, activating it when it isn't running, sending `open` after its first `environment`, whose `opening` says one waits, and keeping 8 `open`s for a busy or hung app; Ctrl stays the apps' and Super's text keys the fields'; the toolkit gains `TextArea` and the opening calls | text-editor R38 |
| 2026-12-07 | R55, Files window | `Now: text-editor R17` lines: a document row activated by a second click, a click of count 2 or Enter sends `open-document` with its path where R55 said a document does nothing; Files' folder list is the `browse/` library | text-editor R38 |
| 2026-12-08 | Edition layout | `Now: text-editor R31` line: the edition holds Text Editor's bundle, its program, manifest and two icons | rebuild batch 7 entry 7.11: R38 |
| 2026-12-08 | Reference cases | `Now: text-editor R40` line: `desktop scale 2` draws three tiles, and `desktop-boxes.txt` names `tile-text-editor` | rebuild batch 8 entry 8.5: R38, R40 |
| 2026-12-08 | Smoke test | `Now: text-editor R41` line: `notes.txt` written before boot 2's rows, Text Editor's five rows after `app about`, and the dock's third tile in every reference | rebuild batch 8 entry 8.6: R38, R41 |
| 2026-12-09 | R5, R36, R62, Manifest | `Now: system-settings` lines: a manifest may have `rights="theme"`, the card is gone and the bar and the dock stand over `desktop.background`, and `make run` shows System Settings' tile | system-settings R27. |
| 2026-12-12 | Edition layout | A `Now: system-settings R21` line: the edition holds System Settings' bundle, its tile the dock's second | system-settings R21, R27 (build batch 5). |
| 2026-12-13 | R60 | Each gains `Now: mutation-scope R36.` (every bats test, and the checks that ran them, were removed) | mutation-scope R40 |
| 2026-12-13 | Reference cases, Smoke test | `Now: system-settings` lines: `desktop scale 2` has four tiles, System Settings' second, and the smoke test starts, drags and quits System Settings | system-settings R29, R30, R27 (build batch 6). |
| 2026-12-13 | Scope, R31, R52, R63, R64 | Paths moved by source-layout. Renamed by source-layout. | source-layout R14, R36. |
| 2026-12-14 | Toolkit API | `Now: files-app` line: `Focus`, `SetFirstFocus`, `OnFocusChanged`, `HasFocus`, `ScrollTo`, `ClearFocus` | files-app R37 to R44 |
| 2026-12-14 | Edition layout | `Now: files-app` line: Files' icons gain text, image, pdf, audio, video, archive and trash | files-app R8, R25 |
| 2026-12-14 | R56 | `Now: files-app` line: `The Trash is empty` and `No items match` in the list's place | files-app R8, R30 |
| 2026-12-14 | R53, R54, R55, Messages | `Now: files-app` lines: Files' four menus, hidden entries by window, a click of count 2 or Open opening a folder with Enter and a second click renaming, and the `files: turn <n> ms` line | files-app R24, R32, R45, Q2 |
| 2026-12-15 | Files window, R53 | `Now: files-app` line: the window's size, sidebar, toolbar, header, Modified column, kinds, status bar and hidden entries, and R29's remembered windows at the start | files-app R2, R29 (rebuild round 1: spec-reviewer 9, project-docs-reviewer 2). |
| 2026-12-14 | R5, Manifest | `Now: spreadsheet R31` lines: `opens` is a list of one or more of `text` and `csv`, none twice | spreadsheet R31, R44 (build batch 1). |
| 2026-12-15 | Edition layout | `Now: spreadsheet R43` line: the edition also holds `applications/spreadsheet.app/`, its tile the dock's second, before System Settings | spreadsheet R43, R44 (build batch 5). |
| 2026-12-15 | Reference cases, Smoke test | `Now: spreadsheet` lines: `desktop scale 2` has five tiles, Spreadsheet's second, every reference showing the dock is retaken, and the smoke test writes `sums.csv` and gains Spreadsheet's five rows | spreadsheet R43, R46, R47, R44 (build batch 6). |
| 2026-12-16 | R5, Manifest | `Now: toolkit-parts R31` rows: the About values `version`, `build`, `developer`, `summary`, `copyright`, `license`, `credits`, `website`, `support` and `issues`, and the desktop's `open-about` reaches a running app as `about` (R32) | toolkit-parts R31, R32 (build batch 2). |
| 2026-12-16 | Menus | `Now: toolkit-parts R24, R27` line: a `menu` window is built by the worker from its items, at most 480 units wide with an ellipsis, and reports picks and Escape | toolkit-parts R24, R27 (build batch 3). |
| 2026-12-17 | Toolkit API | `Now: toolkit-parts R4` note: `Button::OnClicked`'s handler is given a `Click` holding the count and the held `Modifiers` | toolkit-parts R4 (build batch 5) |
| 2026-12-17 | Menu bar, Menus, Toolkit API | `Now: toolkit-parts R27, R28` lines: the menus are pop-up menus over `CreateMenuWindow(anchor, menu)`, the bar's bottom line a `Separator`, and `CreateMenuWindow(anchor)` goes | toolkit-parts R27, R28 (build batch 7, entry 7.1) |
| 2026-12-17 | R45, Dock | `Now: toolkit-parts R29, R30` lines: the dock's tiles are `IconTile`s over `AppIcon`, and the generic `app` icon is the toolkit's | toolkit-parts R29, R30 (build batch 7, entry 7.2) |
| 2026-12-17 | R39, About windows, Reference cases, Toolkit API | `Now: toolkit-parts R32, R34` lines: only About Solibre is the desktop's window, an app's `About <name>` is `Desktop::ShowAbout(app)` and disabled while the app is gone, the `about` case shows About Solibre alone | toolkit-parts R32, R33, R34 (build batch 7, entry 7.3) |
| 2026-12-17 | Edition layout | `Now: toolkit-parts R29` line: the generic app icon's two rasters move from the desktop's `icons/` to the toolkit's bundle | toolkit-parts R29 (build batch 6, entry 6.7) |
| 2026-12-18 | Reference cases, Smoke test | `Now: toolkit-parts` lines for the retaken demo references, the four new boot 2 rows and `about` | builder (batch 9): toolkit-parts R2 |
| 2026-12-18 | R24, R73, R25, R28, R33, R35, R37, App interface, Limits | `Now: toolkit-parts` lines: the System menu is a `PopUpMenu`, the click count arrives in a `Click`, and the earlier lines of this round | toolkit-parts R2 (rebuild-1 and rebuild-2 project-docs-reviewer) |
| 2026-12-20 | Messages | A `Now: config R10, R11` row for Files' two config lines | config R10, R11 (rebuild-1 project-docs-reviewer 2) |
| 2026-12-22 | Icon files, Edition layout | `Now: file-libraries R12, R30` lines: the kind icons are the default icon theme's, reached as stock icons, and Files' bundle holds its own icon alone | file-libraries R12, R30, build batch 4. |
| 2026-12-22 | R22, R45 | Files' `browse/` folder is gone; the Save and Open windows and the app-reach list name the file-chooser library (file-libraries R8, R9). | file-libraries R8, R9, build batch 4. |
| 2026-12-23 | Menus | A `Now: toolkit-showcase R25` line: an app pop-up with a checked item has a 16-unit check column | toolkit-showcase R25 (build batch 2, entry 2.7) |
| 2026-12-25 | Scope, Menus | A `Now: toolkit-polish R46, R48, R49` line: menu bar menus may have checked items, and every item of a menu holding a checkable item keeps the check gutter; checked items leave the out-of-scope list | toolkit-polish R41 (build batch 4, entry 4.1) |
| 2026-12-24 | Smoke test | A `Now: toolkit-showcase R44` line already in the spec without a row: every reference showing the demo's window shows the sidebar | docs-reviewer rebuild-1, toolkit-showcase R44 |
| 2026-12-24 | About windows | A `Now: adoption R9` line: the About window's column is the toolkit's card layout, centered both ways, with the card's padding | adoption R9, build batch 1, entry 6. |
| 2026-12-29 | Summary | A `Now: file-tracking` line: submenus, any number of items in batches, scrolling menus (the task row is in gui.md, not this spec) | file-tracking entry 26 (evidence fix) |
| 2026-12-29 | Out of scope, R22, R26, R27, Menus, App interface, Limits | `Now: file-tracking R29, R36, R42, R43` lines: submenus one level deep, menu lists in batches with no 32-item limit, scrolling menus, three menu windows | file-tracking entry 33 |
| 2026-12-31 | Smoke test | A `Now: canvas-slider R35` line: boot 2 gains `demo slider` and `demo pointer area` | canvas-slider R33, rebuild-4 project-docs-reviewer 2 |
| 2026-12-31 | Out of scope, R54, Files window | `Now: files-whole-filesystem R1, R4, R5` lines: Files reaches the whole filesystem, with a `Computer` place above Home and a path bar starting at `Computer` outside the home folder | files-whole-filesystem R17 (build batch 6, entry 6.2) |
| 2027-01-01 | R73, Messages | `Now: controls-state-in-app-part-1 R6` lines: a flip control's `clicked` counts 1 | controls-state-in-app-part-1 R23 |
