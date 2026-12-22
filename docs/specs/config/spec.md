# Spec: config

## Summary

Make the config library usable from a toolkit app with no adapter. The
library gains, as public API with no toolkit dependency, the wait every
client writes by hand (dispatch until synced or a deadline), an open that
never fails and falls back to an In-memory Config, a way to open at a
given socket for tests, and a helper that watches Configs on any event
loop offering a descriptor watch. Files and Text Editor watch each
Config's descriptor with `Application::Watch` through that helper instead
of dispatching on `Application::After` timers; Files' `ConfigDriver` is
deleted; the display core's `StoredVariant` keeps only its schema mapping.
Users see no change. Users of the result are app and service authors,
Files and Text Editor users, and the library's own tests and probe.

## Scope

**In scope:**

- The config library (`src/services/org.solibre.config/`): the synced
  wait, the fallback open, the socket seam, the loop watch helper, its
  tests, probe and docs.
- Files, Text Editor and the display core's `StoredVariant` moving onto
  them; Files' and Text Editor's configs on the toolkit's loop.
- The boundary rules and breach patches the change touches, and `Now:`
  lines in the specs it changes.

**Out of scope:**

- Step 3 of the shared-file-parts plan: moving `pins_config` and the
  `sidebar` schema into `org.solibre.file-chooser`, the file-operations
  library, `browse/` leaving Files, repointing Text Editor and
  Spreadsheet (whose windows keep showing no pinned folders).
  Now: pinned-folders R41: `pins_config` and the `sidebar` schema are
  deleted, so step 3 has no config edge for the pins to move; it moves
  Files' `pinned_places_store` and its client of the pinned-places service.
- Step 4 (adoption) and its sweep of every app.
- System Settings and the desktop, which don't link the config library.
- Config-service protocol, storage and reconnect changes; the probe beyond
  opening at a socket.
- The system-wide `EINTR` retry cleanup (gate-work), and Image Editor.
- A live update of remembered windows: the `windows` config matters only
  at Files' start.
- A live update of the pinned folders, and any change to who reads them:
  Files and Text Editor keep opening Files' `sidebar` config as now, and
  Files' sidebar keeps the pins it read at start. The later pinned-folders
  service vibe (after this one, before shared-file-parts step 3) gives the
  pins a service of their own, which brings the live update, since no app
  or service may read or edit another's config (user, 2026-12-20).
  Now: pinned-folders R36 to R39: the pins have a service of their own, and
  Files and Text Editor no longer open Files' `sidebar` config; the pinned
  folders update live in both.

  Now: file-libraries R8, R9: Files' `browse/` folder is gone. Its code is the
  file-operations and file-chooser libraries
  (`src/libraries/org.solibre.file-operations/` and
  `src/libraries/org.solibre.file-chooser/`), which Files, Text Editor and
  Spreadsheet name through entry-point headers only; read each `browse/` below
  as that library.

## Definitions

- **Config:** one open config, as config-service's Definitions say.
- **Synced wait:** the library's wait of R1.
- **Fallback open:** the library's open of R3, which gives an In-memory
  Config (glossary) when Open refuses.
- **Socket seam:** R5's public way to open at a given socket path.
- **Loop watch helper:** R20's library helper that watches Configs'
  descriptors on an event loop.
- **Config edge:** a client's class that holds a Config and its schema
  mapping: Files' `ConfigPins` (`sidebar`) and `ConfigWindows`
  (`windows`), and the display core's `StoredVariant` (`variant`).
  Now: pinned-folders R41: Files' `ConfigPins` is gone, so Files' config
  edge is `ConfigWindows` alone.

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

### The loop watch helper

- **R20:** The library gives a loop watch helper, naming no toolkit
  header, that works with any event loop type offering a watch of a
  descriptor with a handler. Given an app name, a list of configs (each a
  name, a descriptor and a dispatch) and a way to say a line, it watches
  each descriptor and calls that config's dispatch in every loop turn in
  which the descriptor is readable. It skips an In-memory Config, which
  has no descriptor, with no line and no watch made (R9); when the loop
  refuses a watch it says `<app>: cannot watch the <name> config` and
  watches the rest (R10). Destroying it ends every watch it made.
  Now: pinned-folders R30: the helper also watches a Pins client's
  descriptor, unchanged.

### Apps on the toolkit's loop

- **R8:** Files watches its `sidebar` and `windows` Configs, and Text
  Editor its `sidebar` Config, with `Application::Watch` through the loop
  watch helper (R20) from just after
  `Connect` until `Run` returns, and dispatches each in every event-loop
  turn in which its descriptor is readable. No `Application::After` timer
  drives a config dispatch: `FilesMain`'s `Edited` and `Dispatch`, the
  constants `kFirstDispatchMs` and `kMostDispatchMs`, and the `pump`
  parameters of `RunFiles`, `FilesMain` and `RunTextEditor` are gone. An
  edit therefore reaches the service by config-service R9's timing alone.
  Now: pinned-folders R38, R39: Files watches `windows` and a Pins client
  named `pinned-places`, and Text Editor a Pins client named
  `pinned-places`, through the same helper; neither opens a `sidebar` Config.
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
  Now: pinned-folders R38, R39: `<name>` is `pinned-places` or `windows`; a
  refused Pins client is dispatched in Files by its synced wait after `Run`
  returns, and in Text Editor never again.
- **R11:** Files opens `sidebar` and `windows` with the fallback open,
  lead text `files: cannot keep the <name> config: `, and before
  connecting runs the synced wait on both to one deadline 1 second after
  the opens; after `Run` returns it runs the synced wait on both to one
  deadline 1 second later. Text Editor opens `sidebar` with the fallback
  open and the same lead text, and runs no synced wait.
  Now: pinned-folders R38, R39: Files opens `windows` as above and its Pins
  client with lead `files: `, and runs the synced wait on both to the
  same deadlines; Text Editor opens its Pins client with lead `text-editor: `
  and runs no synced wait.
- **R12:** `browse/sys/config_driver.h` and
  `tests/browse/test_config_driver.cc` are deleted. `ConfigPins` and
  `ConfigWindows` hold a Config and use R1, R3 and R5 directly, keeping
  only their schema mapping, and their tests open at R5's seam. What the
  driver's tests covered (values in time, late values, a missing socket,
  a write sent and answered with the end-of-run wait waiting for the answer, a
  refused open kept in memory with its line) is covered by the library's
  tests or the two edges' tests. `kFilesApp` lives where both edges reach
  it without the driver.
  Now: pinned-folders R50: `kFilesApp` is gone; the two edges name
  `"org.solibre.files"` as a literal, which the gate's `config-app-id` rule
  requires of a config open.
  Now: pinned-folders R41: `ConfigPins` is deleted with its schema and
  tests; `ConfigWindows` alone holds a Config.
- **R13:** The display core's `StoredVariant` opens with the fallback
  open, lead text `display-core: cannot keep the variant: `, uses the
  synced wait for system-settings R3's first values, and keeps only its
  schema mapping and its variant calls: no wait loop, poll or fallback
  (`AwaitFirst`'s loop, `WaitReadable`, `Kept`) of its own. Its test opens
  at R5's seam. System-settings R2 to R6 and R33 hold as written; the
  core's own loop keeps watching the descriptor as it does now. Now:
  system-settings' Constraints: no exception; the core opens at a test
  socket through `config.h`'s public seam (config R6, R13).

### Pinned folders

- **R14:** Removed: the pinned folders live update moves to the later
  pinned-folders service vibe (user, 2026-12-20; Out of scope).
- **R15:** Removed: as R14.
- **R16:** Removed: as R14.

### Rules, docs and other specs

- **R17:** In `scripts/on-commit/1-rules/lib/check-lines.sh`, the rules
  `display-config-include` and `files-config-include` keep matching
  `internal.h`, and the files allowed to include it lose that allowance,
  so it is refused in every file they check. The rules also lose the
  allowed includes of `*/browse/sys/config_driver.h` and
  `windows_config.cc`'s allowance of the driver's header; Files' rule lets `config.h` into the
  files the design names and no others. Every breach patch in
  `scripts/breaches/` that names `sys/internal.h` outside the library or
  `config_driver.h` is updated or removed, and each rule this changes has
  a breach patch it refuses, so it still bites.
  Now: pinned-folders R50: a rule `config-app-id` also requires each
  config open's `.app` to be the file's own bundle id.
- **R18:** The library's docs (`src/services/org.solibre.config/docs/`:
  README, tutorial, how-to, reference, explanation) show an app wiring a
  Config to the toolkit's loop with the loop watch helper over
  `Application::Watch`, the synced wait at start and exit, the fallback
  open, and a test opening at a socket; the reference lists R1, R3, R5
  and R20's API. `docs/README.md` lists the task's decision record under
  Decisions and `config` under Specs.
- **R19:** Each requirement this spec changes elsewhere gains its `Now:`
  line, as written above, and a change log row in that spec:
  config-service R14, R15 and R74 and its C++ API section (R1, R3, R5 and
  R20's additions), system-settings' Constraints and its Assumptions on
  the `OpenAt` seam through `sys/internal.h` and on `AwaitFirst`'s
  millisecond deadline, toolkit-parts R17 (the borrowed `int` form of
  `Watch`), and any other the design changes. The designs that name
  `sys/internal.h` outside the library, `OpenAt`, `ConfigDriver` or the
  library's public surface gain a `Now:` line where they do:
  config-service design's interface ("no test hook": the socket seam is
  now its one public test seam), its `sys/internal.h` section and its
  `Now:` lines on the `OpenAt` seams; files-app design's `ConfigDriver`,
  `pump` and boundary-rule sections; and system-settings design's display
  core edge, display tests and boundary-rule entries.

## Interfaces

**Library, `config.h`** (names and exact shapes are the design's):

| Addition | Behavior |
| --- | --- |
| The synced wait, on a Config, with a deadline | R1, R2 |
| The fallback open, with a lead text | R3, R4 |
| The socket seam, for Open and the fallback open | R5 |
| The loop watch helper, generic over the event loop | R20 |

**Messages** (each one line on standard error):

| Text | When |
| --- | --- |
| `files: cannot keep the <name> config: <message>` | R11, Files' or Text Editor's open refused (unchanged). Now: pinned-folders R38, R39, R41: Files opens only `windows`, so `<name>` is `windows`, and Text Editor opens no config |
| `display-core: cannot keep the variant: <message>` | R13, the core's open refused (unchanged; system-settings Messages) |
| `<app>: cannot watch the <name> config` | R10, R20 |

`<message>` is the refusal's message (config-service's `Error::message`).

## Quality requirements

- **Q1:** The synced wait returns within 10 ms after `Synced()` becomes
  true, and within 10 ms after its deadline.
- **Q2:** An idle Files or Text Editor whose Configs are synced and to
  which the service sends nothing makes no config dispatch: over 5
  seconds, 0 Dispatch calls.
- **Q3:** Removed: as R14.
- **Q4:** Every existing test and smoke reference passes unchanged, except
  the tests R12 and R13 delete or move to R5's seam, the library's
  tests and the probe moved to it by R6, `test_stored_variant.cc`'s
  refused-open case, whose `Store` is now kept in memory (R4), and the calls R8's removed `pump`
  parameter changes: `test_files_main.cc`, `test_run_files.cc` and
  `test_run_text_editor.cc` drop the argument, and `test_files_main.cc`'s
  pump test is removed.

## Constraints

- C++23 without exceptions or RTTI, errors as `std::expected`; no threads
  (config-service R14, R59).
- The config library sits below the toolkit and may name no toolkit
  header (ADR 0026); the display core may name none either. Only two
  owned-descriptor classes may exist, the toolkit's `OwnedFd` and
  service-kit's internal `kit/unique_fd.h`, and a gate rule refuses a
  third (ADR 0026).
- `Application::Watch` takes a descriptor, owned as an `OwnedFd` or
  borrowed as an `int` that outlives the watch (the `int` form new in this
  task, ADR 0028), and refuses an unopened or already-watched descriptor
  (toolkit-parts R17).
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
- The Files and display waits keep today's 1-second deadlines.

## Open questions

None.

## Change log

| Date | Ids | Change | Why |
| --- | --- | --- | --- |
| 2026-12-20 | R17 | The rules keep matching `internal.h`; only the files allowed to include it lose that allowance | As first worded, dropping `internal` from the patterns would refuse it nowhere, against R6 (design) |
| 2026-12-20 | Q4 | Names the test changes R8's removed `pump` parameter forces as exceptions | R8 removes the parameter those tests pass, so they can't stay unchanged (design) |
| 2026-12-20 | R14, R15, R16, Q3, R18, R19, Summary, Scope, Definitions, Assumptions | Pinned folders live update removed, with its definitions, docs line, `Now:` lines on files-app R19 and R31 and assumptions; Out of scope names the later pinned-folders service vibe | User, 2026-12-20: no app or service reads or edits another's config, so the pins get their own service, which brings the live update |
| 2026-12-20 | R20, R8, R18, Summary, Interfaces | New: the library's loop watch helper, generic over the event loop, which Files and Text Editor use for R8 to R10 | User, 2026-12-20: the helper belongs in the config library below the toolkit, not in Files' `browse/` (design-1 architecture-reviewer 1) |
| 2026-12-20 | Constraints | `Application::Watch` takes an owned or a borrowed descriptor | The design adds the `int` form R9 and R19 allow (design-1 architecture-reviewer 3) |
| 2026-12-20 | R19 | Adds config-service spec's C++ API section and design's "no test hook", and system-settings spec's Assumptions and design entries, to the `Now:` lines | Those documents fix the API and seams this task changes (design-1 project-docs-reviewer 1, 2) |
| 2026-12-20 | R18 | `docs/README.md` lists ADR 0028 and the `config` specs | It indexes every record and spec (design-1 project-docs-reviewer 3) |
| 2026-12-20 | R19, Constraints | R19 names toolkit-parts R17's `Now:` line outright; Constraints say the `int` form of `Watch` is new in this task | The form is decided, so the line isn't optional (spec-4 spec-reviewer 1) |
| 2026-12-20 | Q4 | Names `test_stored_variant.cc`'s refused-open case, whose `Store` is now kept in memory, as an exception | R4's In-memory Config keeps Edits, so that assertion changes with R33 (rebuild-1 spec-reviewer 5) |
| 2026-12-21 | R12, R17 | `Now:` lines for pinned-folders R50: `kFilesApp` is gone and a config open names its own bundle's app id | pinned-folders build 1 (R47) |
| 2026-12-21 | Out of scope, Definitions, R8, R10, R11, R12, R20, Messages | `Now:` lines for pinned-folders R36 to R41: the pins move to the pinned-places service, `ConfigPins` and the `sidebar` config are deleted, and both apps watch a Pins client named `pinned-places` | pinned-folders build 3 (R47) |
| 2026-12-22 | Summary, R12 | A `Now: file-libraries R8, R9` line: Files' `browse/` is the file-operations and file-chooser libraries | file-libraries R27 (build batch 5, entry 5.4) |
