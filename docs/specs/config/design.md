# Design: config

## Kind of software

Three kinds, each with its guide: the config library is a library
([Libraries](libraries.md): a small public surface, no dependency on
anything above it); Files and Text Editor are desktop apps
([Desktop applications](desktop-applications.md): a pure core, toolkit
views, system edges); the display core is an OS component
([OS components](os-components.md): its own event loop). The existing
layering of each bundle stands; this task moves code between them and
adds no layer.

## Approach

The library's `Config<T>` gains the three things every client wrote by
hand: `AwaitSynced(deadline)` (R1, R2), `OpenOrInMemory(options, schema,
lead)` (R3, R4), and an `Options::socket_path` field that both opens honor
(R5). The In-memory Config is the same `Config<T>` over a session with no
engine, so callers hold one type and need no `optional`. `ConfigDriver`
goes; Files' two Config edges and the display core's `StoredVariant` hold a
`Config<T>` and delegate to those calls.

On the toolkit's loop, the Config's descriptor is watched with a new
`Application::Watch(int, handler)`, which borrows a descriptor another
owns (ADR 0028). The library's new header `config_watch.h` gives
`ConfigWatches<Loop>` (R20), a template over any loop type whose
`Watch(int, handler)` gives a watch handle, so the library names no
toolkit header (ADR 0026): it watches a list of configs and says the R10
line on a refusal. Files' `RunFiles` and Text Editor's `RunTextEditor`
make a `ConfigWatches<toolkit::Application>` just after `Connect`. The
pump and the backoff timers go. Who reads the pins, and when, is
unchanged (spec Out of scope).

Alternatives considered:

- **A `Config<T>::OpenAt(socket, ...)` pair of opens** instead of an
  `Options` field: two more statics, the fallback open needing an `At`
  form too; the field serves both (R5).
- **A separate `InMemoryConfig<T>` type:** every client would need a
  variant or an interface over the two, which is the second copy R7
  forbids.
- **The watch inside the Config edges:** the edges are in `sys/`, which may
  not name the toolkit, and the display core's edge has no toolkit at all.
- **The helper in Files' `browse/`:** it is config wiring every app will
  want, not browsing, and step 3 would have to move it (user,
  2026-12-20).
- **The helper taking a `Config<T>`:** every caller would then include
  `config.h`, which only the Config edges may; it takes the descriptor and
  a dispatch callable instead.

  Now: file-libraries R8, R9: Files' `browse/` folder is gone. Its code is the
  file-operations and file-chooser libraries
  (`src/libraries/org.solibre.file-operations/` and
  `src/libraries/org.solibre.file-chooser/`), which Files, Text Editor and
  Spreadsheet name through entry-point headers only; read each `browse/` below
  as that library.

## Components

### Config library (`src/services/org.solibre.config/`)

- **Job:** R1 to R7 and R20: the synced wait, the fallback open, the
  socket seam and the loop watch helper, each implemented once.
- **Depends on:** its own `core/`, service-kit (`kit/`), standard and
  system headers; never the toolkit (ADR 0026).
- **Interface** (`config.h`, additions only):
  - `Options::socket_path` (`std::string_view`, default empty): empty is
    the service's own socket; otherwise `Open` and `OpenOrInMemory`
    connect there (R5). A path that can't be connected to is an
    unreachable service, as `Engine::Connect` treats it now.
  - `static Config<T> Config<T>::OpenOrInMemory(const Options &, const
    Schema<T> &, std::string_view lead)`: R3. On a refusal it writes
    `lead`, the error's message and `\n` in one `write(2)` to standard
    error and gives an In-memory Config (R4).
  - `void Config<T>::AwaitSynced(std::chrono::steady_clock::time_point
    deadline)`: R1, R2. The loop is in the template (so `Dispatch` calls
    the listeners): dispatch, then while not synced, block until readable
    or the deadline.
  - `detail::Session` gains `static Session OpenOrInMemory(schema,
    options, lead)` and `bool Block(time_point deadline)` (false once the
    deadline has passed, or when there is no descriptor); `OpenAt` goes,
    `Open` reads `options.socket_path`.
  - `detail::Internal` loses `Open`; keeps `Tree`, `Read`, `Write` (R6).
- **Interface** (`config_watch.h`, new, header only, standard headers
  alone; it names neither `config.h` nor the toolkit):
  - `struct WatchedConfig { std::string_view name; int descriptor;
    std::function<void()> dispatch; }`: a config's name for the line, its
    descriptor (-1 for an In-memory Config), and its dispatch.
  - `concept EventLoop<L>`: `l.Watch(int, std::function<void()>)` gives a
    result with `has_value()` whose value is a move-constructible handle
    that ends the watch when destroyed (the toolkit's `Application` with
    `std::expected<DescriptorWatch, Error>` is one).
  - `template <EventLoop L> class ConfigWatches`: `ConfigWatches(L &,
    std::string_view app, std::span<const WatchedConfig>,
    std::function<void(const std::string &)> say)` watches each config
    with a descriptor, its handler calling `dispatch` (R8); a config with
    -1 is skipped with no line (R9); a refused watch says `<app>: cannot
    watch the <name> config` (R10) and the rest are watched. It keeps the
    handles; destroying it ends the watches. Move-only. `say` takes the
    toolkit's `Say` as it is.
- **Inside:** `Session::Impl` holds either an `Engine` or, for an
  In-memory Config, a `ClientSession` that is never connected: `Edit`,
  `Save` and `Current` go to it (R7, R8, R10, R11 as config-service has
  them); `Synced` is true, `EventFd` is -1, `Dispatch` does nothing and
  destruction sends nothing. `Engine` gains `Block(deadline)`: one `poll`
  of its epoll descriptor with the time left, retried on `EINTR` with the
  time recomputed (R1).
- **Entry points:** `config.h` and `config_watch.h` for apps and
  services; `sys/internal.h` for the library's own tests and
  `config-probe` alone. The display core keeps its own watch on its own
  loop (R13) and doesn't use `config_watch.h`.

### Toolkit `Application::Watch` (`src/libraries/org.solibre.toolkit/`)

- **Job:** watch a descriptor the app doesn't own (ADR 0028).
- **Depends on:** unchanged.
- **Interface:** `std::expected<DescriptorWatch, Error> Watch(int
  descriptor, std::function<void()> on_readable)`, with toolkit-parts
  R17's behavior and errors; the descriptor's owner keeps it open until
  the watch is destroyed. `Watch(const OwnedFd &, ...)` calls it.
  `descriptor_watch.h`'s comment says the descriptor's owner, not the
  `OwnedFd`, holds it.
- **Entry points:** `<solibre/toolkit/application.h>`, as now.

### Config edges: `ConfigPins` (`browse/sys/pins_config.*`), `ConfigWindows` (`sys/windows_config.*`)

- **Job:** R11, R12: each holds a `Config<T>` and its schema mapping.
- **Depends on:** `config.h`, `browse/core/files_ports.h` (and
  `core/system_ports.h` for `ConfigWindows`).
- **Interface:** `Open()` (fallback open, lead `files: cannot keep the
  <name> config: `); `OpenAt(socket_path)` (the same with
  `Options::socket_path`, for tests); the port's `Pinned`/`Store` or
  `Load`/`Store`; `Dispatch()`, `Synced()`, `int EventFd() const`, and
  `AwaitSynced(std::chrono::steady_clock::time_point)`, each a one-line
  delegation. `NowMs`, `AwaitFirst` and `Flush` go.
- **Entry points:** `browse/sys/pins_config.h`, `sys/windows_config.h`.
  Now: pinned-folders R41: `ConfigPins` and `browse/sys/pins_config.*` are
  deleted; the Files edge is `ConfigWindows` (`sys/windows_config.*`) alone,
  and the pins are the `PinnedPlacesStore` edge over the pinned-places
  client library (`browse/sys/pinned_places_store.*`).

### Ports (`browse/core/files_ports.h`)

- **Job:** R12.
- **Interface:** `inline constexpr std::string_view kFilesApp` moves to
  `files_ports.h`. `PinStore` is unchanged.
  Now: pinned-folders design: `kFilesApp` is gone, and the two edges name
  `"org.solibre.files"` as a literal.
  Now: pinned-folders R36, R39: `PinStore` becomes `Pinned()`, `Pin`,
  `Unpin`, `Follow`, `Drop` and `OnChanged`, over `PinRefusal`, so
  `FolderChooser::PinsChanged` comes back for the live Save and Open windows.
- **Entry points:** as now.

### Files' app (`files_main.*`, `run_files.*`, `main.cc`)

- **Job:** R8, R10, R11.
- **Interface:** `FilesMain(application, ports, mark)`: the `Pump`
  parameter, `Edited`, `Dispatch`, the delay fields and both constants go.
  `RunFiles(application, ports, std::span<const config::WatchedConfig>
  configs, say)` makes `config::ConfigWatches<toolkit::Application>` first
  in its start callback, with app `files`, and keeps it until it returns.
  `main.cc` opens both edges, waits both to one deadline
  (`steady_clock::now() + 1s`), passes `{"sidebar", pins.EventFd(),
  dispatch}` and `{"windows", ...}`, and after `RunFiles` waits both to a
  new 1-second deadline.
  Now: pinned-folders R38: `main.cc` opens `PinnedPlacesStore::Open("files: ")`
  and `ConfigWindows`, waits both as above, and passes `{"pinned-places",
  pins.EventFd(), dispatch}` in place of `{"sidebar", ...}`.

### Text Editor (`run_text_editor.*`, `main.cc`)

- **Job:** R8, R10, R11.
- **Interface:** `RunTextEditor(application, files, folders, pins,
  const config::WatchedConfig &sidebar, home, icons, memory, say)`: the
  `pump` goes; `PinsNow` reads `pins.Pinned()` alone, so a window takes
  the pins the Config holds when it opens, as now. Its start callback
  makes `ConfigWatches` for `sidebar`, with app `text-editor`. `main.cc`
  opens `ConfigPins::Open()` and runs no synced wait.
  Now: pinned-folders R39: the parameter is `pinned_places`, `main.cc` opens
  `PinnedPlacesStore::Open("text-editor: ")`, and `RunTextEditor` sets
  `pins.OnChanged` to `choosers.PinsChanged()`; it still runs no synced wait.

### Display core's `StoredVariant` (`display-core/sys/stored_variant.*`)

- **Job:** R13.
- **Interface:** holds a `Config<VariantConfig>` opened with
  `OpenOrInMemory`, lead `CannotKeepVariantMessage({})` (the message with
  no refusal, so the text stays in `core/messages.cc`); `OpenAt(socket)`
  sets `Options::socket_path`; `AwaitFirst(steady_clock::time_point)`
  calls `AwaitSynced`; `Current`, `EventFd`, `Dispatch`, `Store` delegate
  with no null case. `WaitReadable`, `Kept` and the loop go. `RunDisplay`
  takes the first-variant deadline as `steady_clock::now() + 1s` where it
  takes `started_at` now. `Core::Start` keeps its watch, skipping -1.

## Boundary types

- `Options` (with `socket_path`) and the lead text enter the library;
  `std::chrono::steady_clock::time_point` is the one deadline type at
  every wait, so no millisecond clock crosses a boundary.
- An `int` descriptor crosses from a Config edge to `WatchedConfig` and to
  `Application::Watch`, borrowed: only the Config closes it (R9).
- `std::function<void()>` carries a dispatch into `ConfigWatches`, and
  `std::function<void(const std::string &)>` the app's `Say`; pins cross
  as `std::vector<std::string>`, as now.

## Flows

- **Files' start (R11, R8):** `main` opens both edges (fallback open, R3),
  `AwaitSynced` both to one deadline (R1), `RunFiles` connects, makes
  `ConfigWatches` (R8, R9, R10), then `FilesMain::Start`.
- **Values from the service (R8):** the descriptor is readable, the
  toolkit calls the dispatch, and `Config::Dispatch` takes them in that
  turn; Text Editor's next window reads them.
- **An edit (R8):** `Pins::Add` stores through `ConfigPins::Store`,
  `Config::Edit` arms the library's merge timer (config-service R9), whose
  expiry makes the descriptor readable, and the watch dispatches it.
- **Files' end (R2, R11):** `Run` returns, `RunFiles` destroys `FilesMain`
  and the watches, then `main` runs `AwaitSynced`
  on both to a new deadline, which sends what is due and waits for the
  answers.
- **A refused open (R3, R4):** `Session::OpenOrInMemory` writes the line
  and makes the engine-less session; `EventFd` is -1, so `ConfigWatches`
  and `Core::Start` skip it.
- **The display (R13):** `RunDisplay` opens `StoredVariant`, `RunOn` calls
  `AwaitFirst` (R1), and the core's own loop watches the descriptor as now.

## State and concurrency

One thread, the event loop's, in every program (config-service R14, R59).
Each Config owns its values, its descriptors and its listeners; the edges
own their Config; `main` owns the edges, which outlive `RunFiles`,
`RunTextEditor` and every watch. `ConfigWatches` owns the watches.

## Errors

- The library: `Open` keeps `std::expected<Config, Error>`;
  `OpenOrInMemory` never fails, its one line being the only report;
  `AwaitSynced` returns nothing, the caller reading `Synced()` when it
  cares.
- `Application::Watch(int)` gives toolkit-parts R17's errors;
  `ConfigWatches` turns each into the R10 line through the app's `Say`
  and carries on.
- The edges and the apps add no error of their own.

## Dependencies

None new.

## Testing

- **Library** (`tests/sys/test_open_and_wait.cc`, new, against
  `tests/support/cxx/config_service.h`'s scripted service at
  `Options::socket_path`): R1 to R5 and Q1, taking over
  `test_config_driver.cc`'s cases (values in time, late values, a missing
  socket, a write answered with the end wait waiting for it, a refused
  open kept in memory with its line). R1's signal case interrupts the
  block with a `SIGALRM` whose handler does nothing. Q2's library half: a
  synced Config whose service sends nothing has a descriptor that is not
  readable over 5 seconds (the one long wait). `test_facade.cc`,
  `test_engine.cc`, `integration/test_service.cc` and `config-probe` move
  from `Internal::Open` to the field (R6, Q4).
- **Toolkit** (`tests/api/test_watch.cc`): the `int` form over a pipe,
  and its refusals.
- **Loop watch helper, library** (`tests/sys/test_config_watch.cc`, new,
  with a fake loop whose `Watch` records handlers and refuses on demand):
  R20: each handler calls its dispatch, -1 skipped with no watch and no
  line, a refusal giving the R10 line with the rest watched, destruction
  ending every watch.
- **Loop watch helper, on the toolkit** (Files'
  `tests/render/test_config_watch.cc`, new, on the loopback platform):
  `ConfigWatches<toolkit::Application>` over a pipe dispatched once per
  readable turn and never when idle (Q2's app half), a closed descriptor
  giving the R10 line through `Say`.
- **Edges:** `test_pins_config.cc` and `test_windows_config.cc` keep their
  cases, calling `AwaitSynced`; `test_stored_variant.cc` likewise.
- **Signature changes (Q4):** `test_files_main.cc`, `test_run_files.cc`
  and `test_run_text_editor.cc` drop the `pump` argument, and the pump
  test in `test_files_main.cc` goes with the pump (R8);
  `test_config_driver.cc` is deleted (R12).
- **Rules:** each changed rule bites on its breach patch (R17).

## Traceability

| Id | Components |
| --- | --- |
| R1 | Config library (`AwaitSynced`, `Session::Block`, `Engine::Block`) |
| R2 | Config library (`AwaitSynced` over the merge timer) |
| R3 | Config library (`OpenOrInMemory`) |
| R4 | Config library (engine-less session) |
| R5 | Config library (`Options::socket_path`) |
| R6 | Config library (`Internal` without `Open`), probe, library tests, boundary rules |
| R7 | Config library; Config edges; `StoredVariant`; `ConfigDriver` deleted |
| R8 | Toolkit `Watch(int)`; `ConfigWatches`; `RunFiles`; `FilesMain`; `RunTextEditor` |
| R9 | `ConfigWatches`; toolkit `Watch(int)`; ADR 0028 |
| R10 | `ConfigWatches`; `RunFiles`; `RunTextEditor` |
| R11 | Config edges; Files' `main.cc`; Text Editor's `main.cc` |
| R12 | Config edges; `files_ports.h` (`kFilesApp`); library tests |
| R13 | `StoredVariant`; `RunDisplay` |
| R14 | Removed |
| R15 | Removed |
| R16 | Removed |
| R17 | Boundary rules; breach patches; `gate.bash` |
| R18 | Library, toolkit, Files and Text Editor docs; `docs/README.md` |
| R19 | Specs and designs listed under Boundary rules' last item |
| R20 | Config library (`config_watch.h`: `ConfigWatches`, `EventLoop`) |
| Q1 | Config library (`Engine::Block`'s rounded-up timeout) |
| Q2 | `ConfigWatches`; Config library |
| Q3 | Removed |
| Q4 | Testing's signature changes |

## Boundary rules

In `scripts/on-commit/1-rules/lib/check-lines.sh`, each with a breach in
`scripts/breaches/` (R17):

- **`display-config-include`:** the pattern still matches `config.h` and
  `internal.h`; the allowance for `stored_variant.cc` and
  `test_stored_variant.cc` is `config.h` alone, so `sys/internal.h` is
  refused in every file of the display. Breach
  `display-config-include-internal.patch` now adds
  `#include "sys/internal.h"` to `stored_variant.cc`.
- **`files-config-include`:** the pattern is
  `(config|internal|config_watch)\.h`; the allowance is `config.h` in
  `browse/sys/pins_config.cc` and `sys/windows_config.cc` alone, and
  `config_watch.h` in Files' `run_files.*` and `main.cc`, Text Editor's
  `run_text_editor.*` and `main.cc`, and their tests
  `test_run_files.cc`, `test_run_text_editor.cc` and
  `test_config_watch.cc`; the driver's entries go. Breaches:
  `files-config-include-watch.patch` (new: `#include "config_watch.h"`
  in `files_main.cc`);
  `files-config-include-view.patch` (kept, its `Fails with:` line
  renamed); `files-config-include-core-driver.patch` replaced by
  `files-config-include-edge-internal.patch` (`#include
  "sys/internal.h"` in `pins_config.cc`) and
  `files-config-include-text-editor-main.patch` (`#include
  "sys/internal.h"` in Text Editor's `main.cc`, which `app-include` lets
  through as a `sys/` header). The gate's check is renamed `only the
  config edges name the config library`.
  Now: pinned-folders R41: `config.h` is allowed in `sys/windows_config.cc`
  alone, and the breach `files-config-include-edge-internal.patch` adds
  `#include "sys/internal.h"` to `windows_config.cc`.
- **`app-include` (`app_allowed`):** the `*/browse/sys/config_driver.h`
  case and `windows_config.cc`'s allowance go (its quoted no-folder form
  already lets `"config_watch.h"` through, which
  `files-config-include` narrows). Breach
  `app-include-files-sys-config-driver.patch` is replaced by
  `app-include-files-sys-browse-sys.patch` (`windows_config.cc` including
  `"browse/sys/pins_config.h"`); `app-include-text-editor-main-config-driver.patch`
  is removed with the header.
  Now: pinned-folders R41: the breach `app-include-files-sys-browse-sys.patch`
  includes `"browse/sys/pinned_places_store.h"`, and
  `files-config-include-text-editor-main.patch` names that header in its
  context.
- Nothing outside the config bundle includes `sys/internal.h`: within the
  display, Files and Text Editor by the two rules above; elsewhere no
  build includes the library's folder.
- The config library never names the toolkit (`toolkit-below`, as now).
  `gate.bash`'s `config_header` list gains `config_watch.h`, so
  `config-public-include` holds it to standard headers (no `config.h`, no
  toolkit) and `config-client-files` covers it; breach
  `config-public-include-watch-toolkit.patch` adds `#include
  <solibre/toolkit/application.h>` to it. `unique-fd-copies` is
  unchanged: no owned-descriptor class is added.
- Outside each component, code and its tests use only its entry points.
- R19's `Now:` lines and change log rows: config-service spec R14, R15,
  R74 and its C++ API section (`Options::socket_path`, `OpenOrInMemory`,
  `AwaitSynced`, `config_watch.h`); system-settings spec's Constraints and
  its Assumptions on the `OpenAt` seam through `internal.h` and on
  `AwaitFirst`'s millisecond deadline (now a `steady_clock::time_point`);
  toolkit-parts spec R17 (the `int` form); config-service design's
  interface (`Options::socket_path` is now the one public test seam, and
  `config_watch.h` joins `config.h`), its `sys/internal.h` section and
  `OpenAt` seams; files-app design's `ConfigDriver`, `pump` and
  boundary-rule sections; system-settings design's display core edge,
  Testing (`display-sys`) and Boundary rules entries (`internal.h` no
  longer allowed, `test_stored_variant`'s exception gone); toolkit-parts
  design's `Watch` line.
- `docs/README.md` gains `0028 Application::Watch also borrows a plain
  descriptor` under Decisions and `config` under Specs (R18).

## Change log

| Date | Components | Change | Why |
| --- | --- | --- | --- |
| 2026-12-20 | Ports; Files' app; Text Editor; Save and Open windows | `PinStore::OnChanged`, `Pins::Reload`, `PinsHeard`, `FolderChooser::PinsChanged` and their tests removed | Spec R14 to R16 removed (user, 2026-12-20); also answers design-1 architecture-reviewer 2 |
| 2026-12-20 | Config library; Config watches | `ConfigWatches` moves from Files' `browse/` into the library's `config_watch.h`, a template over the event loop; rules and tests follow | Spec R20 (user, 2026-12-20; design-1 architecture-reviewer 1) |
| 2026-12-20 | Boundary rules | `Now:` lines added for config-service's C++ API and "no test hook", and system-settings' spec Assumptions and design entries; `docs/README.md` entries | design-1 project-docs-reviewer 1 to 3 |
| 2026-12-20 | Config library; Config watches | `EventLoop` needs a move-constructible handle, not a movable one | Build batch 1: the toolkit's `DescriptorWatch` has no move assignment, and the helper needs only to move a handle into its list |
| 2026-12-20 | Kind of software | "desktop apps" | Glossary's App entry (design-1 project-docs-reviewer 4) |
| 2026-12-21 | Ports | `kFilesApp` is gone (pinned-folders R50) | pinned-folders build 1 |
| 2026-12-21 | Config edges, Boundary rules | `Now:` lines for pinned-folders R41: `ConfigPins` is deleted, `files-config-include` allows `config.h` in `windows_config.cc` alone, and its breaches use `windows_config.cc` and `pinned_places_store.h` | pinned-folders build 3 (R47) |
| 2026-12-22 | The helper, Config edges, Ports, Boundary rules | A `Now: file-libraries R8, R9` line: Files' `browse/` is the file-operations and file-chooser libraries | file-libraries R27 (build batch 5, entry 5.4) |
