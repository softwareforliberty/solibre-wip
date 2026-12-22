# Design: config-service

## Kind of software

- **OS components** (the OS components guide): the server is a system
  service, with a pure core and thin edges, and one event loop at the edge.
  It runs unprivileged and sandboxed. The library is a system library: no
  thread, no signal handler, and it prints only R18's line. The KDL writer
  is a pure library. The init's supervisor extends the init's C core, steps
  and sys edges.
- **Libraries** (the libraries guide), for the public `config.h`: a small
  surface, the engine behind a pimpl, and `std::expected` for errors.
- **Build, test and gate tooling**, as display-core's design keeps them:
  stamps, `INSTALL_TO`, flags files, `<bundle>-<layer>` test kinds,
  `check-lines.sh` rules, the audit's Mull, fuzz and edge checks.

## Approach

The server is one thread on an `epoll` loop: the listening socket, every
connection, one inotify descriptor, a `signalfd` for `SIGTERM` and one
`timerfd`. Every decision is made in `service/core/`. A `Hub` decodes and
answers each message. `Configs` holds each open config's KDL document and
decides when to load, repair, write and reload it. It reaches the disk
through a `Files` port, which `service/sys/` implements by walking from a
scope root's descriptor. The loop arms its one timer at the core's
`NextDue()`, so nothing runs while nothing is due (R53).

The library has two halves. The typed half lives in `config.h`'s templates:
it maps `T`'s bound members to and from a list of `Value`s (one per key, in
schema order) through member-pointer bindings. It reaches the rest only
through a narrow non-template facade declared in `config.h` and defined in
`libconfig.a`: a `detail::SchemaBuilder` and a pimpl `detail::Session`.
Behind the facade, the untyped half is a pure `ClientSession` in `core/`,
holding the server's values, pending edits, merging, reconnecting and
`Synced`. A small `Engine` in `sys/` drives it, owning the socket, a
`timerfd` and an `epoll` descriptor that is `EventFd()`. `Get()` is the
`T` the typed half rebuilds from `T{}` and the session's values after
every change, so a member the schema doesn't bind always reads its `T{}`
value (R3).

The edges the server, the display and the library share move into a new
static-library bundle, `src/internal/org.solibre.service-kit/` (see Service kit).
Init's display supervisor becomes a table-driven service supervisor whose
rows are the config server, the device helper, the process helper and the
display core.

Room left, and not built:

- **Locks and forced values:** protocol version 2 adds a flags byte to
  each value in `opened` and `changed`, and a `writable-changed` message.
  `hello` negotiates it (R44). `ChangedKeys` can gain `Writable(path)`.
- **Relocatable schemas:** a `Schema<T>` holds no config name, so one
  schema can already be opened under many names. A path-style location
  would be a new `Options` field.

Alternatives considered:

- **A shared bundle for the common edges** (`service-kit`), which display
  and config both link. Not chosen: compiling display's files into config,
  which makes config depend on display, a cycle once display-core becomes
  a client; or a fourth and fifth copy of `UniqueFd` and the loop, which
  jscpd fails.
- **The kit's files all sit in `<K>/kit/`** and are included as `"kit/…"`,
  unlike `kdl` and `sandbox`, which keep a public header at the root and
  `core/` and `sys/` below it. Every kit file is edge code, so the kit has
  no pure layer to split off, and the one prefix can't collide with an
  includer's own `sys/` or `core/` folder. It is named for services, its
  main users, though the library and the probe link it too. Not chosen:
  `<K>/sys/`, whose `"sys/…"` includes would be ambiguous in the config
  and display bundles.
- **The library's templates reach the engine through a non-template
  facade** (`detail::SchemaBuilder`, `detail::Session`), so `config.h`
  includes only `core/types.h` and apps compile against none of the
  untyped engine, the protocol or the kit. Not chosen: templates calling
  `SchemaTree`, `Values` and `Engine` directly, which puts `core/schema.h`,
  `core/values.h`, `sys/engine.h` and system headers into the public
  promise.
- **The document is a `kdl::Document`.** The server keeps the parsed file
  whole, and changes only the nodes clients write or the server adds, so
  unknown and invalid nodes survive (R23, R26, R29). Not chosen: storing
  `Values` and re-rendering, which loses those nodes.
- **Migrations run on KDL nodes** in `file/migrate`, before the fix-up, so
  a `Rename` carries a whole group with its unknown nodes (R36). Not
  chosen: migrating `Values`, which only holds known keys.
- **Own writes are told from hand edits by a file stamp** (device, inode,
  size, `mtime`, `ctime` in nanoseconds), taken with `fstat` after each
  rename and each read. Every inotify event leads to a stat, and only a
  stamp unlike the last one is a change (R30, R31). Not chosen: matching
  inotify rename cookies to the server's `.kdl.new` renames, which can't
  see an in-place write made just after one.
- **The server takes the edition id as its one argument**
  (`config-service <edition-id>`). Init has already read it and checked it
  (filesystem-hierarchy R22). Not chosen: parsing the kernel command line
  again in C++, a second copy of init's rule.
- **`EventFd()` is an `epoll` descriptor** watching the current socket and
  the library's `timerfd`. It lives as long as the Config, while sockets
  come and go across reconnects (R14). Not chosen: an `eventfd` the
  library signals, which needs a thread or the app's help to notice the
  socket.
- **One timer per process,** armed at the earliest time the core says is
  due: a debounce, a retry, a reload, a `hello` deadline, a reconnect or a
  merged send. Not chosen: a timer per config, which needs the loop to
  change and costs a descriptor each.
- **Init makes the server's runtime folder** (R55) in its own C edge,
  following the device helper's runtime-folder model: `mkdir` with mode 0700, open with
  `O_NOFOLLOW | O_DIRECTORY`, then fix the owner and mode through the
  descriptor. The server can't make it, since only root can write
  `/virtual/runtime/machine`.

## Components

`<C>` is `src/services/org.solibre.config`, and `<K>` is
`src/internal/org.solibre.service-kit`. All C++ is in namespace `solibre::config`,
with `solibre::kit` for the kit, and compiles with gui-toolchain's flags.
It uses no exceptions and no RTTI. `<C>`'s files compile with `-I<C>`,
`-I<K>` and `-Isrc/internal/org.solibre.kdl`. A file names a header in its own
folder with no folder, and any other header by its folder from the bundle
root: `"core/…"`, `"file/…"`, `"service/core/…"`, `"service/sys/…"`,
`"probe/core/…"`, or `"kit/…"` for the kit.

### KDL writer: `src/internal/org.solibre.kdl/`

- **Job:** R58.
- **Depends on:** the C++ standard library.
- **Interface:** `kdl.h` gains `Write(const Document &) ->
  std::expected<std::string, WriteError>`. A `WriteError`'s problem is
  `not UTF-8` or `nested too deeply`, the latter past 64 levels, so the
  writer's recursion is bounded as the parser's is. In `core/writer.cc`:
  - A name is written bare when it is a valid identifier, and quoted, with
    escapes, otherwise.
  - A string is always quoted.
  - A `Number` is written as its `text` when it has one, which the parser
    always sets, and from its value otherwise.
  - Type annotations, properties in order, and `{}` when `has_children`
    are kept.

  The writer writes no comments and no layout of its own beyond 4-space
  indents.

### Service kit: `<K>/kit/`

- **Job:** the edges both services share, written once: R42's peer uid,
  R45's checks on what arrives, R46's never waiting, R52's `SIGTERM` and
  R53's idle wait.
- **Depends on:** libc and the C++ standard library.
- **Interface:** moved out of the display bundle, with display's includes
  and test kinds updated in the same commit:
  - `unique_fd.h`, from `shared/`.
  - `clock.h` (monotonic and UTC milliseconds), and `event_loop.h`
    (`EventLoop`, `BlockTermination`), from `display-core/sys/`. The loop
    gains two calls, and what it already had keeps its behaviour, so
    display's use is unchanged:
    - `Unwatch(fd)` removes the descriptor and its handler, for a
      connection the server closes;
    - `SetWritable(fd, bool)` adds or drops `EPOLLOUT` for a watched
      descriptor, for a send that gave `EAGAIN`. `Watch` still waits for
      `EPOLLIN` only.
  - `seqpacket.h`, from the former seat helper's `sys/listener.h`:
    - `Bind(path, mode, std::optional<gid_t>)`, `Listen` and `Accept`
      (with `SO_PEERCRED`'s uid).
    - `Connect(path)`, non-blocking, giving `UniqueFd` or the errno.
    - `Receive(fd, max_bytes)`, which gives `Incoming {bytes, truncated,
      had_control, closed}` and closes every descriptor received.
    - `Send(fd, bytes, std::optional<int> descriptor)`, with
      `MSG_NOSIGNAL | MSG_DONTWAIT`, which gives `EAGAIN` and never waits.

  Every kit file is edge code, as a `sys/` file is: it may include system
  headers, so neither `cxx-core-include` nor `cxx-system-include` runs
  over it, and `kit-escape` (Boundary rules) holds its includes. The display's
  transport keeps its
  own `Incoming` in `shared/transport.h`; the display's helpers keep their
  own socket calls, so the kit's `seqpacket.cc` serves the config programs
  alone.
- **Build:** `build/obj/service-kit/libservicekit.a`, which the seat
  helper, display-core, the library, the server and the probe link.

### Config core: `<C>/core/` (pure)

- **Job:** schema, validation, diff, the protocol, and the library's
  session logic: R1's checks, R4's names, R5 to R18's decisions, R38's
  comparison, R44, R45, R48's encodings, R74 and R75. Every file here goes
  into `libconfig.a`.
- **Depends on:** the C++ standard library only.
- **Interface:**
  - `types.h`, the vocabulary `config.h` re-exports:
    - `Scope`, `Refusal`, `Error`, `Colour`.
    - `Value`: a variant of bool, int64, double, string, `Colour`, and a
      list of one scalar kind. An enum is held as its name.
    - `Kind`, a key's type: bool, int64, double, string, enum or colour,
      or a list with its element's kind, so an empty list default still
      has one.
    - `Member {offset, size}`, the bytes a key or group is bound to
      within the root `T`.
    - The constraints `Range`, `MaxLength`, `MaxCount` and the untyped
      `EnumNames`.
    - `Conversion`, and `MigrationOp`: a variant of Move (Rename is a
      Move), Drop, MapEnum and Convert.

    Nothing else: `KeySpec`, the aggregate constraints and
    `MigrationStep` stay in `schema.h`.
  - `names.h`: `IsAppId`, `IsConfigName` and `IsKeyName`, by the spec's
    Definitions.
  - `schema.h`: `SchemaTree`, the untyped schema:
    - its version;
    - the keys and groups in schema order, each with its path, depth and,
      from `Build()` only, its `Member`, and each key with its `Kind`,
      constraints and default;
    - a `KeyId`, a key's place among the keys alone in schema order.
      Groups have none: they exist only in the tree's structure. Every
      boundary that carries a whole config's values (`Values`, the
      facade's span, the typed bindings, `Diff`, and the wire's `opened`,
      one value per key) is indexed by `KeyId`. The wire's `write`,
      `written` and `changed` carry key paths with their values, as the
      spec's Protocol says; `ClientSession` on the library's side and
      `Configs` on the server's each turn a path into a `KeyId` with
      `KeyIndex`, in that one place;
    - the `MigrateFrom` steps, sorted.

    `Check(const SchemaTree &) -> std::expected<void, Error>` applies
    [Schema rules](spec.md#schema-rules) in order, its message naming the
    key path and the rule. `Build()` and the server's `open` both call it.
    Rule 2's "no member is bound twice" is that no two siblings' `Member`
    ranges overlap; a tree decoded from `open` has no members, so the
    server checks the rest of rule 2 only.
    `SameShape(a, b)` is R38's comparison, ignoring defaults and
    migrations. `KeyIndex(path)` finds a key's `KeyId`.
    `IsValid(const KeySpec &, const Value &)` is the constraints of
    [Types and constraints](spec.md#types-and-constraints).
  - `values.h`: `Values`, a vector of `Value` indexed by `KeyId`. It provides
    `Defaults(tree)`, `Diff(a, b)` (the changed keys in schema order) and
    `EncodedSize`, for R8 and the values limit.
  - `backoff.h`: `Backoff {first, cap}`, the one wait that doubles up to a
    cap. `Next()` gives the current wait and doubles it, and `Reset()`
    goes back to `first`. `ClientSession` (R16) and `Configs` (R40, R41)
    use it.
  - `protocol.h`: version 1's messages as plain structs, which leaves no
    padding to clear:
    - `ClientMessage = variant<Hello, Open, Write, Close>`;
    - `ServiceMessage = variant<Welcome, Refused, Opened, Written,
      Changed>`, where `Written` holds each rejected key's path and the
      value the server holds for it (R39).

    It provides `Encode(…)`, `DecodeClient(span) ->
    std::expected<ClientMessage, Rejection>` (the server's decoder, R45,
    fuzzed) and `DecodeService(span)`. The layout is little-endian:
    - a message is `u16 kind` then `u16 flags = 0`;
    - a string is `u16 length` and UTF-8 bytes;
    - a value is a `u8 tag` and its payload, a list being `u8 element tag`
      and `u16 count`;
    - a schema is its version, its nodes in preorder (kind, depth, name,
      type, constraint fields, default) and its steps;
    - refusals are `u8` codes.

    A message is rejected for any of these: trailing bytes, a nonzero
    flag, an unknown kind or tag, a count past a limit, a string that
    isn't UTF-8, or more than 64 KiB.
  - `client.h`: `ClientSession`, the library's logic over a
    `SchemaTree`:
    - The calls into it are `Edit(changed keys as {KeyId, Value}, now) ->
      rejected paths` (R7, R8), which applies only those keys over
      `Current()`, `Save()`, `Connected(now)`, `Received(ServiceMessage,
      now)`, `Lost(now)` and `Tick(now)`.
    - What it gives back is `Current()`, `TakeSends()`, `TakeChanges()`
      (each a changed-keys list for one change event), `Due()` (a merged
      send, R9, or a reconnect, R16), `WantsConnect()`, `Synced()` (R74),
      `Stopped()` with R18's line, and `OpenOutcome()`, which Open waits
      on.
    - It holds the server's values, and the pending edits with their
      state: unsaved, merged or sent with its write's place in order. Get
      is the server's values with the pending edits over them (R15, R17,
      R75). Its reconnect wait is a `Backoff {100 ms, 2 s}` (R16).
    - A server message `DecodeService` rejects, or that doesn't fit its
      schema (an `opened` or `changed` with a value count or kind unlike
      the keys', or a `changed` or `written` naming a key path it lacks),
      is a lost connection (R16), with no line. A value of its key's kind
      that fails the session's own `IsValid` is held as the key's
      default, with no drop (R16). Only a `refused` gives R18's line.
    - Each change event from `TakeChanges()` carries the server values it
      leaves, so two events in one Dispatch each show their own.
      `Overlay(event)` lays the edits pending at that moment over them,
      so a later event shows an Edit an earlier event's listener made.

### File core: `<C>/file/` (pure)

- **Job:** the config file's side of the types and migration: R25, R26,
  R29 and R33 to R36's transformations. None of it goes into
  `libconfig.a`; the server and the probe compile it.
- **Depends on:** `core/`, the C++ standard library and `<kdl.h>`.
- **Interface:**
  - `fixup.h`: the file's side of the type table:
    - `ReadKey(const KeySpec &, const kdl::Node *)` gives `Valid(Value)`,
      `Missing` or `Invalid`. It covers shape, type and constraints.
    - `Effective(const kdl::Node &config, tree)` gives `{Values, invalid
      paths, missing paths}`. It uses the last node of a name (R29), and a
      group whose node isn't a group makes its keys invalid.
    - `KeyNode(name, Value)` makes the node the server writes.
    - `ValueText(Value)` is the value as the file writes it: integers in
      decimal, doubles in the shortest form with a `.` or an exponent,
      colours as lower-case `#rrggbb` or `#rrggbbaa`.
  - `migrate.h`: `Migrate(kdl::Document source, const SchemaTree &, int
    stored) -> MigrateResult {document, failures (operation, key path),
    bool no_step}`. It runs R34's chain over the `config` node, each
    operation by [Migrations](spec.md#migrations), on the last node of a
    name only. Nodes no operation touches stay, and so do the source's
    other top-level nodes and the `config` node's other properties (R36);
    only `schema` changes.

### Library: `<C>/config.h`, `<C>/sys/`

- **Job:** R1 to R18, R74 and R75 for the app, and R59's form.
- **Depends on:** `config.h` on the standard library and `core/types.h`.
  `sys/` on `config.h`, `core/`, `kit/`, libc and the kernel's UAPI.
- **Interface:**
  - `config.h`, the public header:
    - The spec's [C++ API](spec.md#c-api): `Options`, the constraint
      templates (`Range<V>`, `MaxLength`, `MaxCount`, `OneOf<E>`), the
      migration operations, `ChangedKeys` (`Contains`, and iteration over
      the paths in schema order), `Schema<T>`, `Schema<T>::Builder` and
      `Config<T>`.
    - Concepts give R2's compile errors: a `ConfigMember` per type, a
      constraint that fits it, enums needing `OneOf`, vectors needing
      `MaxCount`, and the `Edit` and `OnChange` callables.
    - Now: config R20: `config_watch.h` joins `config.h` as a public
      header, `WatchedConfig` and `ConfigWatches<Loop>`, holding standard
      headers alone.
    - Nothing else is public: no access to keys by index, and no global
      state. `Schema<T>` names `detail::Internal` as a friend, which
      `config.h` declares and never defines. `sys/internal.h` defines it,
      for the probe and the tests only: each key's `KeySpec` by `KeyId`,
      and each key's `Value` read from or written to a `T` by `KeyId`.
      Now: config: `Options::socket_path` is the one public test seam, and
      `Open` reads it; `detail::Internal` gives no open, and no file outside
      the library includes `sys/internal.h` (config R5, R6). This replaces
      "no test hook" and the `OpenAt` seams of display-core's
      `sys/stored_variant.cc` and Files' `browse/sys/config_driver.h`, which
      earlier `Now:` lines (system-settings, files-app) let open through
      `detail::Internal`.
    - The facade, non-template, declared here and defined in
      `sys/facade.cc`:
      - `detail::SchemaBuilder` adds keys (path, `Kind`, constraints,
        default `Value`, `Member`), groups (path, `Member`) and
        `MigrateFrom` steps, all in `types.h`'s vocabulary. The template
        side takes each `Member` from its member pointer on a `T{}`, and
        `Group` offsets the inner builder's by the group's, as it
        composes the bindings. Its `Build()` runs `Check` and gives
        `std::expected<std::shared_ptr<const detail::SchemaData>, Error>`,
        where `SchemaData` is an incomplete type here, holding the
        `SchemaTree`.
      - `detail::Session` is a pimpl over the `Engine`. It has `Open(schema
        data, Options)`, `Edit` taking only the changed keys as `{KeyId,
        Value}` pairs and giving the rejected paths, `Current()` giving
        the values as `std::span<const Value>`, `Dispatch()`, then
        `NextEvent()` giving one `detail::Event` at a time, or none once
        they are done: its `ChangedKeys` and the values it leaves as a
        `std::span<const Value>` indexed by `KeyId`, which are the event's
        server values with the edits pending at that call laid over them
        (`ClientSession::Overlay`), valid until the next call. Also
        `EventFd()`, `Synced()` and `Save()`.
    - `Schema<T>` holds the shared `SchemaData` and a shared vector of
      `Binding<T> {read: Value(const T&), write: void(T&, const Value&)}`.
      `Group` composes the inner builder's bindings with the group's
      member pointer.
    - `Config<T>` holds `T`, its listeners and a `detail::Session`.
    - `Edit` copies `T`, reads every binding of the copy before and after
      calling `fn`, gives the session only the keys whose value `fn`
      changed (R7), and rebuilds `T` from `T{}` and `Current()`. So an
      Edit made while `T` shows an earlier event's values sends none of
      the keys it didn't touch.
    - `Dispatch` runs the session's, and for each event `NextEvent()`
      gives, rebuilds `T` from that event's values and calls each listener
      once (R13), then rebuilds `T` from `Current()`. It calls the
      listeners there were when the event began, by index. They are kept
      in storage that adding one doesn't move (a `std::deque`), so a
      listener that calls `OnChange` changes nothing for that event and
      destroys no callable that is running.
  - `sys/facade.cc`: the facade's definitions, over `core/schema` and the
    `Engine`. `SchemaTree`, `Values`, `ClientSession` and the `Engine`
    stay private to `core/` and `sys/`.
  - `sys/engine.{h,cc}`: the `Engine`, over a `ClientSession`:
    - `Open` checks names first (`invalid-name`, R4). It makes its
      `epoll` and `timerfd`, giving `limit` when either fails (R4). It
      connects with `kit::Connect`, and sends `hello` and `open`. It then
      polls the socket until the session's `OpenOutcome()` or 1 second
      (R5). The socket's path is the real one, or the one
      `Options::socket_path` names (Now: config R5; it was `sys/internal.h`'s
      `Open`).
    - `Dispatch()` takes `epoll_wait` with a zero timeout, then reads the
      socket, fires the timer, connects, and sends until `EAGAIN`, whose
      bytes it keeps for `EPOLLOUT`. Past 256 KiB kept, it drops the
      connection, which reconnects and re-sends merged (R16, R17).
    - It prints R18's line, and destruction does R12's last send. It then
      shuts reading and reads away what the server sent that nobody read:
      a socket closed with a message unread resets the connection, and the
      server would lose the writes it hadn't read yet.
    - It uses the monotonic clock.

  Now: file-libraries R8, R9: Files' `browse/` folder is gone. Its code is the
  file-operations and file-chooser libraries
  (`src/libraries/org.solibre.file-operations/` and
  `src/libraries/org.solibre.file-chooser/`), which Files, Text Editor and
  Spreadsheet name through entry-point headers only; read each `browse/` below
  as that library.

### Server core: `<C>/service/core/` (pure)

- **Job:** every decision the server makes: R21, R23 to R48 and R76's
  rules, R52's flush and R53's timer.
- **Depends on:** `core/`, `file/`, the standard library and `<kdl.h>`.
- **Interface:**
  - `ports.h`, the ports `service/sys` implements:
    - `Address {scope, app, version, name}`. `Stamp {dev, ino, size,
      mtime_ns, ctime_ns}`.
    - `Uid`, a `std::uint32_t`, and `Packet {bytes, truncated,
      had_control, closed}`, the core's own form of what a connection
      received. `service.cc` makes it from `kit::Incoming`.
    - `Files` has these operations, each giving `std::expected<…,
      FileFailure>`, a `FileFailure` being the errno:
      - `Prepare(Address) -> Prepared`: R20's leftover, a leftover
        staging copy, R24, R28 and R76 for the folders and the file's
        entry. `Prepared` is one of the file's `Stamp`, `missing`, or
        `moved aside` (R24's file it can neither read nor replace, R28's
        wrong kind), so a file moved aside is never taken for a missing
        one (R33).
      - `Read(Address) -> {text, Stamp}`: the text, read up to the file
        limit and one byte.
      - `MoveAside(Address) -> std::string`: R27; it gives the new name.
      - `FindSource(Address) -> std::optional<Source {version, text or
        errno}>`: R33's newest regular file below.
      - `Write(Address, text) -> Stamp`: R20, a failed `fsync` of the
        file or the folder included.
      - `Flush(std::span<const PendingWrite>) -> one result per item,
        each a Stamp or a FileFailure`: the primitive, which `FlushAll`
        calls (R52's batch) and `Write` is a batch of one. A
        `PendingWrite` is an address and its text. It does what `Write`
        does for each item, in three phases: every staging file is made,
        written and `fchmod`ed with no `fsync`, then each is `fsync`ed and
        renamed, its stamp taken, and each distinct folder is `fsync`ed
        once, after every rename, so a failed folder sync fails every item
        in it. A failure of one item leaves the others.
      - `StampOf(Address) -> std::optional<Stamp>`, with no repair, for
        R31 before a write.
      - `StoredNames(Address)`, for the names limit.
    - `Watches`: `Watch(Address)`, `Unwatch(Address)`.
    - `Log`: `Line(text)`.
  - `layout.h`: the one place the layout is spelt: `ScopeRoots {edition
    path, machine path}`, and `Layout`, made once in `main.cc` from them
    and passed to `ConfigFiles`, `Watcher`, `Loader` and `Configs`. It
    gives an `Address`'s folder names and file name, its absolute path,
    which `messages.h` takes for log lines, and the staging names,
    `<name>.kdl.new` for a file and `<name>.Copy` for a folder, whose
    capital letter no app id or version has (R19). `Files` has no
    `PathOf`.
  - `repair.h`: `Decide(EntryFacts {kind, uid, gid, mode},
    EntryRule {kind, mode}, Owner, bool reserved_app_folder) -> Repair`.
    A `Repair` is none, create, chmod, replace by copy, move aside then
    create, or leave. The rules come from the spec's
    [Owners and modes](spec.md#owners-and-modes), R24, R28 and R76.
    `AfterFailedCopy(Repair) -> Repair` decides what a failed copy
    becomes (R24's move aside and rebuild), and `kRepairRounds` bounds
    how often one entry is repaired in one `Prepare`.
  - `aside.h`: `AsideName(name, utc_seconds, taken)` gives the
    `.broken-YYYYMMDDTHHMMSSZ[-n]` name. `Prune(name, entries)` gives the
    copies past the newest 3, counting only names of exactly that shape.
  - `access.h`: `AccessPolicy {app uid, systems, reserved ids}`, built in
    `main.cc` from `identities.h` and the bundle macros. Now: pinned-folders
    R40: `systems` is a list of `SystemIdentity {uid, bundle}`, each limited
    to its bundle alone (the display's and the pinned-places service's),
    where `display_uid` and `display_bundle` stood.
    `MayUse(uid, app_id)` is the [Access](spec.md#access) table and R76,
    and `ClassOf(uid) -> CapClass` is R40's cap class, the one place the
    cap's identity rule is decided.
  - `document.h`: the config file as a `kdl::Document`:
    - `CheckFile(text, version) -> std::expected<kdl::Document, Problem>`
      is R27: KDL, UTF-8, the size, and the last top-level `config` node
      with `schema`.
    - `ApplyWrites(doc, tree, Values, keys written, add missing)` is R23,
      R25 and R26. It replaces each written key's last node in place,
      replacing a non-group node along the path, and appends missing
      groups and keys in schema order.
    - `Rebase(new doc, written keys and values)` is R31's merge.
    - `DefaultDocument(tree)` makes a fresh document.
    - `Render(doc, app, name) -> std::expected<std::string, Problem>`
      writes the two header lines, then `kdl::Write`. A failure is a
      failed write (R40), never a file of the header alone.
  - `load.h`: `Loader(Files &, const Layout &, Log &)`, the one way a
    document is got, for an open and every reload alike. `Load(Address,
    const SchemaTree &, last stamp or none) -> LoadOutcome {kind,
    document, stamp, errno}` runs `Prepare`, then:
    - for a stamp, `Read` and `CheckFile` when the stamp is new or none
      was given, and R27's `MoveAside` then `Defaults` for a broken file.
      A `MoveAside` that fails makes the load `read-failed`, so nothing
      is written over the broken file and R41's retry follows;
    - for `missing`, `FindSource` and `Migrate` or `Defaults` (R33);
    - for `moved aside`, `Defaults` (R24, R28), never a migration.

    It logs their lines. Its kind is `unchanged`, `read`, `built` (made,
    so `write_now`), `read-failed` (R41) or `unreachable` (`Prepare`
    failed, R40).
  - `configs.h`: `Configs`, the registry by `Address`, the clients and
    the limits. It owns which client (`ClientRef {conn, handle}`) has
    which address open. Each entry is an `Entry`, which holds:
    - the schema and the clients that opened it with it, and the clients
      in conflict (R38), each with the schema it opened with. A write's
      paths are checked against its client's own schema, and one it lacks
      is `unknown key` (R39, R45);
    - the document, its stamp and its `Effective` values;
    - the keys written since the last read;
    - whether it has unwritten changes: keys a client wrote that aren't
      on disk, and, while a client holds it, keys R25 adds and a document
      an open built (`write_now`). Nothing else, a failed load included,
      makes changes unwritten, and once no client holds it only clients'
      keys count, so `Close` drops an entry with none (R40);
    - its state, and the due times that state acts on, each retry a
      `core::Backoff {1 s, 60 s}`:

      | State | Document | Due |
      | --- | --- | --- |
      | `current` | the file as last read or written | the debounce or write retry while changes are unwritten (R21, R40); the reload settle after a file event (R30) |
      | `read-failing` | after a `first` load, the defaults with the written keys; after any other, the values held with them (R41) | the read retry only; no write |
      | `unreachable` | the values held, served unchanged (R40) | the retry: a load, then a write only while changes are unwritten |

    `Entry` owns its state, its due times and its backoffs, with one
    `Due()`, one `Act(now)` and one `FileEvent(now)`, given the ports
    they need. `Configs::Tick` and `NextDue` only loop over the entries,
    so `NextDue` counts exactly the times `Tick` acts on, and no past
    time is left (R53).

    Every load goes through one step, `Load(LoadCause, now)`, with
    `LoadCause {first, open, file event, read retry, write}`. `first` is
    an open for which `Configs` makes the entry, or sets its schema
    afresh (R38); `open` is any other open, a client in conflict's
    included; `write` is the debounce, a close, `FlushAll` or a write
    retry; and an `unreachable` entry's retry is `write` while changes
    are unwritten and `read retry` otherwise. The cause decides three
    things:
    - the read: `first`, `open` and `read retry` pass no last stamp, so
      the file is read whatever its stamp, and the others read only a new
      stamp;
    - a scope root gone: logged as a failed write for `first`, `open` and
      `write`, and as a failed read for `file event` and `read retry`
      (R40);
    - a read that fails: `first` serves the defaults with the written
      keys, and every other cause keeps the values held (R41).

    An `open` load that changes the effective values sends `changed` to
    the clients already holding the entry, for the keys that changed, as
    a reload does (R30, R41).

    After every load that walked the tree, any kind but `unreachable`,
    whatever its cause, the step calls `Watch` for the address when a
    client holds it, since the load may have made its folders again
    (R30). A load's kind sets the state: `read-failed` gives
    `read-failing`, `unreachable` gives `unreachable`, and the rest
    `current`. A write first takes `StampOf`; a stamp unlike the last,
    none included, means a load first (R31), and an `unreachable` entry
    always loads first, since the walk is what it lacks (the spike found
    a retry that wrote with no walk and failed for ever). The write goes
    ahead only when the load leaves the entry `current` and changes are
    unwritten. A write that fails leaves the changes unwritten and the
    entry `current`, with the write retry due.

    `Open`, `Write`, `Close`, `CloseAll(conn)`, `Holds(ClientRef)`,
    `OpenOn(conn)`, `FileEvent`, `Tick`, `FlushAll` (R52) and `NextDue`.
    Each call returns its outcome with the `changed` notices it caused,
    with no out parameter. Its types are its own: keys as `PathValue
    {path, Value}`, and problems as `OpenProblem {too many for the app,
    too many names, too many kept}` and `WriteProblem {values too large,
    unknown key}`, never the protocol's types. An entry lives while a
    client has it open or it holds unwritten changes, and is unwatched
    once no client has it open. `Configs` never sees a uid: `Open` takes
    the caller's `CapClass {app, exempt, other}`, which the `Hub` gets
    from `AccessPolicy::ClassOf(uid)` (`exempt` being uid 0 and each system
    identity, `display` and `pinned-places`: pinned-folders R40), and `Configs` keeps it with the client's `ClientRef` for
    `Write`. Each `Entry` records the class of the last client write it
    holds unwritten, and a `last_write_failed` flag that a failed write
    sets and a successful one clears. `Entry::Failing()` (R40) is
    derived, never stored: client keys unwritten, and `last_write_failed`
    or a state other than `current` (`unreachable`'s failed walk,
    `read-failing`'s failed read). A `current` entry waiting out the
    debounce with no failed write is not failing. `Open` of an
    address it doesn't hold counts the failing entries afresh, with no
    running counter, and gives `too many kept` (R40) at 64 in all, or at
    48 recorded `app` when an `app` client opens, and never for
    `exempt`. `Close` never drops changes, so the kept entries may pass
    64, bounded by the open limits.
  - `outbox.h`: `Outbox`, one per connection. It holds unsent replies,
    merging a handle's held `changed` events by key (R46), and says when
    more than 64 or more than 256 KiB are held.
  - `hub.h`: `Hub(Configs &, AccessPolicy, Log &)`:
    - The events it takes, each with the time but `Closed`, are
      `Accepted(conn, Uid, now) -> bool` (false past 128 connections, or
      past 96 from `app` and the uids `AccessPolicy` gives no app id,
      counted together), `Received(conn, Packet, now)`, `HungUp(conn,
      now)`, `Flushed(conn, now)` (the edge sent what it could, so R46's
      limits are checked), `Closed(conn)`, `FileChanged(Address, now)`
      and `Tick(now)`. `FileChanged` calls `Configs::FileEvent`, which
      only marks the reload; the `changed` messages come from `Tick`
      after the settle (R30).
    - It gives back `Front` and `Pop` of a connection's outbox,
      `TakeDirty()` (the connections with something new to send),
      `TakeEnded()` and `NextDue()`.
    - It applies R42 to R48: `hello` first and within 5 s, the version,
      access, handles (asking `Configs::Holds`), the per-connection
      limits, and 1000 writes a second. It passes `Configs::Open` the
      connection's `ClassOf(uid)`, kept with its uid. It maps `Configs`' problems to
      refusals, or for an unknown key to the end of the connection
      (R39), and the protocol's `KeyValue`s to `PathValue`s.
  - `messages.h`: every line of [Messages](spec.md#messages). It is the
    one place client text enters a line, and writes an app id that isn't
    one as `an invalid app id`.

### Server edges: `<C>/service/sys/`

- **Job:** R20, R22, R24's and R28's file operations, R30's inotify, R46's
  sends, R50, R51.
- **Depends on:** `core/`, `file/`, `service/core/`, `kit/`, libc, the
  kernel's UAPI, and `<sandbox.h>`.
- **Interface:**
  - `tree.{h,cc}`: walks from a scope root's descriptor with `openat`,
    `fstatat` and `mkdirat`, `O_NOFOLLOW` and `AT_SYMLINK_NOFOLLOW`, never
    by path (R22). At each entry it gathers `EntryFacts`, applies
    `repair.h`'s decision, and after a failed copy `AfterFailedCopy`'s,
    and logs through `messages.h`. It decides nothing itself.
    - Folders are made 0700, then fixed through their descriptor, as the
      the device helper's runtime folder is.
    - A file's mode is fixed by name with `fchmodat(…,
      AT_SYMLINK_NOFOLLOW)`, which works on a mode-0000 file the server
      can't open. musl 1.2.6's wrapper calls `fchmodat2` first, so it
      needs no /proc and no raw syscall (spike).
  - `copy.{h,cc}`: R24's replacement:
    - A file is copied into its staging name (`layout.h`), then the old
      one is moved aside and the copy renamed into place. A step that
      fails removes the staging copy.
    - A folder is copied the same way, recursively, one open folder per
      level and at most 16 levels (R24). Unreadable entries, symlinks,
      other kinds and entries deeper than that stay in the moved-aside
      folder.
    - Removing a folder, a leftover `.kdl.new` (R20), a leftover staging
      copy or a pruned moved-aside copy, descends by descriptor at most
      64 levels (Limits). A staging name still taken then fails the write
      or `Prepare` that needs it, as any failed write or walk (R40).
  - Every regular file the server reads, in `Read`, `FindSource` and the
    copy, is opened by one helper, `tree.h`'s `OpenRegular`, with `O_RDONLY | O_NOFOLLOW |
    O_NONBLOCK | O_CLOEXEC` and `fstat`ed. It must be a regular file,
    with the `st_dev` and `st_ino` of the walk's `fstatat` where one chose
    it, and at most the file limit and one byte is read. Anything else is
    a file it can't read, so another uid's folder can't stall the loop
    with a FIFO or a growing file.
  - `config_files.{h,cc}`: `ConfigFiles`, the `Files` port:
    - It is made from the `Layout` and a `Tree`, which holds the `Owner`,
      the clock, the reserved-app test and the `Log`. It opens the root afresh
      on each call, so a root
      that comes back is found (R40).
    - `Write` creates `<name>.kdl.new` with `O_CREAT | O_EXCL |
      O_NOFOLLOW`, mode 0644, then writes it, `fsync`s it, renames it over
      the file, `fstat`s it for the stamp, then `fsync`s the folder (R20).
    - `Write` is a `Flush` of one item. `Flush` runs the steps in three
      phases over a batch (see the port): every staging file is written,
      then each is `fsync`ed, renamed and stamped (`Commit`), and the
      folders are `fsync`ed once each, after every rename. Its `fsync` is a
      function the constructor takes, `::fsync` by default, so a test
      sees every sync.
    - `Prepare` removes a leftover `.kdl.new` of any kind, and a leftover
      `.Copy` of any kind beside each folder it checks (R24).
  - `watcher.{h,cc}`: `Watcher` over one `inotify` descriptor:
    - It watches the scope root, the app folder and the version folder of
      each watched address, by absolute path with `IN_ONLYDIR |
      IN_DONT_FOLLOW`.
    - It shares a watch descriptor between addresses that share a folder,
      and keeps every path that names a descriptor.
    - An event that names the next component or the file, or is the
      folder's own delete or move, gives the address, which `service.cc`
      passes to `Hub::FileChanged`. A folder's own `IN_MOVE_SELF`,
      `IN_DELETE_SELF` or `IN_IGNORED` also removes its descriptor and
      every path that names it. `IN_Q_OVERFLOW` gives every watched
      address.
    - `Configs` calls `Watch` after every load that walks the tree, since
      a folder may be new: `Watch` calls `inotify_add_watch` for each
      folder every time, and re-keys the path when the kernel gives
      another descriptor.
  - `sandbox_rules.cc`, in `<C>/server/` beside `main.cc` so that the test
    kinds, which link every `service/sys/` file, link no sandbox:
    `EnterSandbox()`, with the allow-list (see Testing).
  - `server.{h,cc}`: `Server(loop, listener, Hub &, Configs &, Watcher
    &, socket path)` and `Run()`, which the integration test runs
    without the sandbox. It watches the listener, each connection, the
    watcher and the timer. It feeds `Hub`, turning each `kit::Incoming`
    into a `Packet`. For each of `TakeDirty()`'s connections it sends
    the outbox until `EAGAIN`, then calls `SetWritable(fd, true)` and
    `Hub::Flushed`. It `Unwatch`es and closes `TakeEnded()`'s
    connections, calling `Hub::Closed`, and arms the timer at
    `NextDue()`. It reads a connection before it sends to it. A send that
    fails for good (`EPIPE` or `ECONNRESET`: a closing client has shut
    its reading side, R12) drops what is held for that connection and
    reads what the peer left, so its last `write` and `close` are heard;
    the connection ends when the receive side sees the peer gone. Any
    other send error ends the connection once what the peer sent is
    read. After the loop returns on
    `SIGTERM`, it calls
    `FlushAll`, then removes the socket (R52).
  - `socket.{h,cc}`: R50's clearing of the socket's path, then `kit::Bind`
    with mode 0666 and `Listen`, logging through the `Log &` it is given.
  - `locations.{h,cc}`: the `ScopeRoots` and the socket's path from
    `paths.h`'s formats, and `IsEditionId`.
  - `log.{h,cc}`: `StderrLog`, the `Log` port, made once in `main.cc`
    and passed to every part, and the fatal line `<what failed>:
    <strerror>`.

### Server program: `<C>/service/main.cc`

- **Job:** R49 to R52 wired together.
- **Interface:** these steps, in order:
  1. `kit::BlockTermination`, and set `SIGHUP` to `SIG_IGN`.
  2. Make the one `StderrLog`. Check that the argument is an edition id
     (`IsEditionId`), or print the usage line of Messages and exit 1.
  3. Build `ScopeRoots` from `locations` and the one `Layout` from them,
     `AccessPolicy` from `identities.h` and the bundle macros, and the
     `Owner` from `geteuid` and `getegid`.
  4. Make the loop and the watcher.
  5. Bind and listen (R50).
  6. `EnterSandbox` (R51).
  7. `Server::Run`, then exit 0. A fatal error prints `log`'s fatal line
     and exits 1.

  It includes only our layers' headers and `<solibre/…>`.

### Probe: `<C>/probe/`

- **Job:** R60.
- **Interface:**
  - `probe/core/` holds the whole command flow, pure:
    - `VersionOf(args)` gives the version a command line names, and
      `ParseCommand(args, keys) -> std::optional<Command>` takes the keys
      of that version by `KeyId`, each a `KeySpec` (the spike: the version
      has to be known before the keys are). A `set` value is parsed by
      wrapping it as a KDL node and calling `file/fixup`'s `ReadKey`.
    - `RunCommand(Command, keys, ProbeConfig &, Output &) -> int`, giving
      the exit status 0 to 3 and every line Probe lists. The `show` lines
      use `file/fixup`'s `ValueText`.
    - `RunProbe(args, ProbeOpener &, Output &) -> int` is the whole run:
      `VersionOf`, the opener's `Keys`, `ParseCommand`, the opener's
      `Open` and `RunCommand`, in that order, so a usage error prints its
      line with no connection made. The usage line, an open that fails
      and every other line and status are decided here.
    - `ProbeOpener`, a port the sys side implements: `Keys(version) ->
      std::vector<KeySpec>`, from the version's schema with no
      connection, and `Open(version) -> std::unique_ptr<ProbeConfig>`, or
      none when Open fails.
    - `ProbeConfig`, the port the sys side implements: the values by
      `KeyId`, never the keys, `Set(path values) -> rejected paths`,
      `WaitSynced(deadline) -> bool` and `WaitChange(deadline) ->
      std::optional<changed paths>`.
  - `probe/sys/`: the two versions' structs and schemas, the
    `ProbeOpener` that gives a version's keys from its schema through
    `sys/internal.h` and opens it, and
    `ProbeConfig` over `Config<T>`, `sys/internal.h`'s keys by `KeyId`,
    and one `epoll` made once that holds `EventFd()`, calling
    `Dispatch()`.
  - `main.cc` calls `RunProbe` with `probe/sys`'s opener and exits with
    its status.
- **Depends on:** `config.h`, `sys/internal.h`, `core/`, `file/`, `kit/`,
  the library's archive.

### Bundle files

- **Job:** R65. `manifest.kdl` holds one comment.

### Init: `src/commands/org.solibre.init/`

- **Job:** R49, R54 to R57, display-core R33 to R37 kept as they are, in
  C99.
- **Interface:**
  - `core/services.{h,c}` replaces `core/display.{h,c}`. It is pure, with
    no allocation:
    - It works over a table of `struct service_rule {group, needs,
      policy}`, where `needs` is the row that must be running first and
      `-1` means none. `SERVICE_FAILS_GROUP` is display-core R35's policy:
      3 quick ends, or a start failure, fail the group. `SERVICE_BACKS_OFF`
      is R56's policy.
    - It provides `services_next(s, now, &which, &wait)`, which gives
      `START`, `SIGNAL`, `RELEASE` (the failed group's) or `WAIT`, and the
      table order is the start order.
    - It also provides `services_started`, `services_start_failed(s, which,
      now)` and `services_ended(s, pid, now)`. Each gives what to print as
      a `struct service_notes {bool cannot_start, keeps_failing,
      group_failed;}`, any of them together: `cannot_start` for the first
      in a run, `keeps_failing` once until a 10 s run, and `group_failed`.
      The steps print each one set, in that order.
    - `services_signalled`, `services_released` and `services_stop` (R56's
      shutdown, display-core R37) complete the set.
  - `steps/services.{h,c}` replaces `steps/display.{h,c}`. It holds one
    table of `struct service_row`, in order: config server, device helper,
    process helper, display core. Each row gives its `service_rule`, its program and
    bundle, its identity, its texts, its argv (the config server's is the
    edition id), and three optional hooks. `services_init` copies the
    table's rules into `struct services`, which the loop's frame owns, so
    no file-scope state holds them, and the enum that names the rows is
    `service_index`:
    - `prepare`, run once per boot before the loop by
      `services_step_prepare(p, edition)`: the config server's does R54,
      printing a failure and going on;
    - `before_start`: the config server's makes R55's folder, and its
      failure is a start failure;
    - `on_release`: the display group's flushes `tty1` as now.

    The generic start, signal and release steps name no service, and
    every path a step builds with `snprintf` is checked for truncation,
    a truncated one being a failure.
  - `sys/owners.{h,c}`: `owners_give(path, uid, gid, mode)` (R54) opens
    the path with `O_DIRECTORY | O_NOFOLLOW`, then `fchown`s and `fchmod`s
    it. `owners_make_folder(path, uid, gid, mode)` (R55) removes a
    non-folder or a link at the path, makes the folder 0700 when it's
    missing, then gives it.
  - `steps/console-shells.c`: `console_shells_supervise(p, edition)`. It
    calls `services_step_prepare` after `pid1_disable_cad`, and drives
    `services_next` where it drove `display_next`.
    `edition-init-steps.c` passes the session's edition.
  - `INIT_CPPFLAGS` gains `SOLIBRE_CONFIG_BUNDLE` and
    `SOLIBRE_CONFIG_SERVICE_COMMAND`, and `identities.h` gains
    `SOLIBRE_IDENTITY_CONFIG_UID` and `SOLIBRE_IDENTITY_CONFIG_GID`.

### Build: the Makefile, `config/`

- **Job:** R59's archives, R63, R64, R66, R67, R72.
- **Interface:**
  - **Constants:** `CONFIG_BUNDLE`, `CONFIG_SERVICE_COMMAND`,
    `CONFIG_PROBE_COMMAND`, `SERVICE_KIT_BUNDLE`, and `ACCOUNTS_BUNDLE`
    (`org.solibre.accounts`, for R76).
    `CONFIG_FILES := config-service:0755 config-probe:0755 manifest.kdl:0644`.
  - **Stamp rules,** each with its work folder, flags file and the
    toolchain's digests, as `kdl` has:
    - `service-kit`: `libservicekit.a`.
    - `config-lib`: `libconfig.a`, from every `core/*.cc` and `sys/*.cc`
      by wildcard, with no list of names. An app links `libconfig.a` then
      `libservicekit.a`, and nothing else. `file/` is compiled into the
      server and the probe only.
    - `config-service`: `server/`, `core/`, `file/`, `libkdl.a`,
      `libservicekit.a` and `libsandbox.a`, linked with libc++ only.
    - `config-probe`: `probe/`, `file/`, `libconfig.a`, `libkdl.a` and
      `libservicekit.a`.

    The display-core rule links `libservicekit.a`; the helpers link none.
    `STAGE_EDITION` stages `services/org.solibre.config/`.

    `_config` also links a small app (`src/services/org.solibre.config/tests/link/app.cc`)
    with `libconfig.a` then `libservicekit.a` and nothing else, so R59's
    promise is a build step and not only a rule.
  - **Test kinds:**

    | Kind | Layers |
    | --- | --- |
    | `kit` | `kit` |
    | `config-core` | `core` |
    | `config-file` | `core`, `file` |
    | `config-sys` | `core`, `sys` |
    | `config-service-core` | `core`, `file`, `service/core` |
    | `config-service-sys` | `core`, `file`, `service/core`, `service/sys` |
    | `config-integration` | all five |
    | `config-probe` | `core`, `file`, `probe/core` |

    `CXX_ALSO_<kind>` adds the KDL sources and the kit.
    `kdl-core` gains `test_writer`. `_compile-fail` compiles each
    `src/services/org.solibre.config/tests/compile-fail/*.cc` and passes only when every
    one fails with a diagnostic naming its concept (R2).
  - **`config/`:**
    - `identities.kdl` gains R66's line.
    - `paths.kdl` gains R67's `file "socket"`.
    - `kernel.config` sets `CONFIG_INOTIFY_USER=y`.

### Smoke test: `scripts/smoke-config.sh`

- **Job:** R61, Q3.
- **Interface:** sourced like `smoke-display.sh`. It has one step function
  per row of [Smoke test](spec.md#smoke-test), each sending shell lines and
  timing its probe runs against Q3. `smoke-test.sh`'s `SESSION_STEPS`
  gains the rows after `display falls back`, and its whole-log checks gain
  the `keeps failing` line.

### Gates and tests

- **Job:** [Testing](#testing), [Boundary rules](#boundary-rules), Q1, Q2,
  Q6.
- **Interface:**
  - `scripts/check`:
    - `CXX_FOLDERS` gains `<C>`, `<K>` and their tests, and
      `.clang-format` links go in the new folders.
    - The new `check-lines.sh` rules run.
    - `_compile-fail` runs.
    - `# No guide` lines cover the corpora and the `Doxyfile`.
    - A `docs` step runs `make docs` when a commit changes a bundle's
      public header or `Doxyfile`, so an undocumented public call fails the
      commit (R77).
  - The Makefile's `docs` target runs Doxygen in the dev container for
    every bundle with a `docs/Doxyfile`; the `make targets` audit step
    dry-runs it. The Dockerfile pins `doxygen`.
  - `.clang-tidy`'s `HeaderFilterRegex` gains both bundles.
  - `scripts/audit`:
    - `fuzz` adds `fuzz_client_message` (over `DecodeClient`) and
      `fuzz_kdl_round_trip` (Q2's two equalities, through a test-support
      `Equal(Document, Document)` that follows R58).
    - Mull, jscpd and lizard cover the new C++.
  - `gcovr.cfg` adds both bundles and the writer.

### Documents

- **Job:** R43's and R70's usage docs, R66, R68, R69, R71, R73, R77, R78.
- Each document is edited in the commit of the part it describes:
  - the bundle's `src/services/org.solibre.config/docs/`: `README.md`, `tutorial.md`,
    `how-to.md`, `reference.md` and `explanation.md`, each section of the
    old guide on one page (R70);
  - `src/services/org.solibre.config/docs/Doxyfile`, which covers `config.h` and
    `core/types.h` without `detail::`, warns of every undocumented public
    declaration and fails on a warning, and writes
    `build/docs/org.solibre.config/html/` (R77);
  - `docs/README.md`, the global index (R78);
  - the README;
  - process-identities' table;
  - filesystem-hierarchy's Out of scope, Formats, tree and R26;
  - gui.md's Protocol;
  - display-core's R32;
  - console-shell's R25, Edition layout and Smoke test.

  Each spec edit gets a change log row. display-core's design gets a
  change log row for the kit move.

## Boundary types

- **App to library:** `T`, `Options`, `Error`, and `ChangedKeys`. The
  typed bindings in `config.h` turn `T` into a list of `Value`s and back,
  and nowhere else does.
- **Typed half to untyped half:** the facade's `SchemaBuilder` calls,
  `SchemaData`, `std::span<const Value>` indexed by `KeyId`, an Edit's
  changed keys as `{KeyId, Value}` pairs, and `detail::Event`.
  `sys/facade.cc` turns these
  into `SchemaTree` and `core::Values`.
- **Library to server:** `core/protocol`'s messages, one per
  `SOCK_SEQPACKET` packet: `opened` carries values by `KeyId`, and
  `write`, `written` and `changed` key paths with values. They are
  decoded once, by `DecodeClient` on the
  server and `DecodeService` in the library. The server takes the caller's
  uid from `SO_PEERCRED` at `Accept`, never from a message.
- **Server edge to core:** `ports.h`'s `Packet` and `Uid`, made in
  `service.cc` from `kit::Incoming` and `Accept`'s uid, connection ids,
  addresses from the watcher, and `Stamp`, text and errno from the
  `Files` port. No kit type reaches `service/core/`.
- **Text to document to values:** `document.h`'s `CheckFile` turns text
  into a `kdl::Document`, and `file/fixup` turns its `config` node into
  `Values`. `Render` and `kdl::Write` go the other way.
- **Kernel to watcher:** inotify events, which become `Address`es in
  `watcher.cc`, which decides nothing more.
- **Init to the server:** a service start with argv `config-service
  <edition-id>`. It ends by `SIGCHLD`.

## Flows

- **Server start** (R49 to R51, R55): init makes the runtime folder, then
  service-starts the server. `main.cc` blocks `SIGTERM`, ignores `SIGHUP`,
  makes the loop and the watcher, clears the socket's path, binds,
  listens, enters the sandbox and runs.
- **Open** (R4, R5, R24 to R29, R32 to R34, R38, R42, R44):
  1. The library checks the names, then connects and sends `hello`. The
     `Hub` checks access and sends `welcome`.
  2. The library sends `open`. The `Hub` checks the names, the schema and
     the limits.
  3. `Configs::Open` loads with the cause `first` for an address it
     doesn't hold or whose schema it sets afresh, and `open` otherwise,
     so a held config's failed read keeps the values held (R41).
     `Loader::Load` calls `Files::Prepare`.
     A file whose stamp is new is read and checked with `CheckFile`. A
     broken file is moved aside and the defaults used, and so is a file
     `Prepare` moved aside. With no file, `FindSource` then `Migrate`, or
     the defaults. Either way an immediate `Write` follows.
  4. `Effective` gives the values, logging each invalid key. `Watch`
     starts, and the `Hub` sends `opened`.
- **Edit** (R7 to R10, R37, R39, R75):
  1. `Config::Edit` copies `T`, calls `fn` on the copy, and gives
     `Session::Edit` the keys whose value `fn` changed.
     `ClientSession::Edit` validates them over `Current()`, applies the
     R8 limit
     and marks the keys pending. A merged send goes out after 50 ms.
  2. The `Hub` sends the `write` to `Configs::Write`, which validates each
     key, applies it to the document, records the written keys and starts
     the debounce.
  3. A `changed` goes to every other client, and `written` goes back with
     the rejected keys.
- **Write to disk** (R20, R21, R31, R40, R41): the timer calls
  `Configs::Tick` for a `current` entry. A `StampOf` unlike the last
  stamp means `Load` then `Rebase` the written keys, and no write unless
  the entry is still `current`. Then `Render` and `Write`, with no repair
  walk. A failure starts the backoff.
- **Hand edit** (R30, Q3): the watcher's event reaches `Hub::FileChanged`,
  which marks the config, with a reload due once 200 ms pass with no
  event, and at most 800 ms after the first, so a burst such as `sed -i`'s
  gives one reload.
  `Load` repairs, and a new stamp leads to `Read`, `Effective` and
  `Diff`. Each client gets one `changed`. The server's own renames give its
  own stamp, so they make no event.
- **Reconnect** (R15 to R18): the socket is lost and the session waits
  out its backoff. It then connects, sends `hello` and `open`, and gets
  `opened`. It re-sends the unacknowledged edits, merged, and the
  listeners get one change event.
- **Shutdown** (R52, Q4): `SIGTERM` ends `Run`, then `FlushAll`, which
  hands every unwritten entry's text to `Files::Flush` in batches of at
  most 64, so the descriptors held stay few (one `fsync` per file and one
  per folder, after every file of the batch is written), then tries the
  entries that failed in a second round, then the socket is removed and
  the server exits 0. `SIGHUP` is ignored.
- **Init** (R54 to R57): before the loop, `services_step_prepare` gives
  the roots. The loop starts the config server, then the device helper, the process
  helper and the display core. Ends are given to `services_ended`, and the backoff
  and the messages follow its answer.

## State and concurrency

Every process here has one thread.

- **Server:**
  - `Hub` owns each connection's state: its uid, app id, version, hello
    deadline, write rate and `Outbox`. It keeps no handle map: it asks
    `Configs::Holds`, and gets a connection's open count from `OpenOn`.
  - `Configs` owns every open config's state and which client has which
    config open. `Watcher` owns the inotify descriptor and its watch
    table.
  - Writes run on the loop's one thread, each with two `fsync`s (but a
    `FlushAll` syncs each folder once), so a
    burst of due writes delays every reply by their sum. That stall is
    accepted for the handful of configs a session writes at once; no
    worker thread is added.
  - `service.cc` owns each connection's `UniqueFd` and the listener.
  - `ConfigFiles` holds no descriptor between calls: each call opens what
    it walks, and `UniqueFd`s close it.
- **Library:**
  - `Config<T>` owns `T`, its listeners and its `detail::Session`, whose
    pimpl owns the `Engine`.
  - The `Engine` owns the socket, the `timerfd`, the `epoll` descriptor
    and the `ClientSession`, which owns the logical state.
  - Listeners run only inside `Dispatch`, on the caller's thread.
- **Init:** the services and console supervisors are plain structs in the
  loop's frame, as now.

## Errors

- **KDL:** `std::expected<…, ParseError>` and `std::expected<…,
  WriteError>`.
- **Core and server core:** `std::expected` or variant results with typed
  problems. The `Files` port carries an errno as a plain `int`, which the
  core only hands to `messages.h` for R40's and R41's `<strerror>`; it
  never decides on its value.
- **Edges:** sys code gives `std::expected<T, int>` errnos, and names the
  failing step when it logs.
- **Log lines:** composed only in `messages.h`, and written through the
  `Log` port by every part given it: `Loader`, `Configs`, the `Hub`,
  `service/sys/tree`, `config_files` and `socket`.
- **The `Hub`:** the only place a problem becomes a refusal or the end of
  a connection. No other refusal leaves the server (R48).
- **The library:** Open's `std::expected<Config, Error>` is its only
  failure. Everything else becomes the session's state: served values,
  R18's line.
- **Programs:** `main.cc` turns startup failures into R50's line or
  `<what failed>: <strerror>` and exit 1. Allocation failure ends the
  process, as libc++ does without exceptions.
- **Init:** negative errnos, printed by the steps through `console_say`.

## Dependencies

- **No third-party library.** Our KDL library and the sandbox are linked
  statically.
- **Linux:** the vendored 7.3.3 has `fchmodat2` (Linux 6.6 and later),
  inotify, `signalfd`, `timerfd` and `SO_PEERCRED`.
- **libFuzzer, ASan, UBSan:** Clang 18's runtime in the image, linked as
  display-core's harnesses are.
- **Guides:** none beyond the brief's.

## Testing

- **Gate, native, under ASan and UBSan and again for coverage:**
  - **`kdl-core`:** `test_writer` covers escapes, identifiers, every
    value kind, the nesting error and non-UTF-8. It also round-trips every
    vendored conformance case through R58's two equalities.
  - **`kit`:** `test_event_loop`, `test_seqpacket` and `test_clock`,
    moved from display, with `Connect`, `Unwatch` and `SetWritable`
    added. The loop's existing cases stay unchanged.
  - **`config-core`:** one test per module:
    - every schema rule in order;
    - each type's validity;
    - `Diff`'s order;
    - `Backoff`'s doubling, cap and reset;
    - every protocol message, encoded and decoded, and every rejection;
    - `ClientSession` over scripted messages and times: R5, R7 to R18, R74
      and R75 with two sessions.
  - **`config-file`:** each row of the type table, read and written;
    each migration and conversion row, and R34's chain, including
    versions 1 and 3 stored and 2 asked for.
  - **`config-service-core`:** `repair`, `aside`, `access`, `layout` and
    `document` (R23, R25 to R27, R29, R31), each on its own. `Loader`,
    `Configs` and `Hub` run against fake `Files`, `Watches` and `Log`.
    They cover each load kind, each `Prepared` outcome (a moved-aside
    file with an older version stored is built from the defaults) and a
    failed `MoveAside`; each state's transitions and each `LoadCause`,
    `first` included; an `open` of a held config whose read fails with
    `EIO`, which keeps serving every client the values held, and one
    whose read finds new values, which sends `changed` to the clients
    already holding it; the cap counted afresh from the entries' classes;
    64 configs written within one debounce on a healthy disk refusing no
    open, and an entry counting from its first failed write, or from
    becoming `unreachable` or `read-failing` with client keys unwritten,
    until a write succeeds;
    `NextDue` never giving a past time twice; `Watch` after a write's or
    a retry's load that made the folders again; a reload's unreachable
    retry past the root's return, with no write and no `cannot write`;
    64 opens and closes during an outage with nothing written, leaving
    none kept; configs held and written during an outage counting at the
    next open, closes past 64 keeping every change, `app` refused at 48
    by `app`'s writes while root and `display` still open; R21's timing, R37 to R48, R76, the backoff and
    `FlushAll`.
  - **`config-service-sys`:** `test_tree`, `test_copy`, `test_config_files`
    and `test_watcher`, on real files in `TESTDIR`. The test runs as root
    and makes entries owned by other uids. `test_watcher` covers in-place
    writes, renames, deletes and folder deletes, and a watched folder
    renamed away and made again, then its file edited. `test_copy` has a
    neighbouring `<app>.new` app folder that a repair leaves alone.
    `test_config_files` finds a FIFO, and a file swapped after the
    walk's stat, unreadable without blocking. It pins `Flush`: every
    staging file exists before the first `fsync`, each folder is synced
    once and after every rename, and a failing item leaves the others
    written. The core's fake `Files` pins `FlushAll`'s chunks of 64 and the retry round.
  - **`config-integration`:** `test_service` forks the server, running
    `Server::Run` without the sandbox. Its child drops to an unused uid, so
    the server has no capability and doesn't own the test's other entries.
    Library clients run in children set to uids 0, 100, 102 and another.
    It covers R4 to R48, R52 and R74 to R76 against a temporary scope root
    and socket, including:
    - R75 with two clients;
    - R33 with versions 1 and 3 stored;
    - R76 with a reserved folder owned by root;
    - R52 with `SIGTERM` then `SIGHUP`;
    - Q4's 64 unwritten configs.

    - R6 to R14 through two clients and a manual-save one: the merge of
      Edits within 50 ms, `Save`, `Reset`, the listeners' order, no event
      for a Config's own Edit, `EventFd`, R12's last send, R8's limit on
      nine large strings;
    - R15 to R17 over a server restart, and R18's line for an `open`
      refused `limit` on a reconnect, with nothing sent after it;
    - R18's line for a `write` refused `limit`, from a manual-save Config
      whose `Edit` and `Save` loop passes 1000 writes in a second;
    - R16's drop past 256 KiB unsent, with the server held by `SIGSTOP`
      while a Config's large Edits fill its socket: the connection is
      replaced and the merged Edits reach the server on the new one;
    - R21's second and the write at once on close; R22 with a link at the
      app folder; R23 and R29 with unknown nodes and repeated ones; R31
      with a hand edit as a write falls due; R34 to R36 with a schema of
      steps from 1 and from 2, a failing `Convert` and a schema with no
      step (the lines are read from the server's log file);
    - R37, R39 and R44 to R46 with a client that speaks the protocol by
      hand: a key named twice, a rejected key named once, the highest
      shared version and `unsupported-version`, six kinds of message that
      end a connection with no reply, a client that never reads (ended
      past 64 held replies while the server answers others) and one
      whose change events merge, never ending it;
    - R19's names in a fresh config's folders;
    - R41, with the server's `Files` wrapped in one that forwards every
      call but fails `Read` with an I/O error while a marker file exists:
      the defaults and a client's write are served, the file is left as it
      was, the line is logged, and once reads work the write is merged and
      the changed key is heard;
    - R12 and R21 with a client that shuts its reading side and has its
      last `write` and `close` unread while the server sends to it first.

    The scenarios wait on what they can see, with long limits that cost
    nothing when met, and a server is held with `SIGSTOP` where a check
    needs an order (R31's overdue write before the reload, R12's send
    before the read), so none depends on how fast the host is.

    What it leaves out needs init, QEMU, or a message the real server never
    sends: R49, R51 and R53 (init and the sandbox); and what `config-sys`
    covers with a scripted server: R16's drop on a message the library
    can't decode or that doesn't fit its schema, and R18's refusal of
    `hello` with `unsupported-version`. R18's `write` refusal is reached
    through the server's limit of 1000 writes a second.
  - **`config-sys`:** `test_engine` against a scripted server on a socket
    pair. It covers `EventFd` readiness, Open's 1 second wait, the
    non-blocking sends and R18's line; two `changed` in one Dispatch
    whose first listener edits another key, so the second listener sees
    that Edit and the write carries that key alone; a one-capture
    listener that calls `OnChange`; and a value of the right kind that
    fails the library's checks, served as the default with no drop
    (R16). `test_facade` covers
    `SchemaBuilder::Build` and `Session` through `config.h`.
  - **`config-probe`:** command parsing, and `RunProbe` against a fake
    `ProbeOpener` and `ProbeConfig`: every line, the usage line (with no
    `Open` called) and an open that fails included, and each exit status.
  - **Init:** `core/test_services` covers both policies, display-core R33
    to R37's cases kept, R56, and the notes that come together: a start
    failure that fails the group, and one that is also the third quick
    end in a row. `steps/test_services` and
    `steps/test_console_shells` run against fakes, with a fake
    `sys/owners` (R54, R55).
  - **Compile-fail:** `_compile-fail` has one file per case of R2.
  - **Bats:** `check_lines.bats` covers each new rule,
    `make_noop_build.bats` and `smoke_test.bats` cover the config steps,
    and `manifests.bats` covers R65.
- **Audit:** `edition_image.bats` (R63, and R51's `NEEDED` list),
  `component_rebuilds.bats` (R64), `fuzz` (Q2), Mull, and the smoke test.
- **Left out of the floor (Q1):** `service/main.cc`,
  `service/sandbox_rules.cc` (the sandbox isn't entered under ASan) and
  `probe/main.cc`. The smoke steps prove them.
- **To prove in the spike:**
  1. **Owner repair without capabilities:** as `config`, rename a
     root-owned file, and a root-owned folder, aside within a
     `config`-owned folder; copy what's readable; and rebuild a root-owned
     file of mode 0600 from the defaults. Also check the case after
     `sed -i` as root leaves `probe.kdl` root-owned (`config hand edit`'s
     `104 104 644`).
  2. **Modes:** `fchmodat2` with `AT_SYMLINK_NOFOLLOW` on a mode-0000
     file owned by `config`, through musl 1.2.6, falling back to the raw
     syscall if musl's wrapper needs `/proc`. Also `fchmod` on a 0777
     folder (`config heals`).
  3. **inotify:**
     - the events for `printf >`, `sed -i`, `rm`, and `rm -rf` of the
       version folder and of the app folder;
     - watching by absolute path with `IN_DONT_FOLLOW`, against watching
       `/virtual/processes/self/fd/<n>`;
     - shared watch descriptors;
     - the 200 ms settle against R30's 1 second;
     - stamps telling own writes from edits on btrfs, `ctime` after
       `rename` included.
  4. **The sandbox's allow-list** for musl and libc++. The candidates:
     - files: `read`, `write`, `writev`, `close`, `openat`, `newfstatat`
       or `statx`, `fstat`, `getdents64`, `mkdirat`, `unlinkat`,
       `renameat2`, `fchmod`, `fchmodat2`, `fsync`;
     - sockets and waiting: `epoll_pwait`, `epoll_ctl`, `timerfd_settime`,
       `accept4`, `recvmsg`, `sendmsg`, `getsockopt`;
     - inotify: `inotify_add_watch`, `inotify_rm_watch`;
     - process: `clock_gettime`, `mmap`, `munmap`, `mremap`, `brk`,
       `madvise`, `rt_sigprocmask`, `exit_group`;
     - `ioctl` failing with `ENOTTY`.

     The spike's list, which the whole smoke test ran under, adds `lseek`,
     `dup`, `fcntl` (for `fdopendir`), `renameat` and `epoll_wait` (musl on
     x86-64 uses these, not `statx`) to the candidates, and is `read`, `write`, `writev`,
     `close`, `openat`, `newfstatat`, `fstat`, `getdents64`, `mkdirat`,
     `unlinkat`, `renameat`, `renameat2`, `fchmod`, `fchmodat2`, `fsync`,
     `lseek`, `dup`, `fcntl`, `epoll_wait`, `epoll_pwait`, `epoll_ctl`,
     `timerfd_settime`, `accept4`, `recvmsg`, `recvfrom`, `sendmsg`,
     `getsockopt`,
     `inotify_add_watch`, `inotify_rm_watch`, `clock_gettime`, `mmap`,
     `munmap`, `mremap`, `brk`, `madvise`, `rt_sigprocmask`, `exit_group`,
     and `ioctl` failing with `ENOTTY`. A trace build (a SIGSYS handler
     instead of the kill) found no other call over the whole smoke test;
     the rebuild adds `recvfrom` (see the change log).
  5. **Hand-edit events end to end** within Q3, and the probe's runs
     within 3 seconds.
  6. **Q4 on btrfs in QEMU:** 64 writes with two `fsync`s each inside 2
     seconds.
  7. **The library:** a non-blocking `SOCK_SEQPACKET` connect, and the
     `epoll` `EventFd` nested in an app's `epoll`.
  8. **The typed builder:** member-pointer composition through groups over
     the non-template facade, and
     concepts giving one readable error per R2 case under Clang 18.
  9. **Memory under the limits:** 128 connections × 64 held replies.
  10. **The spec's first-choice numbers:** the 50 ms merge, the 1 second
      Open wait, the reconnect waits, the limits, and a burst of log lines
      against the kernel log's 10 lines in 5 seconds.
  11. **The init:** the generalised supervisor passing display-core's
      existing init tests unchanged.

## Traceability

| Id | Components |
| --- | --- |
| R1 | Library (`config.h` builder, `facade`), Config core (`schema`) |
| R2 | Library (`config.h` concepts), Gates and tests (`_compile-fail`) |
| R3 | Library (`config.h` bindings) |
| R4 | Library (`config.h`, `engine`), Config core (`names`, `client`) |
| R5 | Library (`engine`), Config core (`client`) |
| R6 | Library (`config.h`) |
| R7 | Library (`config.h`, `facade`), Config core (`schema`, `values`, `client`) |
| R8 | Config core (`client`, `values`) |
| R9 | Config core (`client`), Library (`engine`) |
| R10 | Config core (`client`) |
| R11 | Library (`config.h`) |
| R12 | Library (`engine`), Config core (`client`) |
| R13 | Library (`config.h`), Config core (`client`, `values`) |
| R14 | Library (`engine`) |
| R15 | Config core (`client`) |
| R16 | Config core (`client`, `backoff`), Library (`engine`) |
| R17 | Config core (`client`) |
| R18 | Config core (`client`), Library (`engine`) |
| R19 | Server core (`document`, `layout`, `aside`), Server edges (`config_files`), Boundary rules |
| R20 | Server edges (`config_files`) |
| R21 | Server core (`configs`) |
| R22 | Server edges (`tree`, `config_files`), Boundary rules |
| R23 | Server core (`document`), KDL writer |
| R24 | Server core (`repair`, `aside`, `messages`, `layout`, `load`), Server edges (`tree`, `copy`, `config_files`) |
| R25 | File core (`fixup`), Server core (`document`, `configs`) |
| R26 | File core (`fixup`), Server core (`document`, `configs`, `messages`) |
| R27 | Server core (`document`, `load`, `aside`), Server edges (`config_files`) |
| R28 | Server core (`repair`), Server edges (`tree`) |
| R29 | File core (`fixup`), Server core (`document`) |
| R30 | Server edges (`watcher`), Server core (`configs`, `hub`) |
| R31 | Server core (`configs`, `load`, `document`), Server edges (`config_files`) |
| R32 | Server core (`load`) |
| R33 | Server core (`load`), Server edges (`config_files`), File core (`migrate`) |
| R34 | File core (`migrate`), Server core (`messages`) |
| R35 | File core (`migrate`), Server core (`messages`) |
| R36 | File core (`migrate`) |
| R37 | Server core (`configs`, `hub`) |
| R38 | Config core (`schema`), Server core (`configs`) |
| R39 | Server core (`configs`), Config core (`client`) |
| R40 | Server core (`configs`, `load`, `access`, `hub`), Config core (`backoff`), Server edges (`config_files`, `copy`) |
| R41 | Server core (`configs`, `load`), Config core (`backoff`) |
| R42 | Server core (`access`, `hub`), Service kit (`seqpacket`) |
| R43 | Server core (`access`), Documents |
| R44 | Config core (`protocol`), Server core (`hub`) |
| R45 | Config core (`protocol`), Server core (`hub`, `configs`), Gates and tests (`fuzz`) |
| R46 | Server core (`outbox`), Server edges (`server`), Service kit (`seqpacket`) |
| R47 | Server core (`hub`) |
| R48 | Server core (`hub`, `configs`), Config core (`protocol`, `client`), Server edges (`copy`) |
| R49 | Init (`steps/services`) |
| R50 | Server edges (`socket`, `locations`, `log`), Server program, Service kit (`seqpacket`) |
| R51 | Server edges (`sandbox_rules`), Server program, Build |
| R52 | Server program, Server edges (`server`), Server core (`configs`), Service kit (`event_loop`) |
| R53 | Server core (`NextDue`), Server edges (`server`), Smoke test |
| R54 | Init (`steps/services`, `sys/owners`) |
| R55 | Init (`steps/services`, `sys/owners`) |
| R56 | Init (`core/services`, `steps/services`, `steps/console-shells`) |
| R57 | Init (`core/services`, `steps/services`) |
| R58 | KDL writer, Gates and tests (`kdl-core`, `fuzz`) |
| R59 | Library, Config core, File core, Server core, Server edges, Build, Boundary rules |
| R60 | Probe |
| R61 | Smoke test |
| R62 | Gates and tests, Testing |
| R63 | Build, Gates and tests (`edition_image.bats`) |
| R64 | Build, Gates and tests |
| R65 | Bundle files |
| R66 | Build (`config/`), Documents |
| R67 | Build (`config/`) |
| R68 | Documents |
| R69 | Documents |
| R70 | Documents |
| R71 | Documents |
| R72 | Build (`config/`) |
| R73 | Documents |
| R77 | Documents (the `Doxyfile`), Gates and tests (`make docs`, the gate step) |
| R78 | Documents |
| R74 | Config core (`client`) |
| R75 | Config core (`client`) |
| R76 | Server core (`access`, `repair`) |
| Q1 | Gates and tests (gcovr, Mull, sanitizers) |
| Q2 | Gates and tests (`fuzz`, corpora) |
| Q3 | Smoke test, Server core (`configs` settle), Server edges (`watcher`) |
| Q4 | Server core (`configs`), Server edges (`config_files`), Testing (`config-integration`) |
| Q5 | Smoke test |
| Q6 | Gates and tests |

## Boundary rules

Each rule is a `check-lines.sh` rule run by `scripts/check`, unless it
says otherwise. They land in the first build batch, with the bundle's
folders. The earlier rules stand. "Quoted folder" means a quoted include
whose name has a folder.

- **Pure layers include only standard headers and their own:** the
  existing `cxx-core-include` runs over `<C>/core/`. The new
  `config-file-include` runs over `<C>/file/`: a bare standard name,
  `<kdl.h>`, or a quoted name with no folder or the folder `core/`. The
  new `config-service-core-include` runs over `<C>/service/core/`: the
  same, and also the folder `file/`.
- **The public header pulls in nothing internal but the vocabulary:** the
  new `config-public-include` runs over `<C>/config.h`. It allows only
  bare standard names and `"core/types.h"`.
- **The client never sees the server:** the new `config-client-escape`
  runs over `<C>/sys/` and `<C>/probe/`. It allows quoted folders `core/`,
  `kit/`, `probe/core/` and `probe/sys/`, the name `config.h`, over
  `<C>/probe/` the folder `file/`, and over `<C>/probe/sys/` the name
  `sys/internal.h`. So no `server/` header is
  reached, and the probe reaches the library only through `config.h` and
  `sys/internal.h`.
- **The registry knows no wire:** the new `config-registry-wire` runs
  over `<C>/service/core/configs.*`, `entry.*` and `load.*`, and fails on
  `"core/protocol.h"`.
- **The server never sees the client:** the new `config-service-escape`
  runs over `<C>/server/`. It allows quoted folders `core/`, `file/`,
  `service/core/`, `service/sys/` and `kit/`, and rejects
  `"core/client.h"`, so no `sys/`, `probe/` or client-session header is
  reached.
- **The kit depends on no bundle:** the new `kit-escape` runs over `<K>/`.
  It allows only the quoted folder `kit/`.
- **The display keeps to its folders:** `seat-escape` and
  `display-escape` gain `kit/`. `shared/unique_fd.h`,
  `display-core/sys/loop.h`, `display-core/sys/clock.h` and
  the former seat helper's `sys/listener.h` are gone, so no copy remains, and
  `scripts/check` drops its exclusion of `shared/unique_fd.h` from the
  pure-core rule, so every file left in `shared/` is held to it.
- **No path-based file call in the server (R22):** the new
  `config-path-io` runs over `<C>/server/`. It fails on `open(`,
  `fopen(`, `opendir(`, `stat(`, `lstat(`, `access(`, `realpath(`,
  `chmod(`, `chown(`, `unlink(`, `rename(`, `mkdir(`, `<filesystem>` and
  `<fstream>`, as `udev-path-io` does. Only the `*at` forms remain.
  `inotify_add_watch` takes a path by design, and the kit's `Bind` its
  socket.
- **The library's archive holds no KDL (R59):** the new `config-lib-kdl`
  runs over every file in `<C>/core/` and `<C>/sys/`, found by folder,
  with no list of names. It fails on `<kdl.h>` and any quoted `file/`
  name, so `libconfig.a` and `libservicekit.a` alone link an app, and a
  new file in either folder is held to it.
- **The library writes no file (R19):** the new `config-client-files`
  runs over `<C>/core/`, `<C>/file/`, `<C>/sys/` and `<C>/config.h`. It fails on the
  `config-path-io` patterns, plus `openat(`, `mkdirat(`, `renameat` and
  `unlinkat(`.
- **System headers only in edges:** `cxx-system-include` runs over
  `<C>/service/main.cc` and `<C>/probe/main.cc`, which may include only
  `<solibre/…>` beyond our layers.
- **Layers link only what they may:** the test kinds' `CXX_LAYERS`
  (Build) mean a lower layer's tests fail to link if it calls a higher
  layer. `libconfig.a` holds no `server/` object (Makefile).
- **Init:** `pid1-only` is unchanged. `_step-imports` keeps
  `STEP_LIBC_FNS` unchanged, so R54's and R55's calls live in
  `sys/owners.c`.
- **The server and the probe link only musl and libc++ (R51):** checked
  in the audit by `edition_image.bats`, from `readelf -d`'s `NEEDED`.
- **No path literal:** the opengrep rule that no string literal under
  `src/*/org.solibre.*/` begins with `/` covers the new C++. Paths come from
  `paths.h`.

## Change log

| Date | Components | Change | Why |
| --- | --- | --- | --- |
| 2026-11-15 | Server edges, Testing | `fchmodat` through musl replaces the raw `fchmodat2` call; `sandbox_rules.cc` is in `server/`; the sandbox list is final | Spike items 2 and 4 |
| 2026-11-15 | Config core | `Written` carries the server's value for each rejected key | Spike: R39 |
| 2026-11-15 | Config core, Library, Boundary types | Values are indexed by a keys-only `KeyId` at every boundary; groups have no slot | architecture-reviewer 2 (spike 1): three index spaces for one config |
| 2026-11-15 | Library, Boundary rules | `config.h` holds only the spec's API; the socket-path seam and keys by `KeyId` live in `sys/internal.h` through a friend `detail::Internal`; `types.h` drops `KeySpec` | architecture-reviewer 4, spec-reviewer 6 (spike 1): test hooks and reflection in the public header |
| 2026-11-15 | Config core | `validate.h` is gone; `IsValid` is in `schema.h` | spec-reviewer 20, architecture-reviewer 5 (spike 1): the spike's shape |
| 2026-11-15 | Config core, Library | A server message that doesn't fit the schema is a lost connection; each change event carries its own values; listeners run by index over those there were when the event began | spec-reviewer 12, bug-reviewer 11 (spike 1) |
| 2026-11-15 | Library | Open gives `limit` when its descriptors can't be made; past 256 KiB unsent the Engine drops the connection | spec-reviewer 5, resource-leak-reviewer 5 (spike 1) |
| 2026-11-15 | Config core | `Migrate` takes the source document and keeps its other top-level nodes and properties, acting on the last node of a name | spec-reviewer 17, bug-reviewer 9 (spike 1) |
| 2026-11-15 | Server core | `Loader` gets every document; `Configs` entries have the states `current`, `read-failing` and `unreachable`, each with its own due times; a write takes `StampOf`, not a repair walk; calls return outcomes, with `Configs`' own problem and key types; `Configs` owns which client has which config | architecture-reviewer 1, 3, 5, 8 and 11 (spike 1) |
| 2026-11-15 | Server core | `Files` gives `std::expected<…, FileFailure>` for every call and has no `PathOf`; `layout.h` spells the layout and the staging names (`.kdl.new`, `.Copy`); `repair.h` decides a failed copy's outcome; `Prune` counts exact names only; `Render` can fail | architecture-reviewer 6, 7, 10, bug-reviewer 4, security-reviewer 4 and 7 (spike 1) |
| 2026-11-15 | Server core | The Hub's contract is `Flushed(conn, now)`, `Closed`, `TakeDirty`, `Front` and `Pop`; it limits `app` to 96 connections and maps `Configs`' problems to refusals; the outbox ends a connection past 256 KiB; `messages.h` alone puts client text in a line | architecture-reviewer 1 and 5, security-reviewer 1 and 2 (spike 1) |
| 2026-11-15 | Server edges, Server program | `Server` class instead of `RunServer`; `startup` splits into `socket`, `locations` and `log`, the one log made in `main.cc`; the copy is recursive to 16 levels; the watcher drops a descriptor on its folder's move or delete, re-adds every time, keeps every path per descriptor and handles `IN_Q_OVERFLOW` | architecture-reviewer 5 and 12, spec-reviewer 20, bug-reviewer 3 and 13, resource-leak-reviewer 3 (spike 1) |
| 2026-11-15 | Probe | The command flow is in `probe/core` over a `ProbeConfig` port; `probe/sys` holds the schemas and the one `epoll` | architecture-reviewer 13 (spike 1) |
| 2026-11-15 | Init | One `service_row` table with `prepare`, `before_start` and `on_release` hooks; paths checked for truncation | architecture-reviewer 14 (spike 1) |
| 2026-11-15 | Build | `libconfig.a` holds only `sys/` and the client side of `core/`; an app links it with `libservicekit.a` | architecture-reviewer 9 (spike 1) |
| 2026-11-15 | State and concurrency | Inline `fsync`s on the loop are accepted | performance-reviewer 1 (spike 1) |
| 2026-11-15 | Server core | `Configs` counts the entries kept with no client, and `Open` of a new address past 64 gives `too many kept`, which the Hub refuses `limit` | resource-leak-reviewer 1 (spike 1); user decision |
| 2026-11-15 | Server core | `Configs` keeps each client in conflict's own schema and checks a write's paths against its client's schema | spec-reviewer 2 (spike spec 1): R39 and R45 now check against the schema the client opened with |
| 2026-11-15 | Server edges | `Prepare` removes a leftover `.Copy` of any kind | spec-reviewer 7 (spike spec 1): R24 now says so |
| 2026-11-15 | Config core, Boundary types | Only `opened` is indexed by `KeyId` on the wire; `write`, `written` and `changed` carry key paths, turned into `KeyId`s by `ClientSession` and `Configs` | architecture-reviewer 1 (spike design 1): the KeyId sentence contradicted the protocol |
| 2026-11-15 | Library, Boundary types | The facade's `Dispatch()` gives a `detail::Event` per change event, with its `ChangedKeys` and its values | architecture-reviewer 2 (spike design 1): the typed half couldn't get an event's values |
| 2026-11-15 | State and concurrency, Errors | The Hub keeps no handle map; every `Log` user is listed | architecture-reviewer 3 (spike design 1): two sections lagged the corrections |
| 2026-11-15 | Boundary rules | `config-lib-kdl` keeps `<kdl.h>`, `fixup` and `migrate` out of `libconfig.a`'s sources | architecture-reviewer 4 (spike design 1): nothing enforced the archive's link line |
| 2026-11-15 | Server core | An `unreachable` entry loads before its write retry; a failed write leaves its changes unwritten; a scope root gone is a failed write for an open or a write and a failed read for a file event | Spike 2: the retry wrote with no walk and failed for ever when the root came back without its folders (`test_configs`); R40's Messages row |
| 2026-11-15 | Library | `Config::Dispatch` rebuilds `T` from `Current()` after the events, so a listener's `Edit` shows | Spike 2: each event's values predate an `Edit` a listener made |
| 2026-11-15 | Probe, Library | `VersionOf` comes before `ParseCommand(args, keys)`, and `Internal` gives each key's `KeySpec` by `KeyId` | Spike 2: the keys depend on the version, and `ReadKey` needs the constraints |
| 2026-11-15 | Init, Build | The rows' enum is `service_index`, since `struct service_row` is the table; `_config` links an app with `libconfig.a` and `libservicekit.a` alone | Spike 2: the names clashed; R59's promise became a build step |
| 2026-11-15 | Traceability | R24's row adds `layout`, `load` and `config_files`; R45's adds `configs` | architecture-reviewer 1 (spike design 2): the rows lagged the round's corrections |
| 2026-11-15 | Library, Config core, Boundary types, Flows | `Config::Edit` gives the session only the keys `fn` changed, applied over `Current()`; the session gives events one at a time, each with the edits pending at that call laid over it; listeners live in a `std::deque`. This replaces the spike-2 row's remedy, the final rebuild from `Current()`, which only hid the stale write | spec-reviewer 1 and 16, bug-reviewer 6 and 7 (spike 2): a listener's Edit during an earlier event sent keys `fn` never touched, and a listener added during an event could free a running callable |
| 2026-11-15 | Config core | A message `DecodeServer` rejects, or naming a key path the schema lacks, is a lost connection; a value of the right kind that fails `IsValid` is held as the default, with no drop | spec-reviewer 13, bug-reviewer 4 (spike 2): R16 now says so |
| 2026-11-15 | Server core, Flows | `Prepare` gives a stamp, `missing` or `moved aside`, and `Loader` builds a moved-aside file from the defaults; a failed `MoveAside` is a `read-failed` load | spec-reviewer 3, bug-reviewer 2 and 5 (spike 2): a moved-aside file was migrated, and a failed move logged an empty name then wrote over the broken file |
| 2026-11-15 | Server core, Server edges | Each `Entry` owns its state, due times and backoffs with one `Due()`, `Act(now)` and `FileEvent(now)`; every load goes through one step with a `LoadCause` that decides the read, the log wording and what a failed read serves; that step calls `Watch` after every load that walks the tree; unwritten changes are clients' keys, and while a client holds the entry R25's keys and a built document; an `unreachable` retry writes only while changes are unwritten. This extends the spike-2 row's failed read for a file event to its retries | spec-reviewer 6 and 16, bug-reviewer 1, 3 and 8, architecture-reviewer 2 and 3 (spike 2): the reload case retried as a write, a write's load never re-watched, every unreachable load counted as unwritten, and the cause was carried by loose flags |
| 2026-11-15 | Server core, Server edges, Server program | `main.cc` makes one `Layout` from `ScopeRoots` for `ConfigFiles`, `Watcher`, `Loader` and `Configs`, and `messages.h` takes paths from it | architecture-reviewer 1 (spike 2): the core had no designed way to get a path for its lines |
| 2026-11-15 | Server core | `Accepted` counts `app` and the uids Access gives no app id together against the 96; `FileChanged` only marks the reload | security-reviewer 2, architecture-reviewer 6 (spike 2) |
| 2026-11-15 | Server edges | Every regular file the server reads is opened by one helper with `O_NONBLOCK`, checked by `fstat` and read to the limit and a byte; removing a folder goes 64 levels | security-reviewer 3, resource-leak-reviewer 4 (spike 2): a FIFO or a growing file in another uid's folder could stall the loop |
| 2026-11-15 | Config core, File core, Build, Boundary rules, Testing | `fixup` and `migrate` move to a pure `<C>/file/` with its own test kind and include rule; `libconfig.a` takes `core/` and `sys/` by wildcard and `config-lib-kdl` runs over them by folder | architecture-reviewer 5 (spike 2): the library's half of `core/` was a list spelt twice |
| 2026-11-15 | Probe | `RunProbe(args, ProbeOpener &, Output &)` owns the whole run, usage and a failed open included, over a `ProbeOpener` port | architecture-reviewer 4 (spike 2): the designed `main` couldn't be built |
| 2026-11-15 | Server core, Testing | `Configs` counts entries with unwritten client keys, held or kept, each by the uid of the last write that left it so; `Open` takes the caller's uid and gives `too many kept` at 64 in all or 48 for `app`, never for uid 0 or `display`; `Close` never drops changes | resource-leak-reviewer 1, security-reviewer 1 (spike 2); user decisions |
| 2026-11-15 | Library, Init | `detail::Session` is also a friend of `detail::Internal`; `services_init` copies the rules into `struct services` | architecture-reviewer 6 and 7 (spike 2): the lines lagged the code, and the rules had a hidden file-scope owner |
| 2026-11-15 | Server core, Flows, Testing | `LoadCause` gains `first`, for an open that makes the entry or sets its schema afresh; only `first` serves the defaults on a failed read; an `open` of a held entry reads whatever the stamp and sends `changed` to the clients already holding it for the keys it changes | architecture-reviewer 1 (spike-2 design 1), spec-reviewer 2 (spike-2 spec 1): every open was treated as a first load, so a second client's open during an `EIO` reset every client to the defaults |
| 2026-11-15 | Probe | `ProbeOpener` gains a connection-free `Keys(version)`; `RunProbe` runs `VersionOf`, `Keys`, `ParseCommand`, `Open` and `RunCommand` in that order; `ProbeConfig` holds only the values | architecture-reviewer 2 (spike-2 design 1): a usage error connected and wrote the probe's file first, and the keys came from two sources |
| 2026-11-15 | Server core, Traceability | `AccessPolicy::ClassOf(uid)` gives a `CapClass`, which the `Hub` passes to `Configs::Open` and `Configs` keeps per client for `Write`; the cap is counted afresh from the entries at each `Open`, with no running counter | architecture-reviewer 3 (spike-2 design 1): `Configs` would have decided the identity rule apart from `AccessPolicy`, and a counter would have been a second owner of the unwritten state |
| 2026-11-15 | Server core, Testing | The cap counts only `Entry::Failing()`, derived from client keys unwritten and a `last_write_failed` flag or a state other than `current`; a debounce on a healthy disk counts nothing | spec-reviewer 3 (spike-2 spec 1): R40 now counts only failing configs; user decision |
| 2026-11-15 | Server edges | Folder removal's 64 levels cover R20's leftover `.kdl.new`; a staging name still taken fails the write or `Prepare` that needs it | spec-reviewer 4 (spike-2 spec 1): the spec's row now names them |
| 2026-11-16 | Testing | The final sandbox list gains `recvfrom`, which `Receive` makes when it peeks to tell a hang-up from an empty message | Rebuild 4.8: the smoke test's server was killed on call 45 once a client hung up; the spike's kit peeked another way |
| 2026-11-16 | Server core | `Entry` lives in `entry.{h,cc}` and `CapClass` in `ports.h`; the server's registry result is `OpenedConfig` (the library's `OpenResult` shares its namespace); `config-registry-wire` covers `entry.*` | architecture-reviewer 1 and 4, spec-reviewer 10 (rebuild 1): the design lagged the names the build chose |
| 2026-11-16 | Server core | A connection is ended as soon as its outbox is overfull, in `Hub::Push` and `Hub::Deliver`; the outbox merges into the newest held change event of the handle, never across a reply, and counts replies only against 64 | security-reviewer 1, bug-reviewer 6 (rebuild 1) |
| 2026-11-17 | Server core, Server edges, State and concurrency, Testing | `Files` gains `Flush(batch)`, used only by `FlushAll`: every staging file is written first, then each is `fsync`ed and renamed, and each folder is `fsync`ed once; `Entry::WriteNow` splits into a prepare and a finish step; `ConfigFiles` takes its `fsync` as a function; the per-folder `fsync` is chosen over `syncfs`, which would add a syscall to the sandbox list | performance-reviewer 1 (rebuild 1): 64 configs cost 128 serial flushes against R52's 2 s; user decision to build the fallback now |
| 2026-11-17 | Library, Testing | Destruction of a `Config` shuts reading and reads away the unread messages of the server before closing; the integration test gains a scenario for each of R6 to R18, R21 to R23, R29, R31, R34 to R37, R39 and R44 to R46, and its Testing paragraph names what stays with `config-sys` and `test_states` | spec-reviewer 3 (rebuild 1): R62 named ids the test didn't cover; user decision to cover them. The scenario for R12 found the reset: a closing socket with an unread reply made the server lose the Edit it hadn't read |
| 2026-11-17 | Server edges, Server core, Testing | `Server` reads a connection before it sends to it, and a send that fails for good drops what is held and goes on reading, so a closing client's last `write` and `close` are heard (R12, R21); `FlushAll` hands `Files::Flush` at most 64 items at a time, and `Write` is a `Flush` of one; the Hand edit flow names R30's 200 ms quiet and 800 ms cap; the integration list drops an R52 flush scenario that `test_config_files` and `test_states` pin | bug-reviewer 1, resource-leak-reviewer 1, cleanliness-reviewer 1 and 2, spec-reviewer 3 and 4 (rebuild 2): two descriptors an item for a batch past about 450 configs failed with `EMFILE`; the drain still lost a write when the server sent first |
| 2026-11-17 | Testing | The integration test gains an R41 scenario through a forwarding `Files` with a failing `Read`, and holds the server with `SIGSTOP` for R31 and R12 instead of racing a timing window; its waits are on what is seen; the leave-out paragraph no longer names R41 | spec-reviewer 1, test-reviewer 1, 2 and 3 (rebuild 2); the R62 wording is left to the user |
| 2026-11-17 | Testing | The R16 unsent-drop scenario and the leave-out paragraph are added; the leave-out paragraph names only R16's undecodable or misfit message and R18's `unsupported-version` as left to `config-sys`, and a scenario covers R18's `write` refusal through the 1000 writes a second limit, settling the R62 wording | spec-reviewer 1 and 3 (rebuild 3) |
| 2026-11-17 | Server edges, Server core, Testing | A send that fails with `ECONNRESET` is treated like `EPIPE`, and any other send error ends the connection once what the peer sent is read; the port describes `Flush` once, as the three-phase primitive with `Write` a batch of one; the fake pins `FlushAll`'s chunks of 64 | bug-reviewer 1 (rebuild 3), architecture-reviewer 2 (rebuild 4) |
| 2026-11-19 | Documents | The guide `docs/guides/config.md` is split into the bundle's `src/services/org.solibre.config/docs/`, in the four Diátaxis kinds and a README, and `docs/README.md` indexes the docs of every bundle (R70, R73, R78) | User decision (2026-11-19): component docs live in their bundle, and a global index links them |
| 2026-11-19 | Documents, Gates and tests | The Doxyfile, the `make docs` target, the gate's `docs` step and the pinned `doxygen` package give R77's generated API pages | User decision (2026-11-19): the reference is both a hand-written page and generated API pages |
| 2026-11-21 | Init, Server edges, Reuse, Gates | The service table's rows are the config server, the device helper, the process helper and the display core (`SERVICE_NEEDS` masks, a row that sweeps, and the leftovers' rounds come from seat-helper-split and scene-workers); the kit's seqpacket serves the config programs alone, as the display's helpers keep `shared/transport`; the config identity is 104, since 103 is `display-sweeper`'s | port onto master: seat-helper-split, scene-workers |
| 2026-12-09 | Library, Boundary rules | A `Now: system-settings` line on `sys/internal.h`: display-core's `sys/stored_variant.cc` (its `OpenAt` seam, which `test_stored_variant` calls) also opens the library through `detail::Internal` | system-settings R27, design Boundary rules. |
| 2026-12-13 | Approach, Components, KDL writer: `src/internal/org.solibre.kdl/`, Init: `src/commands/org.solibre.init/`, Build: the Makefile, `config/`, Documents, Boundary rules, Change log | Paths moved by source-layout. Renamed by source-layout. | source-layout R14, R25, R36. |
| 2026-12-14 | Library, Boundary rules | A `Now: files-app` line on `sys/internal.h`: Files' `browse/sys/config_driver.h` (one driver for Files' two configs and Text Editor's) also opens the library through `detail::Internal`, behind its `OpenAt` seam, until a public test seam in `config.h` replaces it | files-app R19, R29, design Documents and Boundary rules. |
| 2026-12-20 | Library, Boundary rules | `Options::socket_path` is the public socket seam; `detail::Internal` loses `Open`, and `detail::Session::OpenAt` goes; `sys/internal.h` is for the probe and the library tests alone | config R5, R6, R17 |
| 2026-12-20 | Library | `Config<T>::AwaitSynced`, `Config<T>::OpenOrInMemory`, `Session::Block` and an engine-less `Session::Impl` for the In-memory Config; `Engine::Block` | config R1 to R4 |
| 2026-12-20 | Library | `config_watch.h` joins `config.h` as a public header | config R20 |
| 2026-12-21 | Server core: `access.h`, `Configs` | `AccessPolicy`'s `display_uid` and `display_bundle` become `systems`, a list of `SystemIdentity`, and `exempt` covers `pinned-places` | pinned-folders R40 |
| 2026-12-22 | Library, Boundary rules | A `Now: file-libraries R8, R9` line: Files' `browse/` is the file-operations and file-chooser libraries | file-libraries R27 (build batch 5, entry 5.4) |
