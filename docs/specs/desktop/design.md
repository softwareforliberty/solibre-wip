# Design: desktop

## Kind of software

Kinds and conventions as in toolkit-demo's design (stamps, digests, flags
files, `<bundle>-<layer>` test kinds, `check-lines.sh` rules, Mull, fuzz,
the edge lint), which this design extends:

- **OS components** (the OS components guide): the display core, the
  scene worker and the process helper stay pure cores with thin edges and
  one single-threaded loop each; init stays C, a pure core under its steps.
- **A system library** (the Libraries guide): the toolkit's additions,
  behind its public headers and export list.
- **The desktop and Files,** under the Desktop applications guide at the
  scale of a small application: each a pure state core with its ports,
  views that wire widgets to it, and a thin `sys/` edge that only
  `main.cc` names.
- **Build tooling and tests:** `tools/icongen/` (a small tool), the
  Makefile, the dev image, the gates and the smoke test.

`<D>` is `src/services/org.solibre.display`; `<C>`, `<W>`, `<PH>` and `<T>` are its
`display-core/`, `display-worker/`, `process-helper/` and `test-client/`;
`<K>` is `src/libraries/org.solibre.toolkit`; `<A>` is `src/applications/org.solibre.demo`;
`<DT>` is `src/services/org.solibre.desktop`; `<F>` is `src/applications/org.solibre.files`;
`<I>` is `src/commands/org.solibre.init`.

## Approach

**Identity.** At its start the core's edge lists the two applications
folders and reads each manifest; a pure `FindApps` turns that listing into
the found apps and R6's lines. The core starts an app only through
`start-bundle`, handing the helper one end of a socket pair it made and
keeping the other as that found app's connection
([0001](../../adr/0001-app-connections-made-by-the-core.md)); the desktop
is started alike through `start-desktop`. Every app connection is then a
found app's, the desktop's, or unidentified (R8).

**The app model.** A new pure `AppModel` in the core owns, for each found
app, its run state, pid, menus and Settings flag, and the focused app.
Every other fact keeps its one owner, which is read and passed in when
`AppModel` decides: `AppTable`'s kind says which found app a connection
is, `WindowStack` holds the windows and so their counts, and
`WorkerState` the not-responding flag. The app lifecycle's flows live in
a core component of their own, `AppSessions`, over narrow ports
(Components), so `DisplayModel` only routes events to it and does no app
rule. `AppSessions` hands `AppModel` every event that bears on its state
and does what it answers (start, raise, `reopen`, `quit`, force quit).
Keyboard focus has one direction: `WindowStack`, the router and
`DisplayModel` move it, as scene-workers does, and `DisplayModel` tells
`AppSessions` the focused window once, at the end of each event that
changed it, never from inside a `SessionOutput` action; no
`SessionOutput` action calls back into `AppSessions`. One pure function,
`FocusRules`, says which window gets focus when the focused window goes
(R72), the focused app stops (R16) or a menu closes (R26's return), and
what a focused window makes the focused app (R15): a window of the
desktop's connection, whatever its kind, leaves the focused app as it
was, and one of a stopped app's connection (below) makes it none. When a found app's process ends, its connection, if its windows
keep it, takes the `AppTable` kind `stopped-app`, no longer that app's
(R14), so a relaunch's connection is the app's only one. A `DesktopFeed` compares an
`AppsView`, built from `AppModel` and those owners, with what the
desktop's worker has taken, and proposes the messages that differ, so
"each as it changes" (R34) and "a new desktop is sent the current…" (R33)
are one rule. A message counts as taken only when
`SessionOutput::SendToDesktop`, over `CoreOutput::Send`, returns true:
`AppSessions` stops at the first refusal and asks the feed
again 16 ms later, as the `resize` retry does, and the focused set
(`focused-app`, its `focused-menu`s, `focused-menus-end`) counts only once
all of it is taken, else goes again whole. A `focused-app` starts a new set
wherever one is received, so a part of a set never stands.

**Menus.** The toolkit keeps an app's menus in a `MenuModel` and sends
`set-menu`, `remove-menu` and `set-app` in each turn's transaction. The
worker applies each, as it comes, to a working copy of the app's
`AppMenus`, checking only `set-menu`'s index (at most the copy's count,
as the spec's App interface says, so the copy never holds more than 8
menus), and at `commit` checks the copy as a whole by the Limits
predicate, so a transaction is never refused for the order in which it
breaks and then meets a Limits rule (counts, display text, unique ids
and shortcuts); a breach drops the copy. It then sends the core the
whole set
(`menus-begin`, a `menu` for each, then `menus-end` with their count); a
set the core's channel refuses part of goes again whole 16 ms later, and
the core drops any part it holds at each `menus-begin`, as a `focused-app`
does for the focused set. The core checks it and keeps
it in `AppModel`; `DesktopFeed` sends the focused app's to the desktop's worker,
which hands it to the desktop. Every rule of [Limits](spec.md#limits)
about menus is one predicate in `<D>/scene/menus`, which the toolkit
refuses with (R49), the worker ends its app with and the core kills a
worker with. A pick goes back the same way: the desktop's `pick`, the core
(which checks it, R34), `picked` to the app's worker, which keeps it until
the app reads (R28).

**Desktop windows.** The worker's `window` carries the kind and place;
`WindowStack` keeps the normal windows, the bar and dock, and open menus as
three layers; the router gives presses on a desktop window to its worker
and changes no focus, and a shown `menu` window takes keyboard focus while
`WindowStack` keeps the window focus returns to. While a menu is shown,
`WindowStack::Focus` makes its target the return window instead, and
`DisplayModel` follows it with `dismiss` (R26). A `menu` window shown in
the same worker sync that removes the shown one (the desktop switching
menus) takes over its return window, focus going straight to it, so the
app under the menu sees no focus in between. The two arrive as separate
messages, so `DisplayModel` keeps what the removal reported (its
`MenuClosed`) past the removal's event, and hands it to `PlaceDesktop` as
`takes_over` for a `menu` window of the same worker, until the end of the
core's handling of the batch of messages it read from that worker in one
wakeup (`WorkerEvents::OnBatchEnd`, which the edge gives after each
channel's batch) or until the next event, whichever comes first: any
call into the model but a message of that worker is the next event. Then
focus returns as R26 says, so it is never left on no window. A menu window is placed below a
title of the bar and sized to its content by the desktop's own worker, which
lays both out, once, at the commit that makes it (Unattended decisions).

**Shortcuts.** The core tracks Super, Shift, Ctrl and Alt from the keysyms
of the presses and releases it reads (the spec's Assumptions), and a pure
`Shortcuts` matches each press against the focused app's before routing
(R29). It matches the key, not the event's keysym, which has Shift
applied: `Keymap` gives each press its keycode's keysyms at levels 1 and
2 of the active group, and the first that is a shortcut key (`A` to `Z`,
letters folded, `0` to `9` or `,`) is the key; when none is, the same
from the keymap's first group that has one. Shift is compared apart
(the spec's Definitions). So
Super+Shift+1 is `1` with Shift on a US layout, Super+1 is `1` on
AZERTY, whose level 1 there is `ampersand`, and Super+Q is `Q` and
Super+, is `,` with `us,ru` switched to `ru`.

**Icons.** SVG to PNG by `rsvg-convert`, PNG to PAM by `tools.icongen`, on
the host ([0002](../../adr/0002-icons-are-build-time-pam-rasters.md)). The
toolkit's `Image::SetIcon` reads both rasters at the call and shows the one for the
current scale, so R42's choice and the PAM reader are each in one place.

Unattended decisions, each with what wasn't chosen:

- **`AppModel` beside `DisplayModel`.** Not chosen: the app rules inside
  `DisplayModel`, already 926 lines of window and worker rules.
- **The whole menu set at each change** on the worker interface, replaced
  at `menus-end`. Not chosen: per-menu deltas, which leave the core holding
  partial sets to check.
- **A menu window anchored to a bar title and sized to its content** by the
  desktop's worker, as the spec's App interface and [Menus](spec.md#menus)
  say: the worker places it at the anchor's left and the bar's bottom and
  sizes it to its root's content (at least `min-width` 160), and the core
  keeps it on screen. The fit is Menus' widest item plus 32 (24 of item
  padding, 8 of root padding; borders take no layout space), so with the
  16-unit gap the widest title and shortcut plus 48. The other options are
  in the spec's Assumptions.
- **`Image::SetIcon(folder, name, size)`, `Window::OnKey` and
  `Window::OnFocused`** ([Toolkit API](spec.md#toolkit-api)), which Files'
  keys and Close Window (R53, R55) and the desktop's Escape (R26) need.
  Not chosen, besides the spec's Assumptions: the core taking Escape
  (changes `dismiss`).
- **Kept app messages:** one pure policy, `KeptMessages` in
  `<D>/scene/kept_messages.h`, over a plain message kind and item id:
  one each of `quit`, `reopen` and `settings` and up to 32 `picked` in
  order, a 33rd `picked` dropped. The worker's `AppOutbox` keeps an app's
  by it while the app's connection is full, and for the desktop also the
  newest `found-app` and `app-state` per app, the newest focused set, sent
  whole, and one `dismiss`. `AppSessions` keeps a found app's by it while
  its worker has no channel (between a worker's end and its
  replacement's start reply), sending them on the new channel, since
  `CoreOutput::Send` gives false with no channel. Not chosen: scene-workers
  R6's drop, which loses what R28 says waits; an unbounded queue; a copy
  of the rule in each.
- **A found app's connection and worker end** once the app has stopped
  running and its last window has gone, as R41 does for unidentified ones,
  so a relaunch makes a new connection. Not chosen: keeping them, which
  leaves one dead connection per relaunch among R7's 16.
- **One `CrashCount`** (four ends within 60 seconds of the first of three)
  for R33's desktop and scene-workers R47's workers, moved out of
  `AppTable`. Not chosen: a copy of the rule.
- **The built-in user's name is the Makefile's `BUILT_IN_USER`**, passed as
  `-DSOLIBRE_BUILT_IN_USER="user"` to init and Files. Not chosen: a node in
  `identities.kdl` (changes process-identities' format); a copy in each.
- **`environment`'s parts:** `start` gains `desktop`, a new `screen`
  message gives the screen's size in units after `start` and at a change,
  and the scale is `theme`'s; the worker sends `environment` from the
  three. Not chosen: one core message per app, duplicating `theme`'s scale.
- **Desktop windows' sizes:** `create-window`'s and `window`'s width and
  height go down to 0 (a `menu` fitted) and 1, the 64-unit floor applying
  to `normal` windows only through `scene/rules`' `CheckWindowSize`.
- **The dock window is made once,** when every found app has come, as
  `found-app`'s `count` tells, since apps can't resize their windows. Not
  chosen: making it again at each `found-app`; a resize call apps don't
  otherwise need.
- **The helper opens `start-bundle`'s file per request** with one
  `openat2` of `<root>/<folder>/<entry>` from its working directory, with
  `RESOLVE_NO_SYMLINKS`, then `fstat`, which give R10's `ELOOP`, `ENOENT`
  and `EACCES` (`EINVAL` coming first, from the names). Not chosen: root
  descriptors held from the helper's start, which miss an `/applications`
  made later and add state; a root opened per request, then `openat2`
  beneath it, which the budget had no room for.
- **The process helper's budget (Q6)** is met by deleting `start-app`'s
  program and title rules, the demo's path and `dir_names` (the process
  names read through `std::filesystem`, only by its `std::error_code`
  overloads, a `directory_iterator` advanced with `increment(ec)`, each
  error turned into `std::expected`, so nothing throws under
  `-fno-exceptions`; `scripts/check-helper-imports.sh` allows libc++'s
  symbols and forbids only streams, which supersedes the reason
  scene-workers' Assumptions give against it, Documents), by a start gate that is a
  `socketpair` written with `MSG_NOSIGNAL`, and by tables: `Program`
  indexes one array of `{image, ids, name}`, the claim and the sweep loop
  over its identities, and `start-test-client`'s title is non-empty by the
  schema's `min=1`. The spike's helper held 1,998 to 2,000 lines with
  every R10 and R11 error path handled (`EINVAL`, `ELOOP`, `EACCES`,
  `ENOENT`, `EBUSY`); what the rebuild adds is tests, which aren't
  counted. Never by raising the limit or moving helper code into an
  uncounted folder.
- **icongen reuses `tools.imagecmp.png`**, which gains colour type 6 and
  RGBA output beside its RGB `decode`. Not chosen: a second PNG decoder.

## Components

### Documents

- **Job:** R1 (commit `049c76c`), R2 at the end, R63, R64, R65, R67.
- **Interface:** gui.md, R2's Isolation edit adding the `desktop`
  identity also to the process helper's bullet ("starts scene workers as
  `display-worker` and apps as `app` … signals and kills those") and to
  Leftovers in M1 ("every `display-worker` and `app` process", "all three
  identities'"); the README; `<DT>/docs/`, `<F>/docs/` and the toolkit's,
  demo's and display bundle's pages; `docs/README.md`, which also gains a
  section linking `docs/adr/`; each earlier spec's `Now: desktop R<n>`
  lines and change log rows (R67), in the commit of the part each
  describes. Besides R67's list, the design adds: scene-workers' `start`
  and `window` rows, R6 (`Now: desktop R28, R34`: the worker keeps the
  messages of Approach's kept app messages) and R18 (`Now: desktop R7`:
  also each connection the core makes for a start); toolkit-demo's
  `Window` and `Image` rows and its Limits row of pending messages a
  worker keeps (`Now: desktop R28, R34`); and seat-helper-split R12
  (`Now: desktop R10, R11`: an app or the desktop the helper starts is
  held the same way); and scene-workers' Assumptions line "User decision,
  the helper's lines again" (`Now: desktop R10, R11`: the imports check
  now allows libc++'s `std::filesystem`, which the helper uses through its
  `std::error_code` overloads; streams stay forbidden).

### Schemas: `<D>/protocol/`

- **Job:** R10 to R12's, R22's, R34's, R41's and R42's wire.
- **Interface:** `app.kdl` version 3 as the spec's App interface, with
  `create-window`'s sizes from 0;
  `set-button`'s `hover-events` and `region`'s `count` (R73) among them;
  `processes.kdl` version 3 as its Process interface, `max-size` 1024 for
  `start-bundle`'s two 255-byte strings; `worker.kdl` version 3:

  | Message | From | Fields |
  | --- | --- | --- |
  | `start` | core | gains `desktop` and `bundle` (for `environment`) |
  | `screen` | core | `width`, `height` (units) |
  | `pointer` | core | gains `time` (`u64`, microseconds: the input event's own, R73) |
  | `window` | worker | gains `kind`, `x`, `y`; sizes from 1 |
  | `window-title` | worker | `window`, `title`: an app's `set-title` at its commit |
  | `menus-begin` | worker | none; starts a set, the core dropping any part it holds |
  | `menu` | worker | `set-menu`'s fields; only after a `menus-begin` and before its `menus-end` (else a protocol error) |
  | `menus-end` | worker | `settings`; `count`, the menus since its `menus-begin`; only after a `menus-begin` (else, or with another count, a protocol error) |
  | `quit`, `reopen`, `settings`, `picked` | core | as the app's |
  | `found-app` … `dismiss` | core | the desktop's messages to it, as the app interface's |
  | `activate`, `quit-app`, `open-settings`, `pick` | worker | from the desktop, as the app interface's |
  | `raise-window` | worker | from the desktop, as the app interface's, with the core's window key |

  A shortcut is a string of at most 16 bytes. Protogen needs no change;
  its layout check confirms `max-size` holds the largest `menu`.

### Scene rules: `<D>/scene/`

- **Job:** R22's and R49's limits, R29's shortcut syntax, the window kinds'
  sizes.
- **Interface:** `menus.h`, pure, over its own plain types (as `rules.h`
  is): `ParseShortcut(text) -> std::expected<Shortcut, Rule>` (`Shortcut
  {key, shift}`); `AppMenus`, an app's further menus and Settings flag,
  with one `Set(index, MenuSpec) -> bool` (false, changing nothing, for
  an index past the count), `RemoveFrom(index)` and `SetSettings`, which
  check no Limits rule, and `CheckMenus(const AppMenus &) ->
  std::expected<void, Rule>`, the one predicate of
  [Limits](spec.md#limits) (counts, display text, lengths, unique ids and
  shortcuts, no `Super+Q` or `Super+W`) over a whole set, written there
  alone and never through `Set`, which the toolkit runs on the state a
  call would make, the worker at `commit` and the core at `menus-end`;
  `IsDisplayText(text)`; `Find(item)` and `Match(Shortcut)`. `rules.h`
  gains `CheckWindowSize(kind, width, height, minimum)`; `limits.h` the new
  constants. `kept_messages.h`, pure: `KeptMessages`, the policy of
  Approach's kept app messages, `Keep(kind, item)`, `Take()` in order and
  `Empty()`.
- **Entry points:** `menus.h`, `rules.h`, `limits.h`, `values.h`,
  `kept_messages.h`.

### Drawing and render: `<D>/drawing/`, `<D>/render/`

- **Job:** R41, R59.
- **Interface:** `PixelView` gains `premultiplied`; `DrawImage` of a
  premultiplied view blends each pixel source-over, opaque ones copied as
  now. `theme`'s required roles gain [Theme additions](spec.md#theme-additions).

### Scene worker core: `<W>/core/`

- **Job:** R22, R28, R34's and R35's worker side, R41, R42.
- **Depends on:** as now.
- **Interface:**
  - `scene_tree`: version 3's `create-window` (kinds only on the desktop's
    connection, else a protocol error; the App interface's anchor rules;
    `CheckWindowSize`),
    `set-surface`'s `alpha` and `set-title`; `set-menu`, `remove-menu` and
    `set-app` each applied as it comes to the transaction's working copy
    of the current `AppMenus` (`Set`'s false, an index past the copy's
    count, a protocol error), then at `commit` checked as a whole by
    `CheckMenus`, a breach a protocol error and the copy dropped; nothing
    else is staged, so an app that never commits holds at most 8 menus
    of 32 items; a button node's `hover-events` flag, from `set-button`,
    which `Button::OnHovered` sets.
  - `app_role` (new): `AppRole`, from `start`'s `desktop`: whether the
    app's desktop messages are allowed (else a protocol error, R34), and
    the relay of the core's desktop messages to the app and the app's to
    the core.
  - `worker` (`FitAndPlace`): a fitted window takes its root's content
    size, laid out once as it is shown; an anchored one is placed once from
    its anchor's box in the bar's layout at that commit, and never again.
    `scene_tree` holds the window kinds' rules (desktop windows only from the
    desktop's connection, at most one `bar` and one `dock` and two `menu`
    windows, each anchor error) and keeps the window's kind, place and
    anchor.
  - `window_scene`: `TakeHovered`, after each pointer event and each
    commit, compares the hovered button with `hover-events` against the
    one it last told the app, and gives the `hovered` messages that differ
    (a leave, then an enter), which the worker sends as input events under
    scene-workers R6, as `clicked` is, not through the kept messages.
  - `app_outbox`: the kept messages of Approach.
  - `interaction` (R73): counts each click from the input time of its press,
    one more than the last click when it was on the same node at most 500 ms
    before, up to 255; a click made by a key is 1 and forgets the last click;
    `clicked` carries the count, and `pressed` and `released` carry 0.
  - `app_role` and `app_outbox` start a new focused set at each
    `focused-app`.
  - `worker`: sends `menus-begin`, the `menu`s and `menus-end` after a
    commit that changed the menus, and again after a new core channel's handshake; `ToCore` returns
    whether the channel took a message (false only when full, as `ToApp`
    does); it stops a set at its first refused message, as `DisplayModel`
    stops the feed, and sends it again whole 16 ms later; sends
    `environment` after `join` and when `screen` or `theme`'s scale
    changes; hands `quit`, `reopen`, `settings` and `picked` to the outbox;
    sends `window-title` after a commit with a `set-title`.

### Display core: `<C>/core/`

- **Job:** R5 to R9, R13 to R21, R26, R29, R30, R32 to R35, R39's raise,
  R40, R42's `screen`, R54's title, R72; its rows of Messages.
- **Depends on:** as now, and `scene/menus.h` and `scene/kept_messages.h`.
- **Interface:**
  - `manifest` (new): `ParseManifest(text) -> std::expected<Manifest,
    std::string>` by [Manifest](spec.md#manifest), its problems verbatim.
  - `found_apps` (new): `BundleEntry {root, name, is folder, manifest text
    or errno}`; `FindApps(entries) -> {FoundApps, lines}` applies R6
    (each root's entries sorted in byte order, precedence, duplicates, the
    16 by dock order); `FoundApps` is the dock
    order, each `FoundApp {id, name, entry, icon, root, folder, path}`
    (`root` is the core's own `BundleRoot`, `edition` or `machine`), and
    `IndexOf(id)`.
  - `crash_count` (new): `CrashCount::Record(now) -> bool` (moved out of
    `AppTable`).
  - `app_model` (new): `AppModel(FoundApps)`. `Activate(index, windows)
    -> Start | Raise | Reopen | Nothing` (R17, R13's limit given by the
    caller); `StartSent`, `Started(pid)`, `StartFailed`, `Ended(pid)`;
    `WindowShown(index)`, whose first ends `starting`; `Focused(index or
    none)` (R15, R16, R72); `Menus(index, AppMenus)`; `Quit(index,
    responsive) -> SendQuit | ForceQuit | Nothing` (R19, `responsive`
    false when the app's connection has ended or `WorkerState` marks it
    not responding); `Snapshot(windows, not_responding) -> AppsView` for
    the feed and the record, the two per found app given by `AppSessions`
    from `WindowView`. It keeps no connection, window or not-responding
    flag.
  - `desktop_feed` (new): `DesktopFeed::Changes(AppsView) -> proposals`,
    in order, the focused set whole; `Taken(message)` for each one `Send`
    took; `Reset()` for a new desktop or a new desktop worker.
  - `desktop_restarts` (new): R33's 1-second restart over `CrashCount`.
  - `focus_rules` (new, pure): `NextFocus(FocusInput) -> FocusAnswer
    {window: a key | none | unchanged, focused app: an index | none |
    unchanged}`, `FocusInput` (every field set) holding the stack
    entries of `WindowView`'s snapshot, the focused app and one event: a
    window focused (the app only, R15), the focused window gone (R72),
    the focused app stopped (R16), or a menu closed (R26's return),
    carrying the return window its removal reported, which it focuses if
    still in the stack, else R72's answer. It
    takes no run states: a window whose connection kind is a found app's
    index is that app's current run's (R14), any other's has no app. A
    window of the desktop's connection leaves the focused app unchanged; a
    stopped app's or an unidentified one's makes it none; focus moved to
    no window leaves it unchanged (R15's press over no window, R16, R17's
    reopen). `DisplayModel`
    alone (never `WindowStack`) asks it for the gone and menu-closed
    events, once at the event's end, before `OnFocused`, never inside a
    `SessionOutput` action, from `WindowView`'s snapshot and
    `AppSessions::FocusedApp()`: for a menu closed during the event, with
    the return window `WindowStack` reported for it, which `DisplayModel`
    keeps until then and drops when a later `WindowStack::Focus` in the
    same event focuses another window (such as a normal window shown, R15),
    and
    for the focused window gone during it unless a later change in the
    same event (R16's or R17's) focused another.
    `AppSessions` asks it for the other two, for R16 from a snapshot taken
    after `AppStopped`.
  - `app_sessions` (new): `AppSessions` runs the app lifecycle: activation,
    starts and their replies, ends (a found app's connection becoming a
    stopped app's), quit and force quit, the desktop's start, end and
    restart, the feed and its 16 ms retry, the messages kept for a worker
    with no channel (`scene/kept_messages.h`), R29's taken actions (a
    taken press with a menu shown sending `dismiss` first) and the apps
    record. Its calls, with plain arguments, each that names an app
    giving R34's range problem for one past the found apps:
    `StartDesktop(now)`, `Activate(app, now)`, `Quit(app)`,
    `OpenSettings(app)`, `Pick(app, item)`, `OnBundleReply(app, pid or
    errno, now)`, `OnDesktopReply(pid or errno, now)`, `OnEnded(pid, now)`,
    `OnDesktopConnectionEnded()`, `OnWindowShown(app)`, `OnMenus(app,
    AppMenus)`, `OnFocused(window or none)`, `OnKey(event, now) -> Taken |
    PassOn`, `Pump(now)` (the feed), `OnTime(now)` and `NextDeadline()`;
    and one const read, `FocusedApp() -> index or none`, which changes
    nothing and calls no action.
    `DisplayModel` visits a desktop worker's request by type and calls
    the one that matches. It works over two ports and takes no
    `CoreOutput`:
    - `WindowView`, read-only: one snapshot value of the stack entries in
      order (key, window kind, connection kind: a found app's index,
      `stopped-app`, desktop or unidentified), the focused window, the
      shown menu's return window, and for each found app whether it has a
      connection and its not-responding flag; and `AtAppLimit()`,
      `DesktopHeld()` and `DesktopReady()`. `AppSessions` adds the
      focused app to its `FocusInput` itself, from `AppModel`.
    - `SessionOutput`, exactly these actions: `StartBundle(app, const
      FoundApp &)`; `StartDesktop()`, which also starts the desktop's
      worker; `Signal(pid, signal)`; `SendToApp(app, message) -> bool`;
      `SendToDesktop(message) -> bool`; `RaiseAndFocus(keys)`;
      `FocusWindow(key or none)`; `CloseWindow(key)` (Super+W);
      `EndFoundApp(app)` (a failed start's connection and worker);
      `ForceEnd(app)` (R19: its windows removed at once, its worker
      ended); `AppStopped(app)` (its connection `stopped-app` while
      windows remain, which the last one's closing ends with its worker,
      else ended now, R14); `EndDesktopConnection()` (R33);
      `Print(line)`; `WriteAppsRecord(text)`.
    No `SessionOutput` action calls back into `AppSessions`;
    `DisplayModel` calls `OnFocused` once at the end of each event that
    changed keyboard focus. Time reaches it as it reaches `DisplayModel`'s
    `resize` retry: each call that can start or end a wait takes `Millis
    now` (those above that list it), `OnTime(now)` runs what is due, and
    `NextDeadline()` gives when that is, for the feed's 16 ms retry and
    the desktop's 1-second restart; `DisplayModel` passes both through,
    and `AppSessions` keeps no copy of the time.
  - `shortcuts` (new): `Shortcuts::OnKey(event, focused menus, focused app
    or none, focused window or none) -> Taken action | PassOn`, keeping the
    modifiers and the keycodes it took (their repeats and releases taken
    too), matching the key from the event's level-1 and level-2 keysyms
    (Approach). A taken press ends the core's current key repeat.
  - `apps_record` (new): R21's text from the `AppsView`.
  - `apps`: `AppTable` entries gain `kind` (found app with its index,
    `stopped-app`, desktop, unidentified), the one record of which found app a
    connection is; `FoundApp(index)` gives only the current run's; the
    desktop's is outside the 16, and an unidentified connection is taken
    only while fewer than 8 are held (R8).
  - `windows`: `Window` gains `kind`; `WindowStack` keeps the three layers
    in `windows_` order, places desktop windows at their place kept on
    screen, `RaiseAll(keys)`, `SetTitle(key, title) -> bool` (false for a
    window that isn't there; `DisplayModel` damages the title bar and
    marks the record), holds no frame top above 28 units (R40) and
    applies [Placement](spec.md#placement)'s dock rule over the screen's
    bottom 68 units, with or without a dock window. It owns the shown
    menu's return window: `Focus(key)` while a menu is shown makes `key`
    the return window and reports the old one, for `DisplayModel`'s
    `dismiss`; the return window is cleared whenever the menu window goes,
    focused or not, and the removal that clears the last menu window
    reports it (`MenuClosed`), for R26's return at the event's end; but a
    `menu` window shown in the sync that removes the shown one takes it
    over (shown first, or given the reported one, `PlaceDesktop`'s
    `takes_over`) and focus, with no focus given back between.
  - `router`: a press on a desktop window goes to its worker with no raise
    or focus, and has no frame parts; while a `menu` is shown a press over
    no desktop window, or over the `dock`, gives `Dismissed` and is
    swallowed with its release (a press on the bar goes to the desktop,
    whose bar view tells a title from the rest).
  - `startup`: `StartupEntry` is `Desktop | TestClient{title} | App{id}`.
  - `process_queue`: `StartsBundle{index}`, `StartsDesktop`; requests
    `StartBundleRequest` (with the helper's end of the pair, kept until the
    reply) and `StartDesktopRequest`.
  - `workers`: `WorkerState::Check` gains the new rows: desktop kinds and
    the desktop's messages (`raise-window` included, naming a normal window
    of the desktop's connection) only from the desktop's worker, Limits' window
    counts, each menu set from its `menus-begin` through `AppMenus`, a
    pending part dropped at the next `menus-begin`.
  - `display_model`: routes events to `AppSessions`, `WindowStack` and the
    router, and implements `AppSessions`' ports over them; sends every
    worker `screen` after `start` and at a change of the screen's size
    (R42). It holds no app rule. `CoreOutput` gains `StartBundle(AppId,
    const FoundApp &)`, `StartDesktop(AppId)` and `WriteAppsRecord(text)`;
    `StartApp` goes to `StartTestClient`; `Send` gives false while the
    worker has no channel. R18's rule replaces `EndIfEmpty`'s for found
    apps and the desktop; a `stopped-app` connection ends with its last
    window, as an unidentified one does. A removal of the focused window or
    of the last menu is answered at the end of the outermost call (a menu's
    after its worker's batch, above), once, and `OnFocused` follows, once,
    if keyboard focus changed. `Snapshot()` and `FocusCalls()` (how many
    times `OnFocused` was called and `NextFocus` asked, counting for the
    tests) are public, read-only; `AppSessions` and `FocusRules` are
    inside `DisplayModel`, with no seam to fake.
- **Entry points:** each header in `<C>/core/`, which `<C>/sys/`,
  `display.cc` and the tests include by `core/<name>.h`.
- **Interface (R73):** `input_events`' `PointerMotion`, `PointerAbsolute` and
  `PointerButton` carry `time_us`, the input event's own time, and
  `InputTime` reads it; `InputRouter::Route` stamps it as `time` on each
  `pointer` message it emits.

### Display core edges: `<C>/sys/`, `display.cc`

- **Job:** R6's reads, R7's pairs, R21's file, R33's kill, R73's input time.
- **Interface:** `devices/input` reads libinput's `time_usec` of each pointer
  event into `time_us` (R73). `app_folders` (new): `ListBundles(root) ->
  std::vector<BundleEntry>`, entries as read, each manifest opened with
  `O_NOFOLLOW | O_NONBLOCK`, `fstat` refusing anything but a regular file
  (`not a regular file`), and read up to 4 KiB + 1. `worker_channels`: `Send` gives false for a worker with no channel,
  and the edge calls `WorkerEvents::OnBatchEnd` after each channel's
  batch of messages; `StartBundle` and
  `StartDesktop` make the pair (`SOCK_SEQPACKET | SOCK_CLOEXEC`), `Adopt`
  the core's end and queue the request; `WriteAppsRecord`.
  `process_client`: the three new requests and `claim`'s `desktop`.
  `display.cc`: finds the apps before the startup file is read.

### Process helper: `<PH>/`

- **Job:** R10 to R12, R11's sweep and claim; Q6.
- **Interface:** `Program` is `kWorker`, `kTestClient`, `kApp`, `kDesktop`.
  `Processes::Handle(StartBundle)` checks `folder` and `entry` (R10's
  `EINVAL`), then `ops.OpenEntry(root, folder, entry)`, then starts it as
  `app` with the descriptor as fd 3; `Handle(StartDesktop)` gives `EBUSY`
  while one runs. Both starts are held until the helper has sent `ok`, as
  seat-helper-split R12 holds a worker's. `ProcessOps` gains `OpenEntry`; `Start` takes the image
  to run (the program's own, or the entry). `ProcessTable` holds one array
  of `{image, ids, name}` by `Program`; `Claim` and the sweep loop over its
  identities. Limits: 17 workers, 16 apps, 1 desktop. `main.cc` opens the
  worker, the test client and the desktop (optional, as the demo was).
- **Entry points:** `main.cc`; tests use `core/*.h` and `sys/*.h`.

### Test client: `<T>/`

- **Job:** R8, R12.
- **Interface:** speaks version 3; started by `start-test-client`.

### Toolkit: `<K>/`

- **Job:** R7's fd 3, R46 to R51, the Toolkit API's additions.
- **Depends on:** as now; `core/` also on `scene/menus.h`.
- **Interface:**
  - Public (`include/solibre/toolkit/`): `Application` gains `OnQuit`,
    `OnReopen`, `OnSettings`, `AddMenu`, `Scale`, `ScreenSize`,
    `BundleFolder`, `OnEnvironment`; `menu.h` (`Menu`, `MenuItem`, owned by
    the `Application`, as windows are, each `Menu` held by a stable pointer
    so `Menu::Remove` destroys that one alone); `Button::OnClicked`'s form
    with a click count (R73), carried by `NodeEvents::Region(kind, count)`;
    `Button::SetContent`,
    `SetFill`, `SetRadius`, `SetPadding`, `OnHovered`;
    `List::OnRowDropped`, called before every builder widget the list
    destroys other than in `~List`: from `List::Drop`, for each built row
    a `SetRowCount` drops, and in `List::Build` for a widget it can't
    place (the row box's restyle, `Add` or `Adopt` failing);
    `Image::SetPixels(…, Alpha)` and `SetIcon(folder, name, size)`;
    `Window::SetTitle`, `OnKey` and `OnFocused`; `desktop.h`
    (`Desktop(Application &)`, a facade over `detail::DesktopPort`;
    `OnFoundApp`, `OnAppState`, `OnFocusedApp`, `OnDismiss`; `Activate`,
    `QuitApp`, `OpenSettings`, `Pick`, `RaiseWindow`; `CreateWindow(kind,
    Point, Size)` and `CreateMenuWindow(const Widget &anchor)`); `types.h`
    gains `Point`, `Key` and `Environment`; `error.h` the spec's new
    values. `Connect` returns once the first `environment` has come (R51).
    `Application` has no desktop-only member, private or public: its
    private part has one route to its internals, `friend class
    detail::CoreAccess`, which has one named call for each thing `Image`,
    `Menu`, `MenuItem` and `Desktop` reach (`Menus`, `RemoveMenu`, `Sealer`,
    `Files`, `Icons`, `Images`, `Events`, `Requests`), in place of one call
    returning the core; `Desktop` takes its `detail::DesktopPort` from the
    core so reached.
  - `core/`: `menu_model` (the menus, item ids, a dirty flag, `Flush` and
    `Replay`, R49, R50; each call checked by `CheckMenus` on the state it
    would make; `Menu::Remove` flushed as `remove-menu` from its index,
    then a `set-menu` for each later one at its new index); `icons`
    (`DecodePam(bytes) -> std::expected<IconPixels, Error>` by
    [Icon files](spec.md#icon-files), the raster for a scale, and the
    cache of Approach); `events.h`'s `AppEvents` gains `Quit() -> bool`,
    `Reopen`, `Settings`, `Environment` and `Picked`, its `NodeEvents`
    gains `Hovered(node, inside)`, pure virtual like the rest of
    `NodeEvents` (no default body; the fakes implement it), and
    `DesktopEvents` the desktop's four, a focused set's parts gathered
    from its `focused-app` to its `focused-menus-end` into one
    `OnFocusedApp`, and keeping what comes before a handler is set
    (Unattended decisions); `ToolkitCore` joins the menu model's flush and
    the desktop's requests to the turn's messages, and its `Replay` to a
    session's, before `AppendTransactions` splits them into transactions of
    at most 4,096 changes (toolkit-demo R54), never after a `commit` of
    their own; it no longer ends at the
    last window (R46), closes every window and returns 0 after an accepted
    `quit` (R47), and destroys every window, and so every `Image`, before
    the `Application`'s state goes. `ports.h` gains `IconFiles`
    (`Read(path) -> bytes`, at most 40 KiB).
  - `sys/`: `ConnectPlatform` moves a connection on fd 3 (a connected
    `SOCK_SEQPACKET` socket) with `F_DUPFD_CLOEXEC` and closes 3, else
    connects to the app socket with `SOCK_CLOEXEC`, leaving any other fd
    3 open, and calls `prctl(PR_SET_DUMPABLE, 0)` (R7); `FileIcons` opens an icon file with `O_NOFOLLOW | O_NONBLOCK`,
    and `fstat` refuses anything but a regular file.
- **Entry points:** the public headers and `toolkit.h`; `api/testing.h`
  for tests.

### Desktop: `<DT>/`

- **Job:** R23 to R27, R31, R36 to R39, R45's `app` icon.
- **Depends on:** the toolkit's public API; `sys/` on libc and
  `<solibre/paths.h>`.
- **Interface:**
  - `core/` (pure): `DesktopState`: the found apps, their states, the
    focused app and its menus, the open menu, the shown About.
    `OnFoundApp`, `OnAppState`, `OnFocusedApp`, `OnDismiss`, `PressTitle(i)`,
    `HoverTitle(i)`, `Escape()`, `PressItem(menu, row)`, `PressTile(i)`,
    each giving `Effects` (activate, quit, settings, pick, open or close a
    menu, show or raise an About) as the desktop's command layer, and
    `OnScreen(w, h)`, which closes an open menu; `BarModel` (titles,
    the window's place and size), `MenuContent` for the System and app
    menus (R24, R25, `Force Quit` and Settings' state), `DockModel` (tiles,
    R37's backgrounds, the window's place and size, made once every found
    app has come), `AboutContent`, `SystemInfo {edition, release,
    machine}`, and `EditionOf(cmdline)` (the last `solibre.edition=`). The
    files are `core/desktop_state`, `core/menu_content`, `core/dock_model`
    (which holds `BarModel`) and `core/about_content` (which holds
    `SystemInfo` and `EditionOf`).
  - Views: `bar_view`, `menu_view`, `dock_view`, `about_view`, which build
    [Menu bar](spec.md#menu-bar), [Menus](spec.md#menus),
    [Dock](spec.md#dock) and [About windows](spec.md#about-windows) from
    the models and turn presses into `DesktopState` calls; `bar_view`
    gives each title `OnHovered`, calling `HoverTitle`, and lays a plain
    button after the titles, growing to the rest, whose press is
    `PressBar`. `desktop_views` (the spike's `DesktopApp`, renamed since
    the desktop isn't an app) wires `Desktop`'s callbacks to
    `DesktopState` and its effects to the calls and views, taking the
    `SystemInfo` it is given, and routes each `OnEnvironment` to
    `DesktopState::OnScreen`; for a new size it closes the bar and the
    dock, and makes them again in the turn after, when the closed windows
    have gone (a second of a kind is refused until then). It holds each
    window it made so that a pointer never outlives it: the bar, the dock
    and the menu are forgotten when it closes them, and an About through
    its `OnClose`. Its icons come from `BundleFolder()`, never from a path
    of its own.
  - `sys/system_info`: the command line and `uname`.
  - `run_desktop`: `RunDesktop(application, info, say)`, the whole run
    (`Connect`, `Desktop`, `desktop_views` built once right after it from
    `ScreenSize()`, `Run`) and the lines of Messages, so a test checks them
    as the demo's `run_demo`; `main.cc` gives it `ReadSystemInfo()` and
    standard error.
- **Entry points:** `main.cc`; tests use `core/*.h`, `sys/*.h` and the view
  headers.

### Files: `<F>/`

- **Job:** R52 to R56, R45's three icons.
- **Depends on:** as the desktop.
- **Interface:**
  - `core/` (pure): `files_ports.h`'s `FolderSource`, `Read(path) ->
    std::expected<std::vector<Entry>, int>`, with `Entry {name, kind,
    size}`; `Listing` (R54's filter, order, kinds, size text and the
    10,000 cap, display names, a name over 128 bytes cut at a UTF-8
    boundary within 125 and ending in `…`), `Browser` (one window's folder, history,
    selection, R55's clicks with their counts (R73) and keys, never above the
    home folder, reading each folder it shows through `FolderSource`),
    `FilesApp` (its windows with no cap, the window that last had focus,
    Close Window's state); `Browser::Click(row, count)` opens a folder on a
    count of 2 and keeps no time.
  - Views: `files_window` builds [Files window](spec.md#files-window),
    setting the title with `SetTitle` at each folder change, from
    `Listing`'s display name, cut as Files window says; the content under
    the toolbar is one column holding the header row, then the list or
    the message, built in that order for every folder, readable, empty or
    not. It replaces that column whole only when the shown folder
    changes (a click on a folder, Back, Forward, a sidebar place),
    checking what `Remove` gives. A selection change (a click, Up, Down)
    restyles only the old and new selected rows in place, through the
    row buttons it holds from its builder and forgets on
    `List::OnRowDropped`, so the `List` node, its scroll and the row a
    second click lands on all stay. Each list's builder reads only the
    listing it was made for, kept with it in one per-list record that
    also holds the row buttons, which `files_window` replaces together
    with the column, so nothing it holds outlives its list (a `rows-wanted`
    for an old list served after the folder changed gives that old
    listing's rows, never an index into the new one); `files_main` (not
    `main.cc`) wires the File menu, `OnReopen` and the windows, holding
    `FilesApp` for the menu's states, over the `FolderSource` and
    home folder it is given, and icons from `BundleFolder()`.
  - `sys/folders`: `SysFolders`, the `FolderSource` over `O_DIRECTORY |
    O_NOFOLLOW` and `fstatat` with `AT_SYMLINK_NOFOLLOW`, stopping after
    10,001 entries counted before any filter (Files window); the home
    folder from `paths.h` and `SOLIBRE_BUILT_IN_USER`.
  - `run_files`: `RunFiles(application, source, home, say)`, the
    whole run (`Connect`, `files_main`, `Run`) and the lines of Messages, so
    a test checks them as the demo's `run_demo`; `main.cc` gives it
    `SysFolders`, the home folder and standard error.
- **Entry points:** as the desktop's; the `desktop-render` tests also use
  `files_window.h` (Boundary rules).

### Demo: `<A>/`

- **Job:** R57, R58.
- **Interface:** `manifest.kdl` and `icons/demo.svg`; the window titled
  `Toolkit Demo`; `RunDemo` (not `main.cc`, which only passes the real
  sleep and standard error) sets `OnReopen` to make `DemoWindow` again in
  its initial state.

### Init: `<I>/`, `config/identities.kdl`

- **Job:** R3, R11's sweep; [Identities](spec.md#identities).
- **Interface:** `steps/user.c` (new): the six folders and the home folder
  as a table of `paths.h` formats over `SOLIBRE_BUILT_IN_USER`, made by the
  process helper row's `prepare` hook (once per boot, never under
  `poweroff`; `services_step_prepare` runs every row's hook before the
  loop starts any row, the device helper's included); `sys/owners` gains `owners_ensure_folder(path,
  uid, gid, mode)`, which makes a missing folder and gives an existing one,
  following no symlink and removing nothing. `services_step_end_leftovers`'
  `ALL` gains the `desktop` uid.

### Bundle files: `<D>/themes/`, `<D>/startup.kdl`

- **Job:** R32, R59.
- **Interface:** `solibre.kdl` gains [Theme additions](spec.md#theme-additions);
  `startup.kdl` holds `desktop`.

### Icons: `tools/icongen/`, `src/*/*/icons/*.svg`, `Dockerfile`

- **Job:** R43 to R45, R71.
- **Interface:** `python -m tools.icongen <png> <pam>`: `tools.imagecmp.png`'s
  RGBA decode, then `pam.encode`; its one failure line is R43's. The SVGs
  hold no `<text>`. The dev image gains `librsvg2-bin`, pinned.

### Build: the Makefile

- **Job:** R31, R43, R52, R60, R61.
- **Interface:** an icon rule per raster (the PAM at
  `build/obj/bundles/<bundle>/icons/<icon>-<n>x.pam` from the SVG, through a
  PNG in `build/obj/icons/<bundle>/`), its stamp following the SVG and
  the sources of `tools.icongen` and `tools.imagecmp`, so a PAM of the same
  bytes keeps its time and the image is not remade; the
  desktop and Files linked to the toolkit's bundle folder, their stamps on
  the toolkit library's digest; `STAGE_EDITION` stages
  [Edition layout](spec.md#edition-layout); `BUILT_IN_USER`; test kinds
  `desktop-core`, `desktop-render` (the desktop's reference cases and
  `desktop scale 2`, which also draws Files' window, over the loopback
  platform, the worker's core and the renderer), `files-core`,
  `files-sys`, `files-render` (`files home`, `files empty`, `files
  error`); `update-references` runs the
  render kinds and writes `desktop-boxes.txt`.

### Smoke test: `scripts/smoke-desktop.sh` (new), `scripts/smoke-display.sh`, `scripts/smoke-windows.sh`

- **Job:** R70, Q3 to Q5, Q8.
- **Interface:** each row of [Smoke test](spec.md#smoke-test) a step
  function in table order; `smoke::desktop_box <name>` reads
  `desktop-boxes.txt`, whose boxes are in screen units since the bar and
  dock are placed on the screen; `smoke::apps` reads `core/apps`;
  `smoke::super <key>` sends `meta_l` then the key in one `send-key`.
  Every row polls its pass condition with one screendump per poll, never a
  fixed sleep.
- **Time budget (Q5):** the plan that holds `make smoke-test` under the
  user's 7 minutes (420 seconds), cutting no check:
  1. **The base first.** The rebuild's first entry runs one full,
     unfiltered `make smoke-test` of the base commit, keeps its output as
     `.vibes/desktop/smoke-base.log` and its wall-clock seconds, from
     `date +%s` before and after, as `.vibes/desktop/smoke-base.time`
     (the base prints only R36's lines, no totals; it took 267 seconds), and
     only then raises console-shell Q1, its change log row giving that
     total (R67). The spike's run with every desktop row took 387 seconds (boot
     1 196, boot 2 183, the direct boot about 8), and runs vary by tens
     of seconds, so 420 leaves about 30: the rebuild's rows add
     `focus by window`, `app about`, `frozen-menu`, `demo killed`'s check
     and the screen matches, each to be measured.
  2. **Timing on every run.** `report_step` prints each row's R36 check
     line unchanged, then its `  time` line, and each boot and the run
     their totals, on a failed run too, and the near-limit line past 360
     seconds (Smoke test), so every choice is made on numbers. A launch
     row's `time` line is its click-to-pass seconds, which include up to
     one 2-second poll; `report_step` fails a launch row that passed
     after more than 20 seconds (Q5). No stamps go to the kernel log,
     which drops them (console log level 4, the rate limit), and no
     timing call is added to a worker or app, whose sandbox kills a
     process for a call outside its list: the row times are the measure.
  3. **One deadline per send.** A row's checks after one send share one
     `deadline` (`smoke::await_apps`, `await_windows` and the screen match
     all take it), so a stuck launch costs its 30 seconds once, not 90 per
     wait in turn as in the spike.
  4. **Polls that don't slow what they wait on.** Launch waits poll every
     2 seconds, other rows every 0.5 as now; a serial step that times out
     inside a wait counts as not yet, until the row's deadline. Every
     wait polls its pass condition, with no fixed sleep between a row's
     sends (the spike's `files browse` slept 8 seconds).
  5. **Three launches, the fewest.** Boot 2's three ends of a demo or Files
     run (`demo killed`'s `SIGKILL`, `files quit`'s Super+Q, `hung quit`'s
     Force Quit) each need a running app, so two apps need one relaunch:
     `dock launch`, `demo relaunch` (which also proves a start after a
     stop) and `files launch`. The demo's start at boot, which boot 2 had
     before, goes, so the task adds two launches.
  6. **Expected run,** on the user's Mac: about 390 seconds. Launches
     take 2 to 4 seconds at scales 1 and 2, the three costing about 11;
     the time is in the rows that were there before, boot 1's most.
  7. **If a run passes 7 minutes,** rank the rows by seconds beside the
     base run's (in the spike: `frame time at scale 2` 32, `frame time`
     27, `device helper killed` 25, `files browse` 17, `process helper
     killed` 16) and ask the user with those numbers, never cutting or
     lowering a row's checks, moving rows between boots or raising the
     limit again unasked. A launch has no part worth cutting. Moving the
     Files rows to boot 1 is no fallback: `files launch`, `focus by
     window`, `app about` and `files quit` check the demo, which boot 1
     doesn't run.

### Gates and tests

- **Job:** [Testing](#testing), [Boundary rules](#boundary-rules), Q1, Q2,
  Q6, Q7.
- **Interface:** `scripts/check`: the new rules; `CXX_FOLDERS` gains `<DT>`,
  `<F>` and their test folders, each with the `.clang-format` symlink;
  `# No guide` for the manifests, SVGs and PAM fixtures. `.clang-tidy`'s
  `HeaderFilterRegex` gains `desktop` and `files`. `scripts/audit`: harnesses
  `fuzz_manifest.cc` (any bytes up to 4 KiB through `ParseManifest`) and
  `fuzz_icon.cc` (up to 40 KiB through `DecodePam`), version 3 seeds for
  the six decoders, Mull subjects for the new code. `gcovr.cfg` and the
  opengrep path rule cover `<DT>` and `<F>`.

## Boundary types

- **Bundles to core:** directory entries and manifest bytes become
  `BundleEntry` in `<C>/sys/app_folders`, then `Manifest` and `FoundApp`
  in `<C>/core/`; nothing of KDL leaves `manifest`.
- **Menus:** `set-menu` becomes `scene::MenuSpec` in the worker's tree and
  `AppMenus` at commit; the worker sends `protocol::worker::Menu`, which
  the core turns back into `MenuSpec` and checks; the core sends the
  desktop's worker `protocol::worker::FocusedMenu`, which it forwards as
  `protocol::app::FocusedMenu`; the toolkit gives the desktop plain
  `FocusedApp` values. No `protocol::` type is in a public header.
- **Shortcuts:** text on every wire, `scene::Shortcut` in the core and the
  toolkit.
- **Icons:** PAM bytes into `IconPixels` (straight) in `<K>/core/icons`,
  premultiplied by `kStraight` before sealing.
- **Processes:** `start-bundle`'s strings into `Program::kApp` and an opened
  entry in `Processes`; the reply's pid into `AppModel::Started`.
- **Files:** `dirent` and `struct stat` into `<F>/core`'s `Entry {name,
  kind, size}` in `<F>/sys/folders`, behind the `FolderSource` port.
- **System info:** the command line and `uname` into `SystemInfo` in the
  desktop's `main.cc`, through `sys/system_info` and `EditionOf`.

## Flows

- **Finding and starting** (R5 to R7, R10, R13, R17, R32): `display.cc`
  lists both roots → `FindApps` → `AppModel`; the startup file's `desktop`
  → `StartDesktop` → `start-desktop`; its `app` → `Activate` → `Start` →
  `CoreOutput::StartBundle` (pair, `Adopt`, `start-bundle`) →
  `OnAppAdopted` starts the worker as for an accepted connection → the
  reply's pid → `Started`. The app's toolkit connects on fd 3. A new
  desktop gets each `found-app`, carrying `count`, and makes its dock once
  all have come.
- **Focus** (R15 to R17, R26, R72): a press or a shown window → the
  router or `DisplayModel` → `WindowStack::Focus`; R17's raise →
  `AppSessions` → `SessionOutput::RaiseAndFocus` → `WindowStack`; the
  focused window going or a menu closing, in any event, a
  `SessionOutput` action's (`ForceEnd`, `CloseWindow`) included → at the
  event's end `DisplayModel` asks `FocusRules::NextFocus`, with
  `AppSessions::FocusedApp()` and the return window the menu's removal
  reported → `WindowStack::Focus`; the focused app
  stopping → `AppSessions` asks `NextFocus` → `AppModel::Focused` with
  its app answer and `SessionOutput::FocusWindow` with its window. With
  a menu shown, `WindowStack::Focus` keeps the target as the return
  window and `DisplayModel` sends `dismiss`. Then, still at the event's
  end, if keyboard focus changed, `DisplayModel` → `AppSessions::OnFocused` →
  `NextFocus`'s app answer for that window → `AppModel::Focused` (any
  window of the desktop's connection leaving it unchanged; a stopped
  app's or an unidentified one's making it none) → `DesktopFeed`
  proposes the focused set → the desktop redraws the bar and tiles. A
  tile press → `activate` → `AppSessions::Activate`.
- **Menus** (R22 to R28): app `set-menu` … `commit` → worker
  `menus-begin`, `menu` ×n, `menus-end` → `WorkerState::Check` → `AppModel::Menus` → feed. A title
  press in the bar → `DesktopState::PressTitle` → `CreateMenuWindow` →
  the core shows it and focuses it, keeping the previous focus → an item
  press → `pick` → core checks it → `picked` to the app's worker, kept in
  its outbox → the app's `OnPicked`. The menu window's destruction gives
  focus back (R26).
- **Shortcuts** (R29, R30): a key → `Shortcuts::OnKey` before the router;
  a taken press with a menu shown first sends `dismiss`, then acts on the
  remembered window.
- **Quit** (R19, R20): `quit-app` or Super+Q → `AppModel::Quit(index,
  responsive)`, `responsive` from `WindowView` →
  `quit` to the worker, or force quit: `signal` `SIGKILL`, the windows
  removed, the worker ended quietly. The helper's `ended` → `Ended` → the
  connection `stopped-app` in `AppTable` → the tile bare; the windows left
  stay unresponsive, with no app; the last one closed ends the connection
  and worker (Approach).
- **Title** (R54): `Window::SetTitle` → `set-title` → commit → worker
  `window-title` → `WorkerState::Check` → `WindowStack::SetTitle` → when
  true, `DisplayModel` damages the title bar and marks the record.
- **The desktop's end** (R33): its connection ends → its windows removed,
  its worker ended, `SIGKILL` if it runs → its `ended` →
  `DesktopRestarts` → a new `start-desktop` after 1 second →
  `DesktopFeed::Reset`.

## State and concurrency

- **Core:** single-threaded, each fact with one owner. `AppModel` owns the
  found apps' run states, pids, menus and Settings flags and the focused
  app; `AppTable` each connection's kind, so which found app it is, never
  its run state; `WindowStack` the windows, so each app's window count,
  keyboard focus and the window that had it before a menu; `WorkerState`
  the not-responding flag; `AppModel` takes the counts and flags as
  arguments when it decides or makes an `AppsView`, and keeps no copy.
  `Shortcuts` owns the modifiers and taken keycodes; `DesktopFeed` only
  what the desktop's worker has taken; `DesktopRestarts` its ends.
- **Worker:** single-threaded; its tree owns the pending and committed
  `AppMenus` and whether the core's channel took their last set;
  `AppOutbox` the kept messages.
- **Toolkit:** the thread of `Run` owns the menus and the `Desktop`, as it
  owns windows; `Application` owns `Menu`s, each `Menu` its items.
- **Desktop and Files:** single-threaded; `DesktopState` is owned by
  `desktop_views`, `FilesApp` and one `Browser` per window by `files_main`.
  Files reads a folder on the loop's thread; 10,000 entries bound it.

## Errors

- **Core:** a bad bundle is R6's line and a skip; a failed start R13's line
  and `AppModel::StartFailed`; a worker breaking a new rule is `worker
  <pid>: <problem>` and `SIGKILL`, as now; R33's line once.
- **Worker:** an app breaking a menu limit, or a non-desktop app sending a
  desktop kind or message, is a protocol error, as now.
- **Process helper:** `EINVAL`, `ELOOP`, `EACCES`, `ENOENT`, `EBUSY`
  replies.
- **Toolkit:** `Error` values, nothing changed on failure; it never prints.
- **Desktop and Files:** a missing icon falls back (R37) or shows none; a
  folder that can't be read is R56's text; `main` returns 1 when `Connect`
  fails, else `Run`'s status.
- **Init:** R3's line, then on.
- **icongen:** R43's line, exit 1.

## Dependencies

- **`rsvg-convert`** (librsvg 2.58.0, `librsvg2-bin`) in the dev image only
  (R44); nothing new in the OS.
- **Guides:** the brief's; SVG, PAM and KDL have none (Q7).

## Testing

- **Gate (native, sanitized, and again for coverage):**
  - `display-core`: `manifest` (every rule and problem), `found_apps` (R6's
    lines, byte order from unsorted entries, precedence, the 17th),
    `app_model` (R13 to R20, R72, each `Activate` case), `desktop_feed`
    (only changes; a refused message proposed again; a focused set taken
    in part proposed again whole; `Reset`),
    `desktop_restarts`, `focus_rules` (an About window, a menu, a stopped
    app's window, an ended app, R72, a menu's return window gone, focus
    moved to no window), `app_sessions` against fakes of its
    ports (R13 to R20, R29's actions, R33, a relaunch beside a stopped
    app's connection, a taken press with a menu shown, messages held while
    a worker has no channel, the feed's retry and the restart through
    `OnTime` and `NextDeadline` at times the test sets; a fake
    `SessionOutput` that fails the test if an action calls into
    `AppSessions`), `shortcuts` (exact modifiers, repeats, Ctrl
    never taken, Super+Shift+1 on US, Super+1 on AZERTY, Super+, on US,
    and Super+Q and Super+, with `us,ru` switched to `ru`), `apps_record` (no line for a pending
    start), `windows` (layers, R40, Placement, `SetTitle`'s false, the
    return window cleared and reported by the menu's removal, a focus with a menu shown kept as the return
    window, a menu replaced in one sync keeping it with no focus given
    back), `router` (desktop
    presses, `Dismiss`, a dock press with a menu shown), `startup`,
    `workers` (each new row; a menu set cut off partway, then the whole
    set from its `menus-begin`, taken with no protocol error), `apps` (8
    unidentified connections) and `display_model`'s routing against fake
    workers and a fake helper (R72's move once at the end of a Super+W and
    of a force quit that remove the focused window, `FocusedApp()` read;
    a menu closed by Escape and by `EndDesktopConnection` inside an
    action, focus returned once at the event's end; a menu removed and a
    normal window shown in one sync, in both orders, the shown window
    keeping focus; R17's reopen kept past `OnFocused(none)`).
  - `scene-rules`: `menus.h` at and past each limit.
  - `worker-core`: version 3's messages, fitted and anchored windows (an
    anchor moved, and removed), the menu set after commit, after a
    reconnect and again whole after a refusal, a transaction valid
    only as a whole (a remove, then a re-add), a `set-menu` past the
    working copy's count a protocol error, thousands of uncommitted
    menu calls holding at most 8 menus, `AppOutbox`'s kept
    messages, a focused set restarted by `focused-app`, `environment`,
    `hovered` (a leave then an enter as the pointer crosses two buttons),
    `window-title`.
  - `display-render`, `worker-render`: alpha surfaces (R41) against
    references.
  - `process-helper-core`, `-sys`, `-process`: R10's errors over a real
    folder with a symlink, a folder entry and a missing one; R11's `EBUSY`,
    claim and sweep.
  - `toolkit-core`, `toolkit-api`, `toolkit-sys`: R46 to R51 against a fake
    worker; `DecodePam`; fd 3 over a real socket pair.
  - `desktop-core`, `files-core` (a name over 128 bytes cut; a name that
    isn't valid UTF-8, each bad byte U+FFFD, in its row and title, and cut
    after the replacement when that makes it over 128 bytes), `files-sys`
    (a real temporary folder, 10,001 entries with dot names); Files' view
    tests in `files-render`: a selection change keeps the `List` and
    restyles two rows, an empty folder keeps its header row, and a
    `rows-wanted` for the old list after a folder change gives that list's
    rows; Files' run and menu as the demo's and the desktop's;
    `desktop-render`, `files-render`: [Reference cases](spec.md#reference-cases),
    icons drawn from fixed test rasters (R71).
  - Init's step tests against its fakes: R3's table, a symlink, `ENOTDIR`,
    `poweroff`.
  - `tools/icongen/tests/`: colour types 6 and 2 and one it rejects (R43);
    `tools/imagecmp/tests/` still passes.
  - bats: `edition_image.bats` (R60; each PAM's header and size, R71; each
    `.app`'s manifest by `tools.kdlnodes` with its entry and icons present,
    R5), `make_noop_build.bats` and `component_rebuilds.bats` (R61),
    `check_lines.bats` for the new rules, `smoke_test.bats` (its anchored
    `  PASS  <label>` matches unchanged beside the `  time` lines; the
    totals in the spec's form on a failed run too; the near-limit line
    past 360 seconds; a launch row past 20 seconds failing), and
    `tests/build/tools.bats`' `rsvg-convert runs`, checking it reports
    the pinned 2.58.0 (R44), as earlier tasks check each tool they add.
- **Audit:** the harnesses (Q2), Mull and gcovr (Q1), the smoke test (Q3 to
  Q5, Q8).
- **To prove in the spike**, risks first:
  1. **Q6:** the process helper's count after the plan of Approach; if it
     can't fit, that is a question for the user, not a raised limit.
  2. **Q5:** boot 2's added time with the new rows inside console-shell
     Q1's 5 minutes.
  3. **Menu windows:** fitted and anchored placement in the desktop's
     worker, and focus returning when one goes (R26).
  4. **Q4** with the bar and dock on screen at scale 2, and Q8 idle.
  5. `openat2` under musl and the helper's sandbox state; `rsvg-convert`
     in the dev image on both hosts.

## Traceability

| Id | Components |
| --- | --- |
| R1 | Documents |
| R2 | Documents |
| R3 | Init |
| R4 | Init (the main partition), Smoke test |
| R5 | Display core (`manifest`), Gates and tests |
| R6 | Display core (`found_apps`), Display core edges |
| R7 | Display core edges, Display core (`apps`), Process helper, Toolkit |
| R8 | Display core (`apps`, `app_model`) |
| R9 | Display core (`app_model`) |
| R10 | Process helper, Schemas |
| R11 | Process helper, Init, Display core (`display_model`), Display core edges |
| R12 | Process helper, Test client, Schemas |
| R13 | Display core (`app_model`, `app_sessions`) |
| R14 | Display core (`apps`, `app_model`, `focus_rules`) |
| R15 | Display core (`focus_rules`, `app_model`, `windows`, `app_sessions`, `display_model`) |
| R16 | Display core (`focus_rules`, `app_sessions`, `app_model`) |
| R17 | Display core (`app_model`, `app_sessions`, `windows`, `focus_rules`, `display_model`), Desktop |
| R18 | Display core (`app_sessions`, `display_model`) |
| R19 | Display core (`app_model`, `app_sessions`), Process helper |
| R20 | Display core (`app_model`, `app_sessions`, `apps`), Desktop |
| R21 | Display core (`apps_record`), Display core edges |
| R22 | Toolkit, Scene rules, Scene worker core, Display core (`workers`, `app_model`) |
| R23 | Desktop |
| R24 | Desktop |
| R25 | Desktop |
| R26 | Desktop, Display core (`router`, `windows`, `focus_rules`, `display_model`, `app_sessions` for R29's `dismiss`), Toolkit |
| R27 | Desktop, Display core (`app_model`), Scene worker core |
| R28 | Desktop, Display core (`app_model`), Scene worker core (`app_outbox`) |
| R29 | Display core (`shortcuts`, `app_sessions`), Display core edges (`keymap`), Scene rules |
| R30 | Display core (`windows`) |
| R31 | Desktop, Build |
| R32 | Display core (`startup`), Bundle files |
| R33 | Display core (`desktop_restarts`, `desktop_feed`, `display_model`) |
| R34 | Display core (`workers`, `desktop_feed`, `app_model`), Scene worker core (`app_role`) |
| R35 | Display core (`windows`, `router`, `workers`), Scene worker core |
| R36 | Desktop, Bundle files |
| R37 | Desktop, Toolkit |
| R38 | Desktop |
| R39 | Desktop |
| R40 | Display core (`windows`) |
| R41 | Drawing and render, Scene worker core, Schemas, Toolkit |
| R42 | Display core (`display_model`), Schemas, Scene worker core, Toolkit |
| R43 | Icons, Build |
| R44 | Icons |
| R45 | Icons, Desktop, Files, Demo |
| R46 | Toolkit |
| R47 | Toolkit |
| R48 | Toolkit |
| R49 | Toolkit, Scene rules |
| R50 | Toolkit |
| R51 | Toolkit |
| R52 | Files, Build |
| R53 | Files |
| R54 | Files |
| R55 | Files, Toolkit |
| R56 | Files |
| R57 | Demo |
| R58 | Demo |
| R59 | Bundle files, Drawing and render |
| R60 | Build, Gates and tests |
| R61 | Build |
| R62 | Every component |
| R63 | Documents |
| R64 | Documents |
| R65 | Documents, Toolkit |
| R66 | Boundary rules |
| R67 | Documents |
| R68 | Gates and tests |
| R69 | Build, Gates and tests |
| R70 | Smoke test |
| R71 | Gates and tests, Smoke test |
| R72 | Display core (`focus_rules`, `app_model`, `windows`, `display_model`) |
| R73 | Schemas, Display core (`input_events`, `router`), Scene worker core (`interaction`), Toolkit, Files, Smoke test |
| Q1 | Gates and tests |
| Q2 | Gates and tests |
| Q3 | Smoke test |
| Q4 | Smoke test |
| Q5 | Smoke test |
| Q6 | Process helper, Gates and tests |
| Q7 | Gates and tests |
| Q8 | Desktop, Smoke test |

## Boundary rules

Each is a `check-lines.sh` rule run by `scripts/check` unless it says
otherwise; the earlier rules stand. Each new rule is written, and seen to
fail on a planted breach, before the code it covers.

- **The desktop and the apps use only the toolkit's public API** (`app-include`, replacing
  `demo-include`, over `<A>`, `<DT>` and `<F>`, R31, R52; Now: spreadsheet:
  over `<SP>` too, by its own list): `core/` names
  only standard headers and its own `core/`; `sys/` standard headers,
  system headers, `<solibre/paths.h>` and its own `core/`; every other
  file (views and wiring) standard headers, `<solibre/toolkit/…>`, its own
  `core/` and its own bundle's view headers (everything outside `sys/`
  and `main.cc`); only `main.cc` names its own `sys/`. Tests name their
  own bundle's headers but `main.cc`; the `desktop-render` tests alone
  also name Files' view headers, for `desktop scale 2`, an exemption
  removed by moving that case to a shared render-test harness both
  bundles' tests use, which waits until a second case needs two bundles,
  since a harness for one case costs more than the one named breach.
  `cxx-system-include` allows system headers in `<DT>/sys/` and
  `<F>/sys/`.
- **The display core names two scene headers** (`display-escape`): `core/`
  and the files beside it name `scene/menus.h` and `scene/kept_messages.h`,
  and no other `scene/` header, so toolkit-demo's reason for `Escaped`
  standing in the display core, that the core may not include the scene,
  holds for the rest of the scene.
- **The toolkit's layers** (`toolkit-escape`): unchanged lists; `core/`
  may name `scene/menus.h` as it names `scene/`.
- **The process helper reads no manifest** (`helper-no-kdl`, new, R10): no
  `kdl` include anywhere in `<PH>/`.
- **Each program speaks only its interfaces** (`program-protocol`):
  unchanged; the desktop and Files name no `protocol/` header.
- **No Wayland or X11** (`no-foreign-display`): also over `<DT>` and `<F>`.
- **Links** (`app-links`, a gate check of `scripts/check-bundles.sh`): the
  desktop and each app link only the toolkit and the C++ runtime, so their
  programs `NEEDED` only `libc.so`, `libc++.so.1` and the toolkit;
  `display-core` and both helpers gain no `NEEDED` entry (R66).
  Now: files-app: the check reads the Makefile's links, as `library
  visibility` does, since no `edition_image.bats` or audit check read the
  built programs.
  Now: file-libraries R22: an app also links the file-operations and
  file-chooser libraries, which `app-links` lets through.
- **The helpers stay small** (Q6): `helper sizes` at 2,000, unchanged.
- **No path literal:** the opengrep rule covers `<DT>` and `<F>`.
- Outside each component, code and the component's tests use only its
  entry points, as each component's Entry points line names.

## Change log

| Date | Components | Change | Why |
| --- | --- | --- | --- |
| 2026-11-27 | Schemas, Scene worker core | The worker stops a menu set at its first refused message and sends it again whole; a `menus-end` outside a begun set is a protocol error. | design-3 architecture-reviewer 1: a `menu` taken after a refused one made `menus-end`'s `count` wrong, killing the worker. |
| 2026-11-28 | Smoke test, Testing | Time budget (Q5): the base commit timed first (267 seconds), then console-shell Q1 raised to 7 minutes; `report_step` keeps R36's check line and adds a `  time` line; totals on every run and a near-limit line; a launch row past 20 seconds fails | rebuild-1 entries 1 and 2 (spike-2 spec-reviewer 1, performance-reviewer 1, 2, 4; spike-spec-1 spec-reviewer 2) |
| 2026-11-28 | Boundary rules, Process helper, Documents | `display-escape` gains `scene/menus.h` and `scene/kept_messages.h` alone, not all of `scene/`, which leaves toolkit-demo's reason for `Escaped` standing; the process helper's budget bullet and the Documents bullet say the imports check allows `std::filesystem` (through its `std::error_code` overloads) and forbids streams, file and string streams included | rebuild-1 entries 3 and 4 (toolkit-demo's design row of 2026-11-27; spike-spec-1 project-docs-reviewer 2) |
| 2026-12-13 | Kind of software, Icons: `tools/icongen/`, `src/*/*/icons/*.svg`, `Dockerfile`, Testing | Paths moved by source-layout. | source-layout R14. |
\n
| 2026-11-28 | Scene rules | `scene/kept_messages.h`, the kept-message policy as one pure unit; `Set` returns false past the count and checks no Limits rule, `CheckMenus` is the one predicate over a whole set, with `IsDisplayText` | rebuild-1 entries 5 and 6 (spike-design-1 architecture-reviewer 2) |
| 2026-11-28 | Display core edges, Toolkit | Manifests and icons opened non-blocking, regular files only | rebuild-2 entry 12 (spike-1 security-reviewer 4, resource-leak-reviewer 4) |
| 2026-11-28 | Display core | `FocusRules` for R15, R16, R26's return and R72; any window of the desktop's connection leaves the focused app | rebuild-2 entry 14 (spike-1 architecture-reviewer 2) |
| 2026-11-28 | Display core, Testing | Focus moved to no window leaves the focused app unchanged | rebuild-2 entry 14 (spike-spec-4 architecture-reviewer 2) |
| 2026-11-28 | Display core | Shortcuts match levels 1 and 2 of the key; a taken press ends the repeat | rebuild-2 entry 16 (spike-1 bug-reviewer 6, 16) |
| 2026-11-28 | Approach, Display core edges, Testing | Shortcut keys also from the first group with a Latin key | rebuild-2 entry 16 (spike-2 bug-reviewer 4) |
| 2026-11-28 | Approach, Testing | `,` is a shortcut key; Super+, tested on US and `us,ru` | rebuild-2 entry 16 (spike-spec-3 spec-reviewer 1) |
| 2026-11-28 | Display core | `AppSessions` runs the app lifecycle over narrow ports; `DisplayModel` only routes | rebuild-2 entry 17 (spike-1 architecture-reviewer 1) |
| 2026-11-28 | Display core | `Send` false without a channel; kept messages for such a worker; the feed reset on a new desktop worker | rebuild-2 entry 17 (spike-1 bug-reviewer 9) |
| 2026-11-28 | Display core | `WindowView` gives the normal windows in stack order with their connections; `SessionOutput` keeps the return window; time reaches `AppSessions` as `now`, `OnTime` and `NextDeadline` | rebuild-2 entry 17 (spike-design-1 architecture-reviewer 1) |
| 2026-11-28 | Display core, Scene worker core | `AppModel`'s counts and flags, and the feed's stop, are `AppSessions`' | rebuild-2 entry 17 (spike-design-1 architecture-reviewer 6) |
| 2026-11-28 | Display core, Flows, State and concurrency | `AppSessions`' calls, its two ports `WindowView` (one snapshot) and `SessionOutput` (named actions), no `CoreOutput`; it owns `Shortcuts` and the apps record; `StartDesktop` starts the desktop's worker; the kind stays `stopped-app` | rebuild-2 entry 17 (spike-2 architecture-reviewer 1, spec-reviewer 7; spike-fix-report 6) |
| 2026-11-28 | Display core | The calls that take `now` listed; `AppSessions` keeps no time | rebuild-2 entry 17 (spike-2 architecture-reviewer 3) |
| 2026-11-28 | Display core | Until the worker and process interfaces of version 3 exist, the core has its own `BundleRoot` (`edition`, `machine`), `WindowKind` (in `windows.h`), and `DesktopMessage` values for the feed; `RunState` has `kPending` for a start sent and unanswered, which the desktop is told as `starting` and the record leaves out; `SessionOutput` gains `Reason(errno)`, `SendToApp` takes a `scene::KeptMessage`, and `WriteAppsRecord` says whether it wrote; `ShortcutKeyOf` is shared by `Shortcuts` and `Keymap` | rebuild-2 entries 12 to 17: the plan puts these entries before the interfaces they send over; the model maps each to the wire's message when it comes |
| 2026-11-28 | Process helper | `start-bundle` opens `<root>/<folder>/<entry>` with one `openat2` (`RESOLVE_NO_SYMLINKS`) from the working directory, not a root descriptor; the start gate is a `socketpair` written with `MSG_NOSIGNAL`; the process names come from `std::filesystem`, so `dir_names` goes. These make the helper 1,998 of 2,000 lines. | rebuild-3 entry 18 (Q6 spike risk 1: the plan of Approach alone left 2,057) |
| 2026-11-28 | Process helper | Approach's two helper bullets match that row; the helper's error paths (`EINVAL`, `ELOOP`, `EACCES`, `ENOENT`, `EBUSY`) are counted | rebuild-3 entry 19 (spike-1 architecture-reviewer 8) |
| 2026-11-28 | Display core | A stopped app's connection is `stopped-app`, and `FoundApp` gives the current run's | rebuild-3 entry 20 (spike-1 bug-reviewer 1, 8; spike-spec-1 project-docs-reviewer 3) |
| 2026-11-28 | Display core | 8 unidentified connections at most | rebuild-3 entry 20 (spike-1 security-reviewer 6) |
| 2026-11-28 | Approach, Display core | `WindowStack` owns the shown menu's return window: `Focus` while a menu is shown keeps its target, the last menu window's removal reports it, a menu shown in the sync that removes the shown one takes it over; the router dismisses a press outside the desktop's windows or on the dock | rebuild-3 entry 21 (spike-1 bug-reviewer 2; spike-2 architecture-reviewer 2, bug-reviewer 3; spike-spec-4 architecture-reviewer 1) |
| 2026-11-28 | Schemas | `start` and `environment` carry `bundle` | rebuild-3 entry 22 (spike-1 architecture-reviewer 10) |
| 2026-11-28 | Scene worker core | A fitted window is sized and an anchored one placed once, by `Worker`, as it is shown; `scene_tree` holds the kind and anchor rules | rebuild-3 entry 22 (spike-1 architecture-reviewer 3) |
| 2026-11-29 | Approach, Display core, Flows, Testing | Focus has one direction: `WindowStack` owns the return window, `DisplayModel` calls `OnFocused` once per event, no `SessionOutput` action calls back; a menu replaced in one sync keeps the return window | rebuild-3 entry 24 (spike-2 architecture-reviewer 2, bug-reviewer 3) |
| 2026-11-29 | Display core, Flows, Testing, Traceability | `FocusInput` holds the focused app, not run states; `AppSessions::FocusedApp()`; `DisplayModel` alone answers the gone and menu-closed events, once at the event's end, never inside an action | rebuild-3 entry 24 (spike-spec-3 architecture-reviewer 1) |
| 2026-11-29 | Traceability | R15, R39 and R72 name the components of the Focus and Raise flows | rebuild-3 entry 24 (spike-spec-3 architecture-reviewer 3) |
| 2026-11-29 | Display core, Testing | The shown menu's removal reports the return window it clears; `DisplayModel` keeps it to the event's end for `NextFocus`'s menu-closed event, used if still in the stack, else R72's answer | rebuild-3 entry 24 (spike-spec-4 architecture-reviewer 1) |
| 2026-11-29 | Traceability | R26 names `display_model`, and `app_sessions` for R29's `dismiss` | rebuild-3 entry 24 (spike-spec-4 architecture-reviewer 3) |
| 2026-11-29 | Display core, Testing | The kept return window is dropped when a later `WindowStack::Focus` in the same event focuses another window; `display_model` tests a menu removed and a normal window shown in one sync, in both orders | rebuild-3 entry 24 (spike-spec-5 architecture-reviewer 1) |
| 2026-11-29 | Traceability | R17 names `focus_rules` and `display_model` | rebuild-3 entry 24 (spike-spec-5 architecture-reviewer 2) |
| 2026-11-29 | Approach, Display core, Display core edges, Testing | A menu removed and a menu shown in one worker sync arrive as two messages: the removal's return window is kept until the end of the core's handling of that worker's batch (`WorkerEvents::OnBatchEnd`) or the next call into the model, whichever comes first, and given to the new menu as `takes_over`; `Send` gives false for a worker with no channel; `DisplayModel::Snapshot()` and `FocusCalls()` are public for the tests | rebuild-3 entry 24 (the main agent's decision on build-3d's decision 3; build-3d's decision 4) |
| 2026-11-29 | Scene rules, Scene worker core | Menus are checked as a whole at `commit` | rebuild-3 entry 25 (spike-1 bug-reviewer 5) |
| 2026-11-29 | Approach, Scene rules, Scene worker core, Testing | One `AppMenus::Set`, the Limits rules in `CheckMenus` alone; the worker applies each menu call to a working copy as it comes, checking `set-menu`'s index per message and the rest at `commit`, so at most 8 menus are held; the core words a menu set's breach by the rule's number, as it names no scene header but `menus.h` | rebuild-3 entry 25 (spike-2 architecture-reviewer 6, bug-reviewer 7, security-reviewer 2) |
| 2026-11-29 | Scene worker core, Schemas | `ToCore` gives whether the channel took a message; only a menu message that finds the core's channel full is refused, not waited for (`CoreChannel::TrySend`), and the set is sent again whole 16 ms later | rebuild-3 entry 25 (spike-1 spec-reviewer 16) |
| 2026-11-29 | Schemas, Display core | `raise-window` is on both interfaces (`app` 49, `worker` 42), and `DisplayModel` visits the desktop's requests by type, `AppSessions` answering an app past the found apps | rebuild-3 entry 26 (spike-1 spec-reviewer 4) |
| 2026-11-29 | Scene rules, Scene worker core | `KeptMessages` gains `Empty()`, which `AppOutbox` asks to know it holds an app's kept messages; `AppRole` carries the desktop flag that `Worker` and `SceneTrees` each held, and `SceneTrees` reads it through `SetRole` | rebuild-3 entry 26 (the builder: AppRole's job, and what AppOutbox needs) |
| 2026-11-29 | Display core, Testing | `DisplayModel` calls `AppSessions::Pump` at the end of each event, after the focus is answered, and sends a found app's or the desktop's worker a message only once the worker has been sent its opening messages (its pid is known) and is not being killed | rebuild-3 entry 26 (the builder: the ports' effect) |
| 2026-11-29 | Schemas, Display core, Flows | `window-title` (`worker` 41) and `WindowStack::SetTitle`, which gives a bool; `DisplayModel` damages the title bar and marks the record, and a `window-title` for a window the core removed is ignored | rebuild-3 entry 27 (spike-1 architecture-reviewer 5, spec-reviewer 2, spike-2 architecture-reviewer 7) |
| 2026-11-29 | Schemas, Scene worker core | `set-title` (`app` 47) and `window-title`'s worker half: `SceneTrees` keeps the pending title and `CommitResult` says which shown windows it changed, which `Worker` sends the core after the commit | rebuild-3 entry 27 (spike-1 spec-reviewer 2, architecture-reviewer 5) |
| 2026-11-29 | Schemas, Scene worker core | `hovered` (`app` 48) and `Button::OnHovered`; `bar_view` calls `HoverTitle` | rebuild-3 entry 27 (spike-1 architecture-reviewer 4, spec-reviewer 3) |
| 2026-11-29 | Schemas, Scene worker core | `hover-events` is `set-button`'s, a paint key of the node, so a change of it is a change the commit reports | rebuild-3 entry 27 (spike-design-1 architecture-reviewer 3, spike-spec-1 spec-reviewer 5) |
| 2026-11-29 | Scene worker core, Traceability | `window_scene`'s `TakeHovered` in place of a `hover` module; `hovered` is an input event under scene-workers R6 | rebuild-3 entry 27 (spike-2 architecture-reviewer 5) |
| 2026-11-29 | Toolkit | fd 3 moved close-on-exec; apps not dumpable | rebuild-4 entry 29 (spike-1 security-reviewer 1, 2, bug-reviewer 7) |
| 2026-11-29 | Toolkit | `ConnectPlatform` closes fd 3 only when it was the connection; the app socket's connection is `SOCK_CLOEXEC` | rebuild-4 entry 29 (spike-spec-2 spec-reviewer 2) |
| 2026-11-29 | Toolkit | `ToolkitCore` destroys every window, and so every `Image`, before the `Application`'s state goes; `Run` sends once before it waits | rebuild-4 entry 28 |
| 2026-11-29 | Toolkit | `Menu::Remove` removes that menu alone: later menus keep their keys and items, and are sent again at their new places after one `remove-menu` from the removed index; `Application` has no `RemoveMenu` | rebuild-4 entry 30 (spike-1 bug-reviewer 3, 15, resource-leak-reviewer 2) |
| 2026-11-29 | Toolkit | `Application` reaches its internals through `detail::CoreAccess` alone, which has one named call for each thing `Image`, `Menu` and `MenuItem` reach (`Menus`, `RemoveMenu`, `Sealer`, `Files`, `Icons`, `Images`) in place of `Of(Application &)` returning the core: the menus and the icon cache are the application's own state, which the core reaches only through `AppEvents` | rebuild-4 entry 30 (spike-design-1 architecture-reviewer 5) |
| 2026-11-29 | Toolkit | The menu model's flush and replay join a turn's or a session's messages before they are split into transactions (toolkit-demo R54), not "in the turn's transaction"; `AppEvents` gains `FlushMenus`, `ReplayMenus` and `Picked`; `set-app` is part of the menu model, so a new session is sent it too | rebuild-4 entry 30 (R50) |
| 2026-11-29 | Icons | The toolkit's icon cache: at most 64 icons by `(folder, name, size)`, the least recently used dropped; an image shows its icon again only when the scale changes the raster | rebuild-4 entry 31 (spike-1 performance-reviewer 4) |
| 2026-11-29 | Toolkit | The spike's toolkit calls listed; a button's content is one widget (`SetContent`) | rebuild-4 entry 32 (spike-1 architecture-reviewer 9, spec-reviewer 9) |
| 2026-11-29 | Toolkit | `Hovered` is `NodeEvents`', pure virtual | rebuild-4 entry 32 (spike-2 architecture-reviewer 4; spike-fix-report 8) |
| 2026-11-29 | Toolkit, Files, Testing | `OnRowDropped` for every widget the list destroys but in `~List`, an unplaceable one included; Files' row buttons kept in the per-list record | rebuild-4 entry 32 (spike-spec-3 architecture-reviewer 2) |
| 2026-11-29 | Toolkit | `DesktopEvents` keeps the desktop's early messages; `Desktop` over `detail::DesktopPort`, both owned by `ToolkitCore` and reached through `detail::CoreAccess` | rebuild-4 entry 33 (spike D8: spike-1 architecture-reviewer 6, spec-reviewer 11) |
| 2026-11-29 | Build | The icon rasters' PAMs are in the bundle folders and follow a stamp that follows the SVG and the icon tools | rebuild-4 entry 35 |
| 2026-11-29 | Desktop | The desktop's `core/` is four files (`desktop_state`, `menu_content`, `dock_model` with `BarModel`, `about_content` with `SystemInfo` and `EditionOf`); `DesktopState` also takes `OnScreen`, which closes an open menu and gives the bar's and dock's places | rebuild-5 entry 36 (spike S15) |
| 2026-11-29 | Desktop | Views built after `Connect` from `ScreenSize`, and made again on a new size, in the turn after the old ones close | rebuild-5 entry 37 (spike D9: spike-1 architecture-reviewer 7) |
| 2026-11-29 | Desktop | `DesktopApp` becomes `desktop_views`; windows held through `OnClose` | rebuild-5 entry 37 (spike D14: spike-1 project-docs-reviewer 5, resource-leak-reviewer 3) |
| 2026-11-29 | Desktop | `desktop_views` is built once, by `run_desktop` right after `Connect`, and routes `OnEnvironment` to `DesktopState::OnScreen` | rebuild-5 entry 37 (spike D33: spike-design-1 architecture-reviewer 4) |
| 2026-11-30 | Files | A `Clock` port gives `Browser::Click` its time | rebuild-5 entry 38 (spike D13: spike-1 architecture-reviewer 11) |
| 2026-11-30 | Files | A folder name over 128 bytes cut for the title | rebuild-5 entry 38 (spike D48: spike-2 bug-reviewer 5) |
| 2026-11-30 | Testing | `files-core` tests a name that isn't valid UTF-8 | rebuild-5 entry 38 (spike D50: spike-spec-3 spec-reviewer 2) |
| 2026-11-30 | Files | Files' ports are `core/files_ports.h`, not `core/ports.h`: its render tests include the toolkit's `core/ports.h` too, and two files of one name cannot both be found by `core/ports.h` | rebuild-5 entry 38 (builder 5c) |
| 2026-11-30 | Files, Toolkit, Smoke test, Testing | The content column holds the header row, then the list or message; it is replaced only on a folder change, a selection restyling two rows in place through `List::OnRowDropped`; each list's builder reads its own listing; `files browse` keeps its double click | rebuild-5 entry 40 (spike D46: spike-2 spec-reviewer 3, 4, bug-reviewer 1, 2, 6; spike-fix-report 3, 5) |
| 2026-11-30 | Files | `run_files` is the whole run and its failure lines, as `run_demo`; `main.cc` gives it the system's folders, clock, home and standard error | rebuild-5 entry 40 (Spec changes waiting on the main agent, item 3) |
| 2026-11-30 | Demo | `RunDemo`, not `main.cc`, sets `OnReopen`, since `main.cc` only passes the real sleep and standard error to `RunDemo` | rebuild-5 entry 41 (Merged code). |
| 2026-11-30 | Files, Testing | Files has no window cap of its own, so `FilesApp::Open` always gives an id; the toolkit refuses a window past the connection's 64 Mi device pixels (`kTooManyDevicePixels`), so a refused window opens nothing and Files carries on | The user's decision, 2026-11-30 (rebuild-5 entry 40). |
| 2026-11-30 | Toolkit, Desktop and Files | The Toolkit Interface bullet describes the named calls `CoreAccess` has; `DesktopState` is owned by `desktop_views`; the desktop's tests use `sys/*.h` too | rebuild-1 (architecture-reviewer 2, 4) |
| 2026-11-30 | Schemas, Display core, Scene worker core, Toolkit, Files, Smoke test | R73: `pointer.time` stamped by `InputRouter::Route` from the input event (`PointerMotion`, `PointerAbsolute` and `PointerButton` gain `time_us`, read from libinput); `region.count` counted by `Interaction` (`CountClick`); `Button::OnClicked` gains a count form; Files' `Clock`, `SysClock` and the time of `Browser::Click` go, `Click` taking the count; `files browse` opens `documents` by a double click again | The user, 2026-11-30 (rebuild-1 bug-reviewer 3, test-reviewer 1, spec-reviewer 5) |
| 2026-12-07 | Boundary rules (`app-include`) | `Now: text-editor` (design, Boundary rules): Text Editor is checked as Files is, and Text Editor's and Files' files and tests may name Files' `browse/` entry headers (`browse/sys/folders.h` from `sys/`, `main.cc` and tests only), a standing rule, not a named breach | text-editor design-1 project-docs-reviewer 2 |
| 2026-12-14 | Boundary rules (Links) | The rule is the gate check `app-links` over the links the Makefile declares, with a breach patch; the named audit and `edition_image.bats` did not exist | files-app build 6: no check enforced the rule. |
| 2026-12-15 | Boundary rules (`app-include`) | `Now: spreadsheet` (design, Boundary rules): the rule also runs over Spreadsheet's bundle, whose own list (`spreadsheet_allowed`) lets its core name standard headers and its own, its views the toolkit's public API and its `core/`, only `file_chooser` and `main.cc` Files' `browse/` entry headers, and its tests Files' ports header; only `tests/grid-loop/` names the worker's `core/grid_editor.h` | spreadsheet R44 (build batch 6). |
| 2026-12-22 | Boundary rules (Links) | A `Now: file-libraries R22` line: an app also links the file-operations and file-chooser libraries | file-libraries R22 (build batch 5, entry 5.4) |
