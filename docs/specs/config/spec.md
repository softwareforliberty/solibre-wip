# Spec: config

## Summary

Make the config library usable from a toolkit app with no adapter. The
library gains, as public API with no toolkit dependency, the wait every
client writes by hand (dispatch until synced or a deadline), an open that
never fails and falls back to an In-memory Config, and a way to open at a
given socket for tests. Files and Text Editor watch each Config's
descriptor with `Application::Watch` instead of dispatching on
`Application::After` timers; Files' `ConfigDriver` is deleted; the display
core's `StoredVariant` keeps only its schema mapping. The one change users
see: Files' sidebar, and an open Save or Open window of Text Editor,
follow the pinned folders as soon as they change elsewhere. Users of the
result are app and service authors, Files and Text Editor users, and the
library's own tests and probe.

## Scope

**In scope:**

- The config library (`src/services/org.solibre.config/`): the synced
  wait, the fallback open, the socket seam, its tests, probe and docs.
- Files, Text Editor and the display core's `StoredVariant` moving onto
  them; Files' and Text Editor's configs on the toolkit's loop.
- The live pins update (R14, R15).
- The boundary rules and breach patches the change touches, and `Now:`
  lines in the specs it changes.

**Out of scope:**

- Step 3 of the shared-file-parts plan: moving `pins_config` and the
  `sidebar` schema into `org.solibre.file-chooser`, the file-operations
  library, `browse/` leaving Files, repointing Text Editor and
  Spreadsheet (whose windows keep showing no pinned folders).
- Step 4 (adoption) and its sweep of every app.
- System Settings and the desktop, which don't link the config library.
- Config-service protocol, storage and reconnect changes; the probe beyond
  opening at a socket.
- The system-wide `EINTR` retry cleanup (gate-work), and Image Editor.
- A live update of remembered windows: the `windows` config matters only
  at Files' start.

## Definitions

- **Config:** one open config, as config-service's Definitions say.
- **Synced wait:** the library's wait of R1.
- **Fallback open:** the library's open of R3, which gives an In-memory
  Config (glossary) when Open refuses.
- **Socket seam:** R5's public way to open at a given socket path.
- **Config edge:** a client's class that holds a Config and its schema
  mapping: Files' `ConfigPins` (`sidebar`) and `ConfigWindows`
  (`windows`), and the display core's `StoredVariant` (`variant`).
- **Change from elsewhere:** a change event of config-service R13 on a
  Config: another client's write, a hand edit, values arriving after the
  open or a reconnect, a rejected key or a read that succeeds after failing.
- **Pins:** the `pinned` list of `org.solibre.files`'s `sidebar` config
  (files-app's Files config).

## Requirements

### The synced wait

- **R1:** The synced wait on a Config, given a deadline, calls Dispatch
  (and so the listeners) until `Synced()` is true or the deadline has
  passed, and then returns; between dispatches it blocks on the Config's
  descriptor alone, never past the deadline. Begun synced or past its
  deadline, it dispatches once and returns. A signal interrupting the
  block doesn't end the wait early. Now: config-service R14: the library
  also blocks in the synced wait.
- **R2:** The synced wait ends an app's run as well as starting it: begun
  with Edits sent and unanswered, or a merged send due (config-service
  R9), it sends what is due and returns once the service has answered
  every write, or at the deadline.

### The fallback open

- **R3:** The fallback open takes what Open takes and a lead text. When
  Open (config-service R4) would give a Config, it gives that Config.
  When Open would refuse, for any refusal, it writes to standard error,
  in one write, the lead text, the refusal's message and a newline, and
  gives an In-memory Config. It never fails.
- **R4:** An In-memory Config makes no connection and stores nothing.
  `Get()` serves the schema's defaults with its own Edits applied; Edit,
  Save and Reset apply in memory as config-service R7, R8, R10 and R11
  say, Edit returning the paths kept as R7 says; `Synced()` is always
  true; `EventFd()` gives -1; Dispatch does nothing and calls no
  listener; the synced wait returns at once; destroying it sends nothing.
  Now: config-service R14, R15: an In-memory Config has no descriptor,
  and a refused open served by the fallback open keeps values in memory.
  Now: config-service R74: an In-memory Config is always synced.

### The socket seam

- **R5:** `config.h` gives a public way to make both Open and the fallback
  open connect to a given socket path instead of the service's own, and
  they then behave as config-service R4 to R18 and R74 to R76 say. A path
  that can't be connected to, for any reason, is an unreachable service
  (config-service R5, R15, R16).
- **R6:** No file outside `src/services/org.solibre.config/` includes
  `sys/internal.h`. `detail::Internal` gives no open; the library's tests
  and `config-probe` open at a socket through R5's seam, and keep
  `sys/internal.h` for `Tree`, `Read` and `Write` alone.
- **R7:** The tree holds one implementation each of the synced wait, the
  fallback open and opening at a socket path: no file outside
  `src/services/org.solibre.config/` polls a Config's descriptor, loops
  on Dispatch until a deadline or synced, or keeps a second copy of a
  Config's values for a refused open.

### Apps on the toolkit's loop

- **R8:** Files watches its `sidebar` and `windows` Configs, and Text
  Editor its `sidebar` Config, with `Application::Watch` from just after
  `Connect` until `Run` returns, and dispatches each in every event-loop
  turn in which its descriptor is readable. No `Application::After` timer
  drives a config dispatch: `FilesMain`'s `Edited` and `Dispatch`, the
  constants `kFirstDispatchMs` and `kMostDispatchMs`, and the `pump`
  parameters of `RunFiles`, `FilesMain` and `RunTextEditor` are gone. An
  edit therefore reaches the service by config-service R9's timing alone.
- **R9:** Watching a Config duplicates no descriptor, and no descriptor a
  Config owns is closed except by that Config; each watch is destroyed
  before its Config. An In-memory Config is watched with no error and no
  toolkit watch made. The toolkit keeps toolkit-parts R59's one public
  owned-descriptor class.
- **R10:** When `Application::Watch` refuses a Config's descriptor
  (toolkit-parts R17's errors), the app says `<app>: cannot watch the
  <name> config` through its `Say`, where `<app>` is `files` or
  `text-editor` and `<name>` is `sidebar` or `windows`, and runs on. Files'
  Config is then dispatched only by its synced wait after `Run` returns
  (R11); Text Editor's is never dispatched again.
- **R11:** Files opens `sidebar` and `windows` with the fallback open,
  lead text `files: cannot keep the <name> config: `, and before
  connecting runs the synced wait on both to one deadline 1 second after
  the opens; after `Run` returns it runs the synced wait on both to one
  deadline 1 second later. Text Editor opens `sidebar` with the fallback
  open and the same lead text, and runs no synced wait.
- **R12:** `browse/sys/config_driver.h` and
  `tests/browse/test_config_driver.cc` are deleted. `ConfigPins` and
  `ConfigWindows` hold a Config and use R1, R3 and R5 directly, keeping
  only their schema mapping, and their tests open at R5's seam. What the
  driver's tests covered (values in time, late values, a missing socket,
  a write sent and answered with the end-of-run wait waiting for the answer, a
  refused open kept in memory with its line) is covered by the library's
  tests or the two edges' tests. `kFilesApp` lives where both edges reach
  it without the driver.
- **R13:** The display core's `StoredVariant` opens with the fallback
  open, lead text `display-core: cannot keep the variant: `, uses the
  synced wait for system-settings R3's first values, and keeps only its
  schema mapping and its variant calls: no wait loop, poll or fallback
  (`AwaitFirst`'s loop, `WaitReadable`, `Kept`) of its own. Its test opens
  at R5's seam. System-settings R2 to R6 and R33 hold as written; the
  core's own loop keeps watching the descriptor as it does now. Now:
  system-settings' Constraints: no exception; the core opens at a test
  socket through `config.h`'s public seam (config R6, R13).

### Pinned folders follow changes from elsewhere

- **R14:** While Files runs, each change from elsewhere (Definitions) to
  the pins makes every Files window's sidebar
  show the pins as the Config then holds them, in its order, before the
  event-loop turn that dispatched it ends. Add to Sidebar and Remove from
  Sidebar are enabled by files-app R19's rules on the new list, and Files'
  next pins edit starts from it. Each window's shown folder, list,
  selection, filter and history stay as they were, a window showing a
  folder no longer pinned included. Pins from elsewhere are shown as at
  Files' start, unfiltered by R19's rules. Now: files-app R19: every Files
  window's sidebar also follows a change made elsewhere at once (config
  R14).
- **R15:** While a Text Editor Save or Open window is open, each change
  from elsewhere to the pins makes its sidebar show the pins as R14 says,
  its shown folder, list, selection and name field staying as they were.
  A window opened later shows the pins the Config holds when it opens.
  Now: files-app R31: an open window's pinned folders follow a change
  made elsewhere at once (config R15).
- **R16:** A native test covers R14 and R15 with two Configs of `sidebar`
  at one config service, scripted or real: a pin added and a pin removed
  through one reach Files' sidebars, and an open Save or Open window's,
  through the other. The smoke test gains no step for it, and no
  reference is retaken (user, 2026-12-20).

### Rules, docs and other specs

- **R17:** The boundary rules in
  `scripts/on-commit/1-rules/lib/check-lines.sh` lose `internal` from
  `display-config-include` and `files-config-include`, the allowed
  includes of `*/browse/sys/config_driver.h`, and `windows_config.cc`'s
  allowance of the driver's header; Files' rule lets `config.h` into the
  files the design names and no others. Every breach patch in
  `scripts/breaches/` that names `sys/internal.h` outside the library or
  `config_driver.h` is updated or removed, and each rule this changes has
  a breach patch it refuses, so it still bites.
- **R18:** The library's docs (`src/services/org.solibre.config/docs/`:
  README, tutorial, how-to, reference, explanation) show an app wiring a
  Config to the toolkit's loop with `Application::Watch` and Dispatch, the
  synced wait at start and exit, the fallback open, and a test opening at
  a socket; the reference lists R1, R3 and R5's API. Files' and Text
  Editor's docs say the pinned folders follow changes from elsewhere at
  once.
- **R19:** Each requirement this spec changes elsewhere gains its `Now:`
  line, as written above, and a change log row in that spec:
  config-service R14, R15 and R74, files-app R19 and R31, system-settings'
  Constraints, and any other the
  design changes, such as toolkit-parts R17 if `Watch` gains a form. The
  designs that name `sys/internal.h` outside the library, `OpenAt` or
  `ConfigDriver` gain a `Now:` line where they do: config-service
  design's `sys/internal.h` section and its `Now:` lines on the `OpenAt`
  seams, and files-app design's `ConfigDriver`, `pump` and boundary-rule
  sections.

## Interfaces

**Library, `config.h`** (names and exact shapes are the design's):

| Addition | Behavior |
| --- | --- |
| The synced wait, on a Config, with a deadline | R1, R2 |
| The fallback open, with a lead text | R3, R4 |
| The socket seam, for Open and the fallback open | R5 |

**Messages** (each one line on standard error):

| Text | When |
| --- | --- |
| `files: cannot keep the <name> config: <message>` | R11, Files' or Text Editor's open refused (unchanged) |
| `display-core: cannot keep the variant: <message>` | R13, the core's open refused (unchanged; system-settings Messages) |
| `<app>: cannot watch the <name> config` | R10 |

`<message>` is the refusal's message (config-service's `Error::message`).

## Quality requirements

- **Q1:** The synced wait returns within 10 ms after `Synced()` becomes
  true, and within 10 ms after its deadline.
- **Q2:** An idle Files or Text Editor whose Configs are synced and to
  which the service sends nothing makes no config dispatch: over 5
  seconds, 0 Dispatch calls.
- **Q3:** With the service running, a pin added or removed through another
  Config shows in Files' sidebars and an open Save or Open window's
  within 1 second of that write.
- **Q4:** Every existing test and smoke reference passes unchanged, except
  the tests R12 and R13 delete or move to R5's seam, and the library's
  tests and the probe moved to it by R6.

## Constraints

- C++23 without exceptions or RTTI, errors as `std::expected`; no threads
  (config-service R14, R59).
- The config library sits below the toolkit and may name no toolkit
  header (ADR 0026); the display core may name none either. Only two
  owned-descriptor classes may exist, the toolkit's `OwnedFd` and
  service-kit's internal `kit/unique_fd.h`, and a gate rule refuses a
  third (ADR 0026).
- `Application::Watch` takes `const OwnedFd &` and refuses an unopened or
  already-watched descriptor (toolkit-parts R17).
- Boundary rules are enforced by `check-lines.sh` with a breach patch per
  rule; tests name ids as `Covers: config Rn`.
- Component docs live in the bundle's `docs/`; American spelling;
  "service", never server or daemon, in new prose.

## Assumptions

- Text Editor's refused-open line keeps its `files: ` lead, as
  `ConfigDriver` prints it today: the brief allows no other behavior change.
- The display core already watches `StoredVariant`'s descriptor on its own
  loop (`display-core/display.cc`, `Core::Start`), so it gains no watch.
- A socket path the library can't connect to counts as an unreachable
  service, as `Engine::Connect` (`sys/engine.cc`) treats any connect
  failure today.
- The brief's example of a folder "pinned in Text Editor's Open window"
  can't happen: Text Editor's windows only read the pins and Files is
  their only writer (files-app design). R14 and R15 cover the cases that
  can: Files following hand edits, other writers and late values, and
  Text Editor's open windows following Files.
- Today Files reads the pins once at start, so late values never reached
  its sidebar and its next pins edit overwrote them; R14 ends that.
- The Files and display waits keep today's 1-second deadlines.

## Open questions

None.

## Change log

| Date | Ids | Change | Why |
| --- | --- | --- | --- |
