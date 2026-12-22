# Design: pinned-folders

## Kind of software

- **OS components** (the OS components guide), for the pinned-places
  service: a pure core, thin edges and one event loop, unprivileged and
  sandboxed, built as the config service is (config-service design).
- **Libraries** (the libraries guide), for the client library: one public
  header, the engine behind a pimpl, `std::expected` for refusals, no
  thread and no signal handler.
- **Desktop applications** (the desktop applications guide), for Files and
  Text Editor: their pure core, toolkit views and system edges stand; only
  the pins edge and the port change.
- **Build, test and gate tooling** as the config service's design keeps
  them, and C99 for init and the sandbox helper.

## Approach

The bundle `src/services/org.solibre.pinned-places/` (`<P>`) holds a pure
`core/` that both sides share: the pin path and list rules, written once,
which the service applies to answer requests (R1 to R4, R9) and the client
applies to show requests at once (R27, R28); the conversion to and from the
protocol codec that `tools/protogen` generates from `<P>/protocol/pins.kdl`
(R18); and the client's session logic, as config's `ClientSession` is. The
service's decisions live in `service/core/` (a `Hub` of connections and a
`Keeper` that owns the list), its edges in `service/sys/`: the config
library, the socket and the loop. The client library's edges live in
`sys/`, an `Engine` that owns one `epoll` descriptor as config's does.

Files' `PinStore` port changes from "store this whole list" to the four
requests and a change listener; `PinnedPlacesStore`, a Files edge in
`browse/sys/`, implements it over a `Pins` client, and Text Editor builds
the same edge. Files' core keeps only the enabling rules of files-app R19.

The ownership rule is ADR 0029; R50's gate rule is its build-time check.

Alternatives considered:

- **Hand-written codec, as the config service has:** R18 and gui.md
  require the generator for a new parser of untrusted data.
- **Compiling the display's `shared/transport.cc` for the codec's types:**
  the generated codecs name `Incoming`, `Outgoing`, `DecodeError` and
  `EncodeError` from the display's `shared/transport.h`, which would make
  the bundle, and every app linking its library, depend on the display.
  Instead those four plain types, and nothing else, move to the service
  kit's new `kit/codec_types.h` (namespace `solibre::kit::codec`): the
  generated codec's input and output and its errors. `codec::Incoming` is
  what a decoder takes (bytes, descriptors, `truncated`,
  `other_control`); `kit::Incoming` in `kit/seqpacket.h` stays what a
  receive gives (no descriptors), and each edge turns one into the other.
  `kMaxDescriptors`, the display's own limit, stays in `transport.h`, which
  re-exports the four with `using` declarations, so display code is
  unchanged; and an interface's schema gains an optional `namespace` property
  (default `display`) that places its codec in
  `solibre::<namespace>::protocol::<interface>`.
- **The client replays whole lists, as a Config does:** two apps' changes
  would overwrite each other; requests are operations, and each is safe to
  replay (spec Assumptions).
- **Text Editor keeps reading pins only when a window opens:** R39 asks for
  the live sidebar, so `FolderChooser` regains a `PinsChanged()`.
- **The pinned-places uid as a special case beside the display's in the
  config service's `AccessPolicy`:** two system identities each limited to
  their own bundle are one rule, so the policy holds a list of them.

## Components

All C++ is C++23 without exceptions or RTTI, compiled with the gui
toolchain's flags. `<P>`'s files compile with `-I<P>`, `-I<K>` (the
service kit) and `-I$(PROTOGEN_OUT)`, and name another header by its folder
from the bundle root: `"core/…"`, `"sys/…"`, `"service/core/…"`,
`"service/sys/…"`, `"probe/core/…"`, `"probe/sys/…"`, `"kit/…"` and
`"protocol/pins.h"`. Namespace `solibre::pinned_places`.

### Codec: `<P>/protocol/pins.kdl`, `tools/protogen`, `kit/codec_types.h`

- **Job:** R14's messages, R15's decoding, R18, Q2.
- **Interface:** interface `pins`, `namespace="pinned-places"`, version 1,
  `max-size=32768`, sides `client` and `service`; a struct `pin` with a
  `path` string of 1 to 1,024 bytes; `welcome`, `done` and `changed` carry
  a `list` of `pin`, at most 16; `pin`, `unpin`, `drop` carry a path,
  `follow` two; `refused` carries an enum `refusal` (`unsupported-version`,
  `invalid-path`, `full`) and the list. `hello` is the generator's own.
  The generated `protocol/pins.{h,cc}` give `DecodeFromClient`,
  `DecodeFromService` and `Encode`.
- **Depends on:** `kit/codec_types.h`, `kit/unique_fd.h`. protogen's
  generated headers include `"kit/codec_types.h"` in place of
  `"shared/transport.h"`.
- **Entry points:** `protocol/pins.h`, named only by `core/wire.*`.

### Shared core: `<P>/core/` (pure)

- **Job:** the Definitions' pin path and list, R1 to R4 and R9's rules,
  R27 to R35's session logic.
- **Depends on:** the standard library; `wire.*` also on `protocol/pins.h`.
- **Interface:**
  - `pin_types.h`: `Refusal {kInvalidPath, kFull}`, `kMostPins = 16`,
    `kMostPinBytes = 1024`; the public header re-exports them.
  - `pin_list.h`: `IsPinPath(std::string_view)`; `Request`, a variant of
    `PinRequest {path}`, `UnpinRequest {path}`, `FollowRequest {from, to}`
    and `DropRequest {path}`; `Apply(const Request &, List &) ->
    std::expected<bool, Refusal>` (whether the list changed), the one
    implementation of R1 to R4; `Clean(values) -> {List, dropped}` (R9).
  - `wire.h`: `ServiceEvent`, a variant of `Welcome {version, list}`,
    `Answer {std::optional<Refusal> refused, list}` (`done` when none),
    `VersionRefused` and `Changed {list}`; `EncodeHello()`, `EncodeRequest(Request)`,
    `DecodeService(bytes, had_control)` for the client;
    `DecodeClient(bytes, had_control) -> ClientEvent` (`Hello {low, high}`
    or a `Request`), `EncodeWelcome`, `EncodeAnswer`, `EncodeChanged`,
    `EncodeRefusedVersion` for the service. The one place codec structs
    become core types; a decode failure is an error value.
  - `backoff.h`: `Backoff {first, cap}`, `Next()`, `Reset()`, a copy of
    config's `core/backoff.h` on purpose: both are pure layers that may
    include only standard headers and their own bundle's (the core include
    rules), while the service kit is an edge library of sockets and
    descriptors, so sharing it through the kit would breach both rules for
    a 20-line rule each bundle tests on its own.
  - `client_session.h`: `ClientSession(lead)`. Calls in: `Request(Request,
    now) -> std::expected<bool, Refusal>`, `Connected(now)`,
    `Received(ServiceEvent, now)`, `Lost(now)` (also for an undecodable
    message, R34), `Tick(now)`.
    Out: `Pinned()` (the base list with the unanswered requests applied in
    order, R27), `TakeSends()`, `TakeChange()` (the new list when `Pinned()`
    changed other than by `Request`, R29), `TakeLine()` (R32's line, once in
    its life), `WantsConnect()`, `Due()` (the reconnect, `Backoff {100 ms,
    2 s}`), `Synced()` (a list received on this connection and none
    unanswered, R31). On `Welcome` it resends every unanswered request
    (R33); each `Answer` replaces the base list and pops the oldest request.
- **Entry points:** each header; `pin_types.h` also through the public
  header.

### Client library: `<P>/pinned_places.h`, `<P>/sys/`

- **Job:** R25 to R35 for apps.
- **Depends on:** the public header on the standard library and
  `core/pin_types.h`; `sys/` on `core/`, `kit/`, libc and the kernel's UAPI.
- **Interface:** the API below, in `pinned_places.h`. `sys/pins.cc` defines
  it over `sys/engine.{h,cc}`: the `Engine` owns the socket
  (`kit::Connect`, non-blocking), a `timerfd`, the `epoll` that is
  `EventFd()`, and the `ClientSession`. `Dispatch()` takes `epoll_wait` with
  a zero timeout, reads every packet, fires the timer, connects when due,
  and sends until `EAGAIN`, keeping the rest for `EPOLLOUT`; it writes
  `TakeLine()` in one `write(2)` and calls the listeners with each
  `TakeChange()`. `Block(deadline)` polls the `epoll` with the time left,
  retried on `EINTR`. When the `epoll` or `timerfd` can't be made the
  client lives in memory: `EventFd()` is -1, the line is written at open,
  and it never connects (spec R30). Destruction closes without waiting
  (R35).
- **Entry points:** `pinned_places.h` alone; the library's own tests also
  use `core/`.
- **Build:** `libpinnedplaces.a` from `core/*.cc`, `sys/*.cc` and the
  generated `pins.cc`, by wildcard. An app links it, then `libservicekit.a`.

#### API

```cpp
namespace solibre::pinned_places {
// Refusal {kInvalidPath, kFull}, kMostPins and kMostPinBytes, from core/.
struct Options {
  std::string_view socket_path;  // empty: the service's own socket
};
class Pins {
 public:
  [[nodiscard]] static Pins Open(std::string_view lead,
                                 const Options &options = {});      // R26
  Pins(Pins &&) noexcept;  Pins &operator=(Pins &&) noexcept;  ~Pins();
  [[nodiscard]] const std::vector<std::string> &Pinned() const;     // R27
  [[nodiscard]] std::expected<bool, Refusal> Pin(std::string_view path);
  [[nodiscard]] std::expected<bool, Refusal> Unpin(std::string_view path);
  [[nodiscard]] std::expected<bool, Refusal> Follow(std::string_view from,
                                                    std::string_view to);
  [[nodiscard]] std::expected<bool, Refusal> Drop(std::string_view path);
  void OnChange(std::function<void(const std::vector<std::string> &)>);
  [[nodiscard]] int EventFd() const;                                // R30
  void Dispatch();
  [[nodiscard]] bool Synced() const;                                // R31
  void AwaitSynced(std::chrono::steady_clock::time_point deadline);
};
}
```

The four requests are R28's; `OnChange` adds a listener, called in the
order added, inside `Dispatch` only (R29). Copying is deleted.

### Service core: `<P>/service/core/` (pure)

- **Job:** R1 to R11's decisions, R13 to R17, R5, R6, Limits.
- **Depends on:** `core/` and the standard library.
- **Interface:**
  - `ports.h`: `Uid`, `ConnId`, `Packet {bytes, truncated, had_control}`,
    `Log {Line(text)}`, `ListStore {Store(const List &)}`.
  - `keeper.h`: `Keeper(ListStore &, Log &)` owns the list. `Load(values)`
    (R8, R9 on the first sync); `Apply(Request) -> {std::expected<bool,
    Refusal>, list}`, storing on a change (R7); `Stored(values) ->
    std::optional<List>` (R10: cleans, stores and logs when it dropped,
    gives the list when it differs).
  - `outbox.h`: `Outbox`, a connection's held packets: a `changed` replaces
    a held `changed` after the last held answer; `Overfull()` past 64
    answers or 64 KiB (R16).
  - `hub.h`: `Hub(Keeper &, Log &, app uid)`: `Accepted(conn, Uid, now) ->
    bool` (false past 64, or for a uid other than 0 and `app`, logged,
    R13), `Received(conn, Packet, now)` (R14, R15; a request goes to the
    `Keeper`, the answer to `conn`, and on a change `changed` to every other
    welcomed connection, R5, R6), `StoredChanged(values)` (R10),
    `Flushed`, `HungUp`, `Closed`, `Tick(now)` (5 s `hello` deadline),
    `NextDue()`, `TakeDirty()`, `TakeEnded()`, `Front(conn)`, `Pop(conn)`.
  - `messages.h`: every service line of Messages.
- **Entry points:** each header.

### Service edges and program: `<P>/service/sys/`, `<P>/service/main.cc`, `<P>/service/sandbox_rules.cc`

- **Job:** R7, R11, R12, R16, R19 to R22.
- **Depends on:** `core/`, `service/core/`, `kit/`, `config.h` (in
  `service/config/config_list.cc` only), libc, `<solibre/paths.h>`,
  `<solibre/identities.h>`, and `<sandbox.h>` in `sandbox_rules.cc` only.
- **Interface:**
  - `stored_list.h`: `StoredList`, the port the loop takes (`Store`,
    `Values()`, `OnChange(fn)`, `EventFd()`, `Dispatch()`, `Synced()`,
    `AwaitSynced()`). `service/config/config_list.{h,cc}`: `ConfigList`, the
    `StoredList` over
    `config::Config<PinnedConfig>` opened with `OpenOrInMemory`, app id
    `SOLIBRE_PINNED_PLACES_BUNDLE`, lead `pinned-places-service: cannot keep
    the pinned folders: `, schema as Stored config. `Values()`,
    `OnChange(fn)`, `EventFd()`, `Dispatch()`, `Synced()`, `AwaitSynced()`.
  - `socket.{h,cc}`: R12: opens the runtime folder, removes a non-folder at
    `socket` with `unlinkat`, refuses a folder, `kit::Bind` mode 0666 and
    `Listen`; gives the listener and the folder's descriptor, or logs
    `cannot create`.
  - `service.{h,cc}`: `Service(loop, Hub &, Keeper &, ConfigList &, Log &,
    socket path, enter sandbox callable)` and `Run() -> exit status`. It
    watches the config's descriptor and `SIGTERM` until `Synced()` is first
    true, then `Keeper::Load`, the socket, the callable, and the listener
    (R11, R12). It feeds the `Hub` from accepts, packets (each
    `kit::Incoming` made a `Packet`) and the timer armed at `NextDue()`
    (R22); sends each dirty outbox until `EAGAIN`, then `SetWritable`; a
    send failing with `EPIPE` or `ECONNRESET` drops what is held and reads
    on (R16). On `SIGTERM`: `AwaitSynced(now + 1 s)`, `unlinkat` the socket
    through the folder's descriptor, exit 0 (R21). The integration test runs
    it with a callable that enters nothing.
  - `log.{h,cc}`: `StderrLog`.
  - `sandbox_rules.cc`: `EnterSandbox()`: opens its own runtime folder and
    the config service's (`O_PATH | O_DIRECTORY`, paths from `paths.h`),
    `sandbox_restrict_paths` with `{own, SANDBOX_PATH_REMOVE}` and
    `{config's, SANDBOX_PATH_CONNECT}`, then `sandbox_enter_args` with: `read`,
    `write`, `writev`, `close`, `unlinkat`, `epoll_wait` (where defined),
    `epoll_pwait`, `epoll_ctl`, `timerfd_settime`, `accept4`, `recvmsg`,
    `recvfrom`, `sendmsg`, `getsockopt`, `socket`, `connect`, `shutdown`,
    `poll` (where defined), `ppoll`, `fcntl`, `clock_gettime`, `mmap`,
    `munmap`, `mremap`, `brk`, `madvise`, `rt_sigprocmask`, `exit_group`,
    and `ioctl` failing with `ENOTTY`, entered with `sandbox_enter_args`
    and an argument rule that allows `socket` only with `AF_UNIX` as its
    first argument. A call the smoke test finds missing is added with its
    reason in a comment.
  - `main.cc`: blocks `SIGTERM`, ignores `SIGHUP`; any argument prints the
    usage line and exits 1 (R19); builds the log, `ConfigList`, `Keeper`,
    `Hub` and loop, then `Service::Run`.
- **Entry points:** `main.cc` is the program; tests use `service/sys/`'s
  headers.

R20's rule is on the config service's runtime folder, not its socket,
confirmed: `sandbox_path_rule` takes an open descriptor, and a Landlock rule
holds the inode it was given, while the config service unlinks and binds a
new socket at each start (its `socket.cc`, R52). Init's
`owners_make_folder` keeps an existing folder, so the folder's inode lasts
across config service restarts; a socket beneath it is covered at connect.

### Probe: `<P>/probe/`

- **Job:** R52.
- **Interface:** `probe/core/commands.h`: `RunProbe(args, ProbeOpener &,
  Output &) -> int`, pure, over `ProbeOpener::Open() ->
  std::unique_ptr<ProbePins>` and `ProbePins` (`AwaitSynced(deadline) ->
  bool`, `Pinned()`, `Pin`, `Unpin`), so a usage error opens nothing. A wait
  that ends unsynced is `no service`, exit 3. `probe/sys/` adapts `Pins`;
  `main.cc` wires them.
- **Depends on:** `pinned_places.h`, `core/pin_types.h`; the archive.

### Sandbox helper: `src/commands/org.solibre.sandbox/`

- **Job:** R51.
- **Interface:** `sandbox.h` gains `SANDBOX_PATH_CONNECT 0x10U`, for a file
  or a folder. `core/paths.c`: `ALL_RIGHTS` gains it, and
  `sandbox_paths_access` maps it to `FS_RESOLVE_UNIX`. `sys/paths.c`:
  `add_rules` masks each rule's access with the handled set, so on ABI
  below 9 the right is accepted and has no effect.

### Config service: `src/services/org.solibre.config/service/`

- **Job:** R40.
- **Interface:** `AccessPolicy` replaces `display_uid` and
  `display_bundle` with `systems`, a list of `SystemIdentity {uid,
  bundle}`: each may use only its bundle, and is `exempt` in `ClassOf`.
  `main.cc` lists the display's and `pinned-places`'. `reserved` gains
  `org.solibre.pinned-places` and keeps `org.solibre.display` and
  `org.solibre.accounts` (config-service R76). The config service's flags gain
  `SOLIBRE_PINNED_PLACES_BUNDLE`.

### Files and Text Editor

- **Job:** R36 to R39, R41.
- **Interface:**
  - `browse/core/files_ports.h`: `PinStore` becomes `Pinned()`, `Pin(path)`,
    `Unpin(path)`, `Follow(from, to)`, `Drop(path)` (each `->
    std::expected<bool, PinRefusal>`, whether the list changed or why it
    was refused) and `OnChanged(std::function<void()>)`;
    `PinRefusal {kInvalidPath, kFull}`. `kFilesApp` goes: `windows_config.cc`
    names its app id as a literal (R50).
  - `core/pins.{h,cc}`: `Pins` holds no list: `List()` is
    `store.Pinned()`, `Add`, `Remove`, `Follow` and `RemoveBelow` send the
    requests after `CanAdd` and `CanRemove` (files-app R19). `Add`'s
    `kInvalidPath` gives the over-1,024-bytes failure; any other refusal,
    such as `Follow`'s for a new path over 1,024 bytes, gives none, as
    files-app R20 has no message for it (the pin stays and the listener
    corrects the sidebar). `OnChanged` forwards.
  - `browse/sys/pinned_places_store.{h,cc}`: `PinnedPlacesStore final : PinStore`, over
    `pinned_places::Pins`: `Open(lead)`, `OpenAt(socket_path, lead)`,
    `Dispatch()`, `Synced()`, `EventFd()`, `AwaitSynced()`.
    Now: file-libraries R11: it is `solibre::pinned_places::PinnedPlacesStore`
    in `<P>/file_chooser/pinned_places_store.{h,cc}`, a `filechooser::PinStore`,
    built into `libpinnedplaces.a`, and its test is
    `<P>/tests/file_chooser/test_pinned_places_store.cc`.
  - `files_main.cc`: `Start` sets `pins_.OnChanged` to `PinsChanged()` then
    `UpdateMenus()` (R37). `main.cc` opens `PinnedPlacesStore::Open("files: ")`,
    passes it to `RunBetweenConfigWaits` with the windows config (R38), and
    watches it as `{"pinned-places", …}`.
  - `browse/folder_chooser.{h,cc}`: `FolderChooser::PinsChanged()` sets each
    open window's pins from `PinsNow` and calls `RebuildSidebar()`; each
    `ChooserWindow` registers with its `FolderChooser` while open.
  - Text Editor: `main.cc` opens `PinnedPlacesStore::Open("text-editor: ")` and
    watches it as `{"pinned-places", …}`; `RunTextEditor` sets
    `pins.OnChanged` to `choosers.PinsChanged()` (R39).
  - Deleted: `browse/sys/pins_config.{h,cc}`, `test_pins_config.cc`.
    Spreadsheet's source filter names `pinned_places_store.cc` instead.
- **Entry points:** as now; `browse/sys/pinned_places_store.h` replaces
  `pins_config.h` in `app_allowed`'s `browse_sys`.

### Init and identity

- **Job:** R23, R24.
- **Interface:** `SERVICES_MAX` 5. `steps/services.h`'s `service_index`
  gains `SERVICE_PINNED_PLACES` after `SERVICE_CONFIG`; its row: rule `{0,
  SERVICE_NEEDS(SERVICE_CONFIG), SERVICE_BACKS_OFF, false}`, the bundle and
  command macros, the two texts, `pinned-places`' uid and gid, no edition
  argument, no `prepare`, `make_runtime_folder` as `before_start`.
  `INIT_CPPFLAGS` gains `SOLIBRE_PINNED_PLACES_BUNDLE` and
  `SOLIBRE_PINNED_PLACES_SERVICE_COMMAND`. `config/identities.kdl` gains
  the line.

### Build, gate and smoke test

- **Job:** R42, R46, R48, R50, Q1, Q2, Q5, Q6.
- **Interface:**
  - Makefile: `PINNED_PLACES_BUNDLE`, `_SERVICE_COMMAND`, `_PROBE_COMMAND`,
    `PINNED_PLACES_FILES`; stamp rules for the protogen output,
    `libpinnedplaces.a`, `pinned-places-service` (service, core, codec,
    `libconfig.a`, `libservicekit.a`, `libsandbox.a`, libc++ only) and
    `pinned-places-probe`; Files and Text Editor gain `-I<P>` and link
    `libpinnedplaces.a`; Text Editor drops `libconfig.a`; `STAGE_EDITION`,
    `EDITION_BUNDLES`, `config/kind-map.txt`. Test kinds
    `pinned-places-core`, `-sys`, `-service-core`, `-integration` and
    `-probe`, each with its layers in `CXX_LAYERS`. The fuzz target
    `fuzz_pins_from_client` over `DecodeFromClient`, with a seed corpus.
  - `scripts/check`, gate lists, `.clang-tidy`, `gcovr.cfg`: the bundle as
    the config bundle is.
  - `scripts/on-audit/boot-smoke/pinned-places-steps.sh`, sourced by
    `boot-smoke-test-qemu.sh`: the two rows, after `config survives
    restart`, and the whole-log line.

### Documents

- **Job:** R43 to R45, R47, R53, R54: the bundle's `docs/` and `Doxyfile`
  (over `pinned_places.h` and `core/pin_types.h`), ADR 0029, the config
  bundle's `explanation.md`, `docs/README.md`, the README, the `Now:` lines
  and change log rows R47 lists, Files' and Text Editor's docs, and the
  ideas file, each edited in the commit of the part it describes. Besides
  R47's list, these designs each gain a `Now: pinned-folders` line where
  they describe what changes, and a change log row:
  - config's: the `ConfigPins` edge (lines 119-136), the boundary rules
    naming `pins_config` (303-324), and `PinStore::OnChanged` and
    `FolderChooser::PinsChanged` coming back;
  - config-service's: `AccessPolicy`'s `display_uid` and `display_bundle`
    becoming `systems`, and `exempt` covering `pinned-places` (457-461,
    562-563, 582);
  - files-app's: `ConfigPins` and `pins_config` (245-255, 423, 625), Text
    Editor reading `PinStore::Pinned()` only when a window opens and
    linking `libconfig.a` (405-408), now `PinnedPlacesStore` and
    `libpinnedplaces.a`;
  - text-editor's: `main.cc` naming `browse/sys/pins_config.h` (705), now
    `pinned_places_store.h`;
  - seat-helper-split's: the sandbox path rights, gaining
    `SANDBOX_PATH_CONNECT` (R51);
  - scene-workers': protogen's optional `namespace` and its headers naming
    `kit/codec_types.h`, and the codec types moving out of `transport.h`
    (R18).

## Boundary types

- **App to library:** `std::string_view` paths, `std::vector<std::string>`
  lists, `Refusal`, `Options`, a `time_point` deadline, a borrowed `int`
  descriptor. `PinnedPlacesStore` maps `Refusal` to Files' `PinRefusal`.
- **Library to service:** one generated message a `SOCK_SEQPACKET` packet;
  `core/wire` alone turns codec structs into `Request` and `ServiceEvent`.
  The uid comes from `SO_PEERCRED`, never a message.
- **Service edge to core:** `Packet`, `Uid`, `ConnId`, and the config's
  values as a `List`; no kit or config type enters `service/core/`.
- **Init to service:** a service start with no argument; `SIGTERM` ends it.

## Flows

- **Start** (R11, R12, R19, R20, R23): init makes the runtime folder and
  starts the service once the config service runs; `Run` dispatches the
  config until synced, `Load`s, binds, enters the sandbox and accepts.
- **A request** (R1 to R6, R28): `Pins::Pin` applies `Apply` to its
  `Pinned()`, queues the request and sends it; the `Hub` decodes it, the
  `Keeper` applies and stores it, the sender gets `done` and every other
  welcomed connection `changed`; each client replaces its base list, and a
  listener runs where `Pinned()` changed (R29). Files and Text Editor
  update their sidebars from the listener (R37, R39).
- **Hand edit** (R9, R10): the config's change event reaches
  `Hub::StoredChanged`, then `changed` to every welcomed connection.
- **Unreachable** (R32, R33): the session says its line once, keeps
  requests, reconnects with backoff, and replays them after `welcome`.
- **Shutdown** (R21, Q4): `SIGTERM` stops the loop; the synced wait to 1 s,
  the socket removed, exit 0; `SIGHUP` ignored.

## State and concurrency

One thread in every program. The `Keeper` owns the list, the `Hub` each
connection's state and outbox, `Service` each connection's descriptor and
the listener, `ConfigList` its Config. In the library, `Pins` owns its
listeners and the `Engine`, which owns the descriptors and the
`ClientSession`; listeners run only inside `Dispatch`. Files' `Pins` core
holds no copy of the list: the Pins client is its one source.

## Errors

- **Cores:** `std::expected` with `Refusal` or a decode error value.
- **Service:** the `Hub` alone ends connections or refuses; lines are made
  only in `messages.h` and written through `Log`. Startup failures give
  `cannot create`, the usage line or `<what failed>: <strerror>`, exit 1.
- **Library:** no failure leaves `Open`; refusals come back from the
  requests; R32's line is the only output.
- **Apps:** a refusal becomes Files' existing over-long failure line;
  config R10's line for a refused watch.
- **Init:** negative errnos, printed by the steps.

## Dependencies

- No third-party library. Linux 7.3.3's Landlock ABI 11 for R51 (source:
  research/landlock-unix-connect.md).
- Guides: none beyond the brief's.

## Testing

- **`pinned-places-core`:** `IsPinPath` on each Definitions example;
  `Apply` on R1 to R4's cases and R3's acceptance; `Clean`; `wire`
  round-trips and every decode rejection; `ClientSession` over scripted
  events and times for R27 to R29 and R31 to R34.
- **`pinned-places-sys`:** the library against a scripted service on a
  temporary socket at `Options::socket_path`: R26, R30, R31 (a `SIGALRM`
  doesn't end the wait), R32's one line, R33's replay, R34, R35; an
  undecodable message drops the connection with no line.
- **`pinned-places-service-core`:** `Keeper`, `Outbox` and `Hub` against
  fakes: R5, R6, R9, R10, R13 to R17 and every Limits row.
- **`pinned-places-integration`:** forks `Service::Run` without the sandbox
  against a stored list the test controls through a pipe (`S` first sync, `D`
  loss, `U` return, `E` an edit from elsewhere) and temporary sockets, clients in children set
  to uids 0, 102 and another: R1 to R19, R21, R49, Q3 (a change reaches the
  other client's listener within 100 ms), Q4, and R8 across a restart.
  Left to init and QEMU: R22 and R23's start.
- **`pinned-places-sandboxed`:** unsanitized, as the device helper's: links
  `sandbox_rules.cc`, forks and enters `EnterSyscallRules()` (the syscall half
  of `EnterSandbox()`), then checks `socket(AF_UNIX)` works and `AF_INET` and
  `AF_INET6` end the child with `SIGSYS`: R20's `socket` rule.
- **`pinned-places-probe`:** `RunProbe` with fakes: every line and status,
  usage with no open.
- **Others:** the sandbox library's `test_paths` (R51's mapping and the
  mask below ABI 9); the config service's `test_access` and integration
  (R40); the identities generator's test (R24); init's `core/test_services`
  and `steps/test_services` (R23); Files' `test_pins`, `test_files_main`
  and a new `test_pinned_places_store`, Text Editor's `test_run_text_editor`, and
  a `test_folder_chooser` case for an open window following a change (R36
  to R39); protogen's tests and goldens for `namespace`; `check_lines.bats`
  for each new rule and each breach (R42, R50).
- **Left out of the floor (Q1):** `service/main.cc`,
  `service/sandbox_rules.cc`, `service/config/config_list.cc`,
  `probe/main.cc`; the smoke rows prove them.

## Traceability

| Id | Components |
| --- | --- |
| R1, R2, R3, R4 | Shared core (`pin_list`), Service core (`keeper`) |
| R5, R6 | Service core (`hub`, `outbox`), Service edges (`service`) |
| R7, R8 | Service core (`keeper`), Service edges (`config_list`) |
| R9, R10 | Shared core (`Clean`), Service core (`keeper`, `hub`, `messages`) |
| R11 | Service edges (`service`, `config_list`) |
| R12 | Service edges (`socket`, `service`) |
| R13, R14, R15 | Service core (`hub`), Shared core (`wire`), Codec |
| R16 | Service core (`outbox`, `hub`), Service edges (`service`) |
| R17 | Service core (`hub`, `outbox`), Codec (`max-size`) |
| R18 | Codec |
| R19, R21 | Service program (`main.cc`), Service edges (`service`) |
| R20 | Service edges (`sandbox_rules.cc`), Sandbox helper, Smoke test |
| R22 | Service edges (`service`), Smoke test |
| R23, R24 | Init and identity |
| R25, R26 | Client library |
| R27, R28, R29 | Client library, Shared core (`client_session`, `pin_list`) |
| R30, R31, R35 | Client library (`engine`) |
| R32, R33, R34 | Shared core (`client_session`, `backoff`), Client library |
| R36, R37, R38 | Files and Text Editor (`PinStore`, `Pins`, `PinnedPlacesStore`, `FilesMain`, `main.cc`) |
| R39 | Files and Text Editor (`FolderChooser`, Text Editor) |
| R40 | Config service (`AccessPolicy`) |
| R41 | Files and Text Editor (deletions, Spreadsheet filter), Boundary rules (`config-app-id`) |
| R42 | Boundary rules |
| R43, R44, R45 | Documents, ADR 0029 |
| R46 | Build, gate and smoke test |
| R47 | Documents |
| R48 | Testing |
| R49 | Shared core (`pin_list`) |
| R50 | Boundary rules (`config-app-id`) |
| R51 | Sandbox helper |
| R52 | Probe |
| R53, R54 | Documents |
| Q1 | Build, gate and smoke test (gcovr, Mull, sanitizers) |
| Q2 | Codec, Build (`fuzz_pins_from_client`) |
| Q3, Q4 | Testing (`pinned-places-integration`) |
| Q5 | Smoke test |
| Q6 | Build, gate and smoke test |

## Boundary rules

Each is a `check-lines.sh` rule run by `gate.bash` with a breach patch in
`scripts/breaches/` that it refuses, landing in the first batch with the
bundle's folders, unless it says otherwise.

- **Pure layers include only standard headers and their own:**
  `pinned-places-core-include` over `<P>/core/`, `<P>/service/core/` and
  `<P>/probe/core/`: a bare standard name, a quoted name with no folder,
  `"core/…"` (in `probe/core/` only `"core/pin_types.h"`), and in
  `service/core/` `"service/core/…"`, in `probe/core/` `"probe/core/…"`;
  `"protocol/pins.h"` in `core/wire.*` alone. Breach:
  `"kit/unique_fd.h"` in `core/pin_list.cc`.
- **The public header names only the vocabulary:**
  `pinned-places-public-include` over `pinned_places.h`: bare standard
  names and `"core/pin_types.h"`. Breach: `"sys/engine.h"` in it.
- **The client never sees the service:** `pinned-places-client-escape`
  over `<P>/sys/`: quoted folders `core/`, `sys/`, `kit/`. Breach:
  `"service/core/hub.h"` in `sys/engine.cc`.
- **The probe uses only the front door:** `pinned-places-probe-include`
  over `<P>/probe/sys/` and `<P>/probe/main.cc`: quoted names only
  `"pinned_places.h"`, `"core/pin_types.h"` and `"probe/…"`
  (`pinned-places-core-include` holds `probe/core/`). Breach:
  `"core/client_session.h"` in a `probe/sys/` file.
- **The service never sees the client's edges:**
  `pinned-places-service-escape` over `<P>/service/`: quoted folders
  `core/`, `service/core/`, `service/sys/`, `kit/`, denying
  `"core/client_session.h"`. Breach: `"sys/engine.h"` in
  `service/sys/service.cc`.
- **Nothing outside reaches into the bundle by path (R42):**
  `pinned-places-reach` over every C and C++ file under `src/` outside
  `<P>`: an include naming `org.solibre.pinned-places/`. Breach: a relative
  include of `service/core/hub.h` in a Spreadsheet file. Files and Text
  Editor are the only builds given `-I<P>`, so any other component that
  names a bundle header fails to build.
- **Apps name only the public header (R42):** `app_denied` gains, for
  Files' and Text Editor's files and tests, `"(service|probe)/…"`,
  `"protocol/pins.h"`, and `"(core|sys)/<name>"` for each header of
  `<P>/core/` and `<P>/sys/`, listed from git as `worker_core_denied` is.
  Breach: `"core/client_session.h"` in `files_main.cc`.
- **Only Files' pins edge names the library:** `pinned-places-include`
  over Files' and Text Editor's files: `pinned_places.h` only in
  `browse/sys/pinned_places_store.cc` and `tests/browse/test_pinned_places_store.cc`.
  Breach: `"pinned_places.h"` in Text Editor's `main.cc`.
  Now: file-libraries R11: `pinned_places.h` in no app file; the adapter
  `<P>/file_chooser/` is checked by `pinned-places-chooser-include`, and
  `app_denied`'s pinned-places list lets Files and Text Editor name
  `"file_chooser/pinned_places_store.h"` alone.
- **A config open names its own app id (R50, ADR 0029):** `config-app-id`
  over every C and C++ file under `src/` outside the config bundle that
  includes `config.h` or names `solibre::config` (as every alias, `using`
  and qualified name of the library's namespace must; the gate finds them
  with `grep -l`, so an indirect include is still read). In them:
  - a line assigning `.app` (`\.app[[:space:]]*=[^=]`, so `.app ==` is
    never matched) must give the string literal of the file's own bundle
    id, taken from its path `src/<kind>/<bundle>/`, or that bundle's macro
    (`SOLIBRE_` + the id after `org.solibre.`, upper case, `-` as `_`, +
    `_BUNDLE`);
  - an `Options{` must have `.app` as its first designator, on that line
    or the next (`app` is `Options`' first member), so one built by
    position is refused.

  Only those files and that member are read, so another use of a bundle
  id, such as the desktop naming `org.solibre.files` to launch it, is
  never seen. Breaches: `.app = "org.solibre.pinned-places"` in Files'
  `windows_config.cc`; the same in a Files file that gets `config.h`
  through another header and names `cfg::Options`; and
  `cfg::Options{"org.solibre.pinned-places", "sidebar"}` in
  `windows_config.cc`.
- **Existing rules follow:** `files-config-include` loses
  `pins_config.cc`, and its breach `files-config-include-edge-internal`
  moves to `windows_config.cc`; `app_allowed`'s `browse_sys` names
  `pinned_places_store`; `sandbox-include` allows `<P>/service/sandbox_rules.cc`;
  the display's escape rules allow `kit/codec_types.h` through `kit/`.
- **System headers only in edges:** `cxx-system-include` over
  `<P>/service/main.cc` and `<P>/probe/main.cc`.
- **Layers link only what they may:** the test kinds' `CXX_LAYERS`;
  `libpinnedplaces.a` holds no `service/` object (Makefile).
- **The service and the probe link only musl and libc++:** the audit's
  `edition_image.bats`, from `NEEDED`.
- **Init:** `_step-imports`' allowlist is unchanged.
- **No path literal:** the opengrep rule covers the new C++.
- Outside each component, code and its tests use only its entry points.

## Change log

| Date | Components | Change | Why |
| --- | --- | --- | --- |
| 2026-12-21 | Service edges, Testing | `EnterSyscallRules()` split from `EnterSandbox()`; the `pinned-places-sandboxed` kind tests the `socket` rule | rebuild-3 spec-reviewer 1 |
| 2026-12-21 | Service edges | The sandbox's `socket` is limited to `AF_UNIX` by an argument rule | rebuild-1 security-reviewer 1 |
| 2026-12-21 | Service edges, Testing | `StoredList` is a port in `service/sys/stored_list.h`, and `ConfigList` moves to `service/config/config_list.{h,cc}`, so the integration kind links neither the config library nor its files; its test double is a file and a pipe | The config bundle's `core/` and `sys/` file names (`backoff.h`, `engine.h`) are this bundle's too, so no test kind can compile both. The real library's reconnect, sync and edit events are proved by the smoke test's `pinned places reconnect` row (R20, R11). The service's rule on `service/` includes allows `service/config/` |
| 2026-12-21 | ClientSession, Hub, Client engine | The code's interfaces differ from the lines above: `ClientSession::Received(ServiceEvent, now)` gives whether the message fit the conversation and `Lost(now)` takes a `Loss`; `Hub` has `Received(conn, const Inbound &, now)` and `SendFailed` where the design has `Packet`, `Flushed` and `HungUp`; the ports' packet type is `Inbound`. A truncated message or one with descriptors is a message that doesn't decode (R34). | rebuild-1 architecture-reviewer 3, bug-reviewer 2 |
| 2026-12-22 | Files and Text Editor wiring, Boundary rules | `Now:` lines: `PinnedPlacesStore` lives in `<P>/file_chooser/`; no app names `pinned_places.h`; the chooser adapter has its own include rule | file-libraries R11, build batch 3. |
