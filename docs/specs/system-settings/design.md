# Design: system-settings

## Kind of software

Kinds and conventions as in text-editor's design, which this design
extends:

- **OS components** (the OS components guide): the display core and the
  scene worker stay pure cores with thin edges and one single-threaded
  loop each; the core becomes a client of the config server through the
  config library alone.
- **A system library** (the Libraries guide): the toolkit's additions,
  behind its public headers and export list.
- **System Settings,** under the Desktop applications guide at the scale
  of a very small application: one view and one run function over the
  toolkit's public API, with no `core/` or `sys/`, since it holds no state
  the toolkit doesn't.
- **Build tooling and tests:** the Makefile, protogen's schemas, the
  gates, the audit and the smoke test.

`<D>` is `src/services/org.solibre.display`; `<C>` and `<W>` are its
`display-core/` and `display-worker/`; `<K>` is `src/libraries/org.solibre.toolkit`;
`<SS>` is `src/applications/org.solibre.system-settings`; `<CF>` is
`src/services/org.solibre.config`.

## Approach

**The variant has one owner.** The core's `Session` holds the current
variant, as it does now, and the card goes from around it. `DisplayModel`
switches it in one place, `SwitchVariant(variant, requester)`, which
damages the screen, sends every worker `variant` and, for a switch by
`set-variant`, tells a `VariantStore` port to keep it. A change the config
server reports calls the same switch with no requester and stores nothing
(R6), so the model never compares what it wrote with what it hears.

**The stored variant at the edge.** `<C>/sys/stored_variant` alone names
the config library: it opens [Stored variant](spec.md#stored-variant-1)
as the first step of `RunDisplay`, before the helpers are reached, so the
library's reconnects overlap the core's start. Just before the model is
made, `AwaitFirst` (Now: config R1: the Config's `AwaitSynced`) dispatches the config on its descriptor until
`Synced()` (the values have arrived, R74 of config-service, as nothing has
been edited yet) or until 1 second after the open, and the model is made
in the variant it then holds. So the first frame and every first `theme`
are in it (R3) and the model knows nothing of waiting. From then the
loop watches the config's descriptor like any other, and its listener
gives the model each change from elsewhere.

**Rights follow the connection** ([0014](../../adr/0014-app-rights-are-claimed-in-the-manifest-and-honoured-for-built-in-bundles.md)).
`FindApps` gives a `FoundApp` the theme right when its manifest claims it
and its root is the edition's; `AppState` copies it when the core makes
that app's connection, and the worker learns it from `start`. The worker
refuses `set-variant` from an app without it (an app protocol error), and
the core refuses it from a worker without it (a worker protocol error,
scene-workers R35), so neither trusts the other.

**Who hears `variant`.** The core's `variant` gains `requested`, true only
for the worker whose `set-variant` made the switch. A worker whose app
holds the right keeps the variant its app was last told or last asked
for, and sends the app `variant` whenever its own variant comes to differ
from that by a `variant` not `requested` or by a new channel's `theme`
after a core restart (R8). So System Settings never hears its own
switches back, and a request lost to a core restart is corrected.

**Switches** follow fields' pattern: `SceneTrees::Flip` numbers each flip,
`AppOutbox` keeps the newest `flipped` of each switch as it does `edited`,
and `set-switch`'s `seen` is checked as `set-field`'s. The toolkit drops
every `flipped` of a switch that a later one in the same read follows,
before dispatch (R32).

Decisions, each with what wasn't chosen:

- **The wait before the loop.** `AwaitFirst` blocks for at most what is
  left of the 1 second, as `ConnectHelpers` already blocks the start. Not
  chosen: a model that holds frames and worker starts until the values
  come, which spreads one start-up rule over every path that starts a
  worker.
- **`requested` on `variant`.** Not chosen: the worker guessing its own
  switch by matching the variant it asked for, which a `set-variant`
  naming the current variant (R4: nothing sent back) leaves waiting
  forever.
- **System Settings has no `core/`.** Its whole state is the switch and
  the toolkit's variant; a pure core would only rename them.
- **`frame time at scale 2`'s full frames** come from System Settings too
  (R34, the user's answer). Not chosen: dropping boot 2's full frames from
  Q3.
- **A failed config `Open`** leaves the core running with the variant in
  `Session` alone
  (R33, the user's answer). Not chosen: a fatal error, or running silently.

## Components

### Documents

- **Job:** R1 (the first commit), R24, R25, R27.
- **Interface:** gui.md (R1); the README; `<SS>/docs/`; the toolkit's and
  the display's pages; `docs/README.md`; each earlier spec's `Now:
  system-settings R<n>` lines and change log rows, in the commit of the
  part each describes. Besides R27's list, the design adds: display-core
  R43 (`Now: system-settings` Smoke test, its `cursor follows`, `relative
  move`, `typing` and `keyboard hotplug` places), scene-workers' Smoke
  test (`windows shown` lists System Settings between `One` and `Two`;
  `idle core` covers it), toolkit-demo R71 (`frame time at scale 2` starts
  and quits System Settings first), display-core R16 (no button's state
  left to damage), display-core's Out of scope line on the button (R22),
  display-core's user decision on the scene, scene-workers R46 (no card
  goes on) and scene-workers' assumption that keys go to the card's field,
  a row in display-core's design change log for `display-config-include`
  and the core's config client, and in config-service's design a `Now:
  system-settings` line on `sys/internal.h`'s "for the probe and the
  tests only" with a change log row: display's `test_stored_variant`
  also opens the library through `detail::Internal` (Boundary rules).

### Schemas: `<D>/protocol/`

- **Job:** the App interface's wire; R4, R7, R8's worker messages.
- **Interface:** `app.kdl` version 5 as the spec's App interface (`switch`
  node kind, `set-switch`, `flipped`, `set-variant`, `variant`,
  `environment`'s `theme`). `worker.kdl` version 5:

  | Message | From | Fields |
  | --- | --- | --- |
  | `start` | core | gains `theme`, true for a connection holding the theme right |
  | `variant` | core | gains `requested` (Approach) |
  | `set-variant` | worker | `variant` |

### Scene rules: `<D>/scene/`

- **Job:** the `switch` tree rules and role.
- **Interface:** `rules.h`: a `switch`'s parent rules are a field's;
  roles gain `switch`.
- **Entry points:** as now.

### Drawing and themes: `<D>/drawing/`, `<D>/themes/`

- **Job:** R20.
- **Interface:** `theme`'s required roles gain Theme additions;
  `themes/solibre.kdl` gains them.

### Scene worker core: `<W>/core/`

- **Job:** R8, R11 to R13, R31's worker side, the app side of R7.
- **Depends on:** as now.
- **Interface:**
  - `scene_tree`: the `switch` kind, its `SwitchProps` (`on`, `enabled`,
    the latest serial); `set-switch` with R13's `seen` check;
    `Flip(window, node) -> serial`, changing the committed and pending
    trees' `on`.
  - `layout`: a switch's `auto` width 40 and height 24 units.
  - `scene_draw`: the track and knob of R11, colours resolved by state as
    a button's are.
  - `motion`: `Animator` moves a switch's knob place and track colour over
    `motion.state`, eased out, when its `on` changes by a flip or a set.
  - `interaction`: a left click on an enabled switch, and Space pressed and
    released on a focused one (cancelled as a button's), give a flip
    effect (`Effects::flips`); hover and pressed as a button's; Space taken
    on a focused switch, Enter not; Tab reaches an enabled switch; a press
    leaves the focus.
  - `window_scene`: applies flips through `SceneTrees::Flip` and gives
    the outbox `flipped`.
  - `app_outbox`: keeps the newest `flipped` of each switch, and the
    newest `variant`.
  - `core_session`: `CoreHandshake::theme_right` from `start`.
  - `app_role`: `SetThemeRight`; `set-variant` becomes the core's
    `set-variant` from an app with the right, and is a protocol error
    otherwise; the core's `variant` becomes the app's only for an app with
    it.
  - `worker`: the variant the app knows; R8's `variant` before the first
    `environment` and after each change as Approach says; `environment`'s
    `theme`.
- **Entry points:** as now.

### Display core: `<C>/core/`

- **Job:** R2 to R10's model side; the theme right.
- **Interface:**
  - `variant_store.h` (new): `VariantStore`, a port: `Store(Variant)`.
  - `display_model`: made with the start's `Variant` and a
    `VariantStore &`; `OnStoredVariant(Variant)` (R3's late values, R6);
    a worker's `set-variant` to `SwitchVariant` and `Store` when it
    differs (R4); `start`'s `theme` from `AppState`; `Card()` removed.
  - `session`, `scene`: the card, its field and button removed; `Session`
    starts in the given variant and gains `SetVariant(Variant) -> bool`
    (changed), damaging the screen; `DrawScene` draws the opaque
    background alone (R9).
  - `text_field` (the core's): removed.
  - `router`: `ToCard` removed; with no focused window a key goes nowhere,
    and a press over no window focuses none and is otherwise dropped
    (R10).
  - `manifest`: `rights`, `theme` only, else `invalid rights`
    (`Manifest::theme_right`). `found_apps`: `FoundApp::theme_right`, the
    claim and the edition's root together. `apps`: `AppState::theme_right`,
    set when the core makes a found app's connection.
  - `workers`: `WorkerState` made with the theme right; `Check` gives
    `set-variant` from a worker without it as a protocol error.
- **Entry points:** as now, and `variant_store.h`.

### Display core edge: `<C>/sys/`, `display.cc`

- **Job:** R2, R3, R5's storing, R33.
- **Depends on:** the config library's `config.h`, in
  `sys/stored_variant.cc` alone; the rest as now.
- **Interface:** `sys/stored_variant.h` (new): `StoredVariant`, which
  implements `VariantStore` and hides the library's types behind its
  `Impl`: `Open() -> StoredVariant` (an `Open` the library refuses, which
  config-service allows only for a refused permission or limit, gives one
  that is current at once with `Current()` `light`, whose `Store` does
  nothing, has no descriptor to watch, and prints R33's line; `Session`
  alone then holds the variant in memory, as it always does);
  Now: config R3, R13: the refused `Open` gives an In-memory variant
  from `Config::OpenOrInMemory`, which keeps what `Store` is given;
  `AwaitFirst(std::chrono::steady_clock::time_point deadline)`; `Current() -> Variant`; `EventFd()`;
  `Dispatch(on_change)`, calling `on_change(Variant)` for each change from
  elsewhere; `Store` by an autosaved `Edit`. `display.cc` opens it first,
  awaits it before `RunOn` makes the model, and watches its descriptor.
- **Entry points:** `sys/stored_variant.h`.

### Toolkit: `<K>/`

- **Job:** R14, R15, R32, R26.
- **Depends on:** as now.
- **Interface:**
  - Public: `switch.h` (new): `Switch` as the spec's Toolkit API, its
    default look a `Row` of a `Label` and the `switch` node; `types.h`
    gains `Variant`; `error.h` gains `kNotPermitted`; `application.h`
    gains `CurrentVariant`, `OnVariant`, `SetVariant`; `toolkit.h`
    includes `switch.h`.
  - `core/node_state`, `core/dispatch`: a switch's latest serial and `on`;
    `flipped` to its node's event (R14).
  - `core/toolkit_core`: `Turn` skips each `flipped` that a later one of
    the same window and node follows in `Received::messages` (R32);
    `environment`'s `theme` and each `variant` kept for `Application`;
    `variant` handled before the first `environment`, so `Connect`
    returns knowing it (R15).
  - `core/desktop_port`: `SetVariant(Variant)`, queued for the turn's
    transaction as `OpenDocument` is, `kNotPermitted` without the right.
  - `core/looks`: the `Switch` default look; the role `switch`.
- **Entry points:** as now, and `switch.h`.

### System Settings: `<SS>/`

- **Job:** R16 to R19, R31's app side.
- **Depends on:** the toolkit's public API.
- **Interface:**
  - `settings_window`: `SettingsWindow(Application &, Say)`, the window of
    [Settings window](spec.md#settings-window) and its `Switch`, wired by
    R18; `Show()`, false when the display refuses the window.
  - `run_system_settings`: `RunSystemSettings(application, say) -> int`:
    connects (a connected application runs as it is), shows the window,
    sets `OnReopen` (R17), runs, and prints Messages' lines; `main.cc`
    gives it standard error.
- **Entry points:** `main.cc`; tests use `settings_window.h` and
  `run_system_settings.h`.

### Bundle files and icons

- **Job:** R16's manifest and icon, R21.
- **Interface:** `<SS>/manifest.kdl`, `<SS>/icons/system-settings.svg`.

### Build: the Makefile

- **Job:** R21, R22.
- **Interface:** the display core's kind compiles `sys/stored_variant.cc`
  with `<CF>`'s folder after its own and links `libconfig.a` before
  `libservicekit.a`, its stamp on the archive's digest, and the
  `display-sys` test kind does the same for `test_stored_variant`; System Settings
  linked to the toolkit's bundle folder, its stamp on the toolkit
  library's digest; its icon rule; `STAGE_EDITION` stages Edition layout;
  test kinds `system-settings` and `system-settings-render`;
  `update-references` runs the new render kinds and writes
  `settings-boxes.txt` (the switch's box in the Settings window).

### Smoke test: `scripts/smoke-*.sh`

- **Job:** R23, R30, R34, Q3.
- **Interface:** each row a step function, polling its pass condition by
  one deadline per send, as desktop's design says. Boot 1:
  - `cursor follows` moves to (1000, 560), and `relative move` matches
    the background at it: both clear of every window.
  - `button hover` and `button click` go; `typing` and `keyboard hotplug`
    type into `Two`'s field, focused since the start, matched in its box.
  - `settings start` (new, after `keyboard hotplug`): a click on System
    Settings' tile; within 30 seconds `core/apps` gives it running,
    focused, 1 window; then a drag of its title bar puts its content box
    at (840, 120), clear of `One` and `Two` wherever their rows move them.
  - `frame time`: its moves as now, then 10 clicks on System Settings'
    switch (by the record and `settings-boxes.txt`), then 10 on `Two`'s
    button in place of the top window's, so `Two` ends focused (R39).
  - `windows shown` lists `One`, `System Settings`, `Two`; `idle core`
    covers System Settings and its worker; `theme to a stopped app` as
    the spec says.
  Boot 2: `frame time at scale 2` and the rows' place as R34 says, so
  their full frames and the core's restart touch no earlier row, and
  `settings open` starts System Settings again, R34's Super+Q having
  quit it. The
  first rebuild entry that adds a row times a full run first; past 7
  minutes, the user is asked with the rows' seconds.

### Gates and tests

- **Job:** Testing, Boundary rules, Q1, Q2, Q4, Q5.
- **Interface:** `scripts/check`: the new rule; `CXX_FOLDERS` gains `<SS>`
  and its tests; `# No guide` for the manifest, SVG and PAM files.
  `scripts/audit`: version 5 seeds for the `app` and `worker` harnesses,
  `fuzz_manifest.cc`'s seeds gain `rights`, Mull subjects for the new
  and changed core files.

## Boundary types

- **Config to core:** the library's `VariantConfig` becomes the display's
  `Variant` in `sys/stored_variant`; no config type reaches `core/`.
- **App to worker:** `set-switch` and `set-variant` checked in
  `scene_tree` and `app_role`; `flipped` and `variant` leave through
  `AppOutbox`.
- **Worker to core:** `set-variant` checked in `WorkerState::Check`,
  then `DisplayModel` takes a `Variant`.
- **Worker to toolkit:** `flipped` becomes the switch's `bool`, `variant`
  the toolkit's `Variant`, in `core/`; apps see no protocol type.
- **Manifest to core:** `rights` becomes `Manifest::theme_right` in
  `manifest`, then `FoundApp::theme_right` with the root in `FindApps`.

## Flows

- **A flip** (R4, R5, R11, R12, R14, R18): a click → `Interaction` flip
  → `SceneTrees::Flip` (serial) → `Animator`, frame → `AppOutbox`
  `flipped` → the toolkit's `Turn` (latest of each switch) → `Dispatch` →
  `Switch::OnFlipped` → `SettingsWindow` → `SetVariant` → `DesktopPort` →
  `set-variant` → `AppRole` (right) → the core's `WorkerState::Check` →
  `DisplayModel::SwitchVariant` → `Session::SetVariant`, every worker's
  `variant` (`requested` for System Settings') → `VariantStore::Store` →
  the config's autosaved `Edit`.
- **Start** (R3): `RunDisplay` → `StoredVariant::Open` → helpers, fonts,
  screen → `AwaitFirst(open + 1 s)` → `DisplayModel(Current())` → the
  first frame, each worker's `theme` in it.
- **From elsewhere** (R3's late values, R6, R8): the config's descriptor →
  `Dispatch` → `OnStoredVariant` → `SwitchVariant` (no requester, nothing
  stored) → System Settings' worker sends its app `variant` → `OnVariant`
  → `SetOn`.
- **Hung** (R31, R32): flips go on in the worker; `AppOutbox` keeps the
  newest `flipped`; on resuming the toolkit handles it once.
- **Refused** (R7, R18): `SetVariant` without the right gives
  `kNotPermitted` → Messages' line, `SetOn(CurrentVariant() == kDark)`.

## State and concurrency

- **Core:** single-threaded. `Session` owns the current variant;
  `StoredVariant` owns the open config, used only from the loop's thread;
  `AppState` and `WorkerState` hold each connection's theme right.
- **Worker:** single-threaded. `SceneTrees` owns each switch's `on` and
  serial; the worker owns the variant its app knows.
- **Toolkit:** the thread of `Run` owns the variant, the theme flag and
  each switch's node state.
- **System Settings:** single-threaded; `SettingsWindow` owns its window.

## Errors

- **Worker:** a broken `switch` rule, a newer `seen`, or `set-variant`
  from an app without the right is a protocol error.
- **Core:** `set-variant` from a worker without the right is `worker <pid>:
  <problem>` and `SIGKILL` (scene-workers R35); `invalid rights` skips a
  bundle as desktop R6 says; the config library prints its own refusal
  (R5).
- **Toolkit:** `kNotPermitted`, `kNotConnected`.
- **System Settings:** Messages' lines in `run_system_settings` and
  `settings_window`.

## Dependencies

None new: the core links the project's own config library (static).
Guides: the brief's; KDL, SVG and PAM have none (Q5).

## Testing

- **Gate (native, sanitized, and again for coverage):**
  - `display-core`: `manifest` (`rights`), `found_apps` (the right from
    each root, a built-in id replaced from `/applications/`),
    `display_model` with a fake `VariantStore` (R4's same and differing
    variants, R6 storing nothing, `requested` to the sender alone, a
    `set-variant` from the desktop's, an unidentified and another app's
    worker each killed), `router` (R10), `session` (no card).
  - `display-sys`: `test_stored_variant`, `StoredVariant` against the
    config library opened at a test socket (`sys/internal.h`'s
    `detail::Internal`, Boundary rules) served by a scripted fake server:
    values in time, late, never (the defaults at the deadline), invalid
    (`light`), a missing socket then a server, a refused write (the
    library's line, then no change heard), a refused `Open` (R33's line,
    `light`, `Store` changing nothing outside).
    Now: config R5, R13: opened at the test socket through
    `Options::socket_path`, not `detail::Internal`; a refused `Open` gives
    an In-memory variant (`light`, then what `Store` kept) and R33's line.
  - `scene-rules`, `worker-core`: the rules; `scene_tree` (R13's `seen`),
    `interaction` (R12's click, Space, cancel, disabled, Tab, Enter not
    taken), `Animator` against a fake clock, `app_outbox` (newest
    `flipped` and `variant`), `app_role` and `worker` (R7, R8, a core
    restart in another variant); `worker-render`: `switch`.
  - `toolkit-core`, `toolkit-api`: R14, R15, R32 and `kNotPermitted`
    against a fake worker.
  - `system-settings`: R16 to R18 over the toolkit's `Connector` with a
    fake platform; `system-settings-render`: `settings window` and the
    run's lines. `display-render`: `background light` and `dark`;
    `desktop-render`: `desktop scale 2`.
  - bats: `edition_image.bats` (R21, R7's `rights`),
    `make_noop_build.bats` and `component_rebuilds.bats` (R22),
    `check_lines.bats` for the new rule.
- **Audit:** the harnesses (Q2), Mull and gcovr (Q1), the smoke test
  (R23, Q3).

## Traceability

| Id | Components |
| --- | --- |
| R1 | Documents |
| R2 | Display core edge (`stored_variant`) |
| R3 | Display core edge (`stored_variant`, `display.cc`), Display core (`display_model`) |
| R4 | Display core (`display_model`, `workers`), Scene worker core (`app_role`), Schemas |
| R5 | Display core (`display_model`), Display core edge (`stored_variant`) |
| R6 | Display core edge (`stored_variant`), Display core (`display_model`) |
| R7 | Display core (`manifest`, `found_apps`, `apps`, `workers`), Scene worker core (`app_role`, `core_session`), Schemas, Gates and tests |
| R8 | Scene worker core (`worker`, `app_role`, `app_outbox`), Display core (`display_model`), Schemas |
| R9 | Display core (`session`, `scene`) |
| R10 | Display core (`router`) |
| R11 | Scene worker core (`scene_draw`, `layout`, `motion`), Scene rules, Drawing and themes |
| R12 | Scene worker core (`interaction`, `window_scene`, `app_outbox`) |
| R13 | Scene worker core (`scene_tree`), Schemas |
| R14 | Toolkit |
| R15 | Toolkit |
| R16 | System Settings, Bundle files and icons, Build |
| R17 | System Settings (`run_system_settings`) |
| R18 | System Settings (`settings_window`), Toolkit |
| R19 | System Settings |
| R20 | Drawing and themes |
| R21 | Build, Bundle files and icons, Gates and tests |
| R22 | Build, Gates and tests |
| R23 | Smoke test, every component |
| R24 | Documents |
| R25 | Documents |
| R26 | Toolkit, Documents |
| R27 | Documents, Boundary rules |
| R28 | Gates and tests |
| R29 | Gates and tests, Build |
| R30 | Smoke test |
| R31 | Scene worker core (`interaction`, `app_outbox`), Toolkit |
| R32 | Toolkit (`toolkit_core`) |
| R33 | Display core edge (`stored_variant`) |
| R34 | Smoke test |
| Q1 | Gates and tests |
| Q2 | Gates and tests |
| Q3 | Smoke test |
| Q4 | Boundary rules |
| Q5 | Gates and tests |

## Boundary rules

Each is a `check-lines.sh` rule run by `scripts/check` unless it says
otherwise; the earlier rules stand. Each new or widened rule is written,
and seen to fail on a planted breach, before the code it covers.

- **Only the core's edge names the config library**
  (`display-config-include`, new): over `<D>/` and
  `src/services/org.solibre.display/tests/`, a quoted `config.h` include only in
  `display-core/sys/stored_variant.cc` and
  `display-core/sys/test_stored_variant.cc`, and `sys/internal.h` only in
  the test, the one client outside `<CF>` given the library's socket-path
  seam (config-service's design gains its `Now:` line, Documents);
  Now: build batch 2 also allows `sys/internal.h` in `stored_variant.cc`,
  behind `StoredVariant::OpenAt`, so the test reaches the production schema
  (spec Assumptions);
  `stored_variant.h` names none, so `core/` and `display.cc` see no
  config type.
  Now: config R5, R6, R13: `sys/internal.h` is allowed in neither file;
  both reach the library through `Options::socket_path` in `config.h`.
- **The display core names two scene headers** (`display-escape`):
  unchanged.
- **The toolkit's public headers are self-contained**
  (`toolkit-public-include`): over `switch.h`.
- **Apps use only the toolkit's public API** (`app-include`): over `<SS>`,
  every file and test as Text Editor's views; `<SS>` has no `core/` or
  `sys/`.
- **Each program speaks only its interfaces** (`program-protocol`):
  unchanged; System Settings names no `protocol/` header.
- **No Wayland or X11** (`no-foreign-display`): also over `<SS>`.
- **The worker opens no path** (`worker-sandboxed`): its allow-list is
  unchanged.
- **Links** (audit, `edition_image.bats`): `system-settings` `NEEDED`
  only `libc.so`, `libc++.so.1` and the toolkit; `display-core` and both
  helpers gain none.
- **The helpers stay small** (Q4): `helper sizes` at 2,000, unchanged.
- **No path literal:** the opengrep rule covers `<SS>`.
- Outside each component, code and the component's tests use only its
  entry points, as each component's Entry points line names.

## Change log

| Date | Components | Change | Why |
| --- | --- | --- | --- |
| 2026-12-10 | Boundary rules, Display core edge | `sys/internal.h` is also allowed in `stored_variant.cc`, behind `OpenAt` | build batch 2: the test must open the production schema at a test socket |
| 2026-12-13 | Toolkit | `Application::SetVariant` makes the theme-right check, giving `kNotPermitted`, and sets the variant `CurrentVariant()` gives; `DesktopPort::SetVariant` only queues the message | review round 1: architecture-reviewer 2, bug-reviewer 1: the display never sends the asker a `variant` |
| 2026-12-10 | Scene worker core | The worker keeps the variant its app was last told or asked for; a switch resolves its knob beside its track, and `Animator` gains `ShownPlace` | build batch 3: the design left how the knob moves and what R8 compares open |
| 2026-12-10 | Toolkit | `NodeState::Flip` keeps a switch's state and serial, `Dispatch` tells the node only a changed state, `Environment` gains `theme`, and `ToolkitCore::Turn` skips each flip a later one of the node follows | build batch 4: the design left where R14's comparison and R32's skipping live open |
| 2026-12-13 | Kind of software, Boundary rules | Paths moved by source-layout. Renamed by source-layout. | source-layout R14, R36. |
| 2026-12-20 | Display core edge, Testing, Boundary rules | `Now: config R5, R13` lines: `OpenAt` sets `Options::socket_path`, no `sys/internal.h`; `AwaitFirst` takes a time point; a refused `Open` is an In-memory variant | config R13, R19. |
