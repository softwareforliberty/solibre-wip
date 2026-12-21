# Spec: config-service

## Summary

Solibre gains its config server, the bundle `org.solibre.config`: a
system service, `config-service`, that owns every app's and component's
configuration, and a C++23 client library in `solibre::config` that apps
link. An app declares its settings as a plain struct whose member
initialisers are the defaults, binds members to keys with a typed builder,
and opens a config by app id, config name and scope. From then on it reads
values that are always valid, edits them, and gets typed change events
through its own event loop. It never sees a file path or a format, and
never handles a config error. The server runs as the new identity `config`
under a seccomp allow-list. It keeps each config in a KDL v2 file per
schema version, and creates, repairs, validates, migrates and watches
those files, writing atomically and sending change events for every
client's writes and for hand edits. Init starts and supervises it before
the display. The KDL library gains a writer. The users are app and
component authors, through the bundle's docs (R70), and the developer,
through `make smoke-test` and `make run`.

## Scope

**In scope:**

- `src/services/org.solibre.config/`: the public `config.h`, the library, the
  server, the probe (R60) and the manifest; the KDL writer in
  `src/internal/org.solibre.kdl/` (R58).
- `src/internal/org.solibre.service-kit/`, a new static library of the edges the
  server, the library and the display share, moved out of
  `src/services/org.solibre.display/`, with the display bundle's includes, test
  kinds and Makefile rules changed to match and its behaviour unchanged.
- Init: one supervisor for the config server and the display, the
  settings roots and the server's runtime folder (R54 to R57).
- `config/identities.kdl`, `config/paths.kdl`, `config/kernel.config`, the
  Makefile, `scripts/check`, `scripts/audit`, `.clang-tidy`, the smoke
  test, the tests, the bundle's docs, `docs/README.md` and the README; the edits to
  filesystem-hierarchy, process-identities, display-core, console-shell
  and `docs/architecture/gui.md` in R66 to R71.

**Out of scope:**

- The `user` scope, which the protocol reserves (Protocol) but nothing
  serves, since no accounts exist.
- Admin locks and forced values, and relocatable schemas. The design
  leaves room for an is-locked flag, a writable-changed event, and one
  schema placed under many config names.
- A CLI tool for users (the probe is a test tool), and a C API.
- Moving display-core's `display.kdl` and `keyboard.kdl` onto the server.
- Garbage-collecting the configs of uninstalled apps.
- Secrets. They never go in a config; a separate store holds them later.
- Real per-app enforcement, which waits for per-app identities (R43).

## Definitions

- **filesystem-hierarchy, process-identities, display-core,
  console-shell, gui-toolchain:** the specs in `docs/specs/<name>/spec.md`;
  "display-core R32" is its R32. **gui.md:** `docs/architecture/gui.md`.
- **Server:** `config-service`. **Library:** `solibre::config`. **Client:**
  anything connected to the server's socket; a **Config** is one
  `Config<T>` object of the library.
- **App id:** a bundle id by filesystem-hierarchy's rule, at most 224
  bytes, so a moved-aside app folder's name stays within 255. It is meant to match the app's package name, which nothing checks
  yet. **Config name:** matches `[a-z0-9]+(-[a-z0-9]+)*`, 1 to 64 bytes.
  **Schema version:** an integer from 1 to 65535, raised only when the
  data's shape changes; it is not the app's version.
- **config** (lower case): the values at one address: scope, app id,
  schema version and config name. Each address is a separate config, and
  an app id may have any number of config names per version.
- **Key name:** matches `[a-z][a-z0-9]*(-[a-z0-9]+)*`, 1 to 64 bytes. A
  **key path** is the names from the top joined by `/`, such as
  `initial-states/color`. A **key** holds one value of a type in
  [Types and constraints](#types-and-constraints); a **group** holds keys
  and groups.
- **Default:** a key's value in `T{}`. **Valid value:** one of the key's
  type that meets its constraints. **Effective value:** what a key is
  served: its stored value when that is valid, its default otherwise.
- **Scope root:** for `edition`, `/library/settings/editions/<edition-id>/`
  of the booted edition (filesystem-hierarchy R22); for `machine`,
  `/library/settings/machine/`. **App folder:** `<scope root>/<app-id>/`.
  **Version folder:** `<app folder>/<schema-version>/`, the version in
  decimal without leading zeros. **Config file:**
  `<version folder>/<config-name>.kdl`.
- **Moved aside:** renamed within its folder, never followed, to
  `<name>.broken-<timestamp>`, `<timestamp>` being the UTC time as
  `YYYYMMDDTHHMMSSZ`, with `-n` added when a copy of the same second
  is held, `n` being one past the highest number any has (the unnumbered
  one being 1), so that a number freed by removal is never used again.
  Only a name of exactly that shape is a moved-aside copy; its `T`
  and `Z` keep it from being an app id. Of one entry's moved-aside copies,
  the 3 newest are kept and older ones removed. Each move is logged.
- **Change event:** one call of each of a Config's `OnChange` listeners
  (R13).
- **Logged:** the server writes the line of [Messages](#messages) to
  stderr, which is the kernel log.
- **Refusal:** one of the codes in [Refusals](#refusals).
- **Service start:** as display-core defines it.

## Requirements

### Schemas

- **R1:** `Schema<T>::Builder(version)` binds keys to members of `T` with
  `Key(name, &T::member, constraints…)` and groups with
  `Group(name, &T::member, fn)`, where `fn` receives the builder of the
  group's struct; `MigrateFrom(n, {operations…})` declares a migration
  step ([Migrations](#migrations)). `Build()` returns the schema, or
  `invalid-schema` with a message naming the key path and the first rule
  of [Schema rules](#schema-rules) it breaks.
- **R2:** A member of a type [Types and constraints](#types-and-constraints)
  doesn't list, a constraint that doesn't fit the member's type, an enum
  member without `OneOf`, a list member without `MaxCount`, or a callback
  of the wrong signature fails to compile.
- **R3:** The defaults are `T{}`'s members. A member the schema doesn't
  bind isn't part of the config: Get always shows its `T{}` value, Edit's
  changes to it are dropped without being rejected, and it is never sent
  or stored.

### Opening and reading

- **R4:** `Config<T>::Open(options, schema)` returns a Config, or a
  refusal: `invalid-name` for an app id or config name that breaks its
  rule, without contacting the server, or `invalid-schema`,
  `not-permitted` or `limit` when the server refuses the open, or `limit`
  when the process can't make the descriptors behind `EventFd()` (R14). A
  connection socket it can't make counts as an unreachable server (R5,
  R15). It fails for nothing else: not for an unreachable server, a file
  in any state, or a disk error, except R40's limit on failing configs.
- **R5:** When the server's socket accepts the connection, Open returns
  once the config's effective values have arrived, or after 1 second,
  whichever is first; in the second case they arrive later as R17 says.
  When the socket is missing or refuses the connection, Open returns at
  once.
- **R6:** `Get()` returns the current values, with every bound key valid.
  It can't fail and does no I/O.
- **R74:** `Synced()` returns true while the Config holds the values the
  server sent on its current connection and the server has answered every
  write the Config sent. It is false before then, while the Config isn't
  connected, while a merged send is due (R9), and after R18's stop.
  Unsaved Edits (R10) don't make it false. It does no I/O.
  Now: config R4: an In-memory Config, which makes no connection, is always
  synced.

### Editing

- **R7:** `Edit(fn)` calls `fn` once on a copy of the current values. Each
  bound key `fn` changed takes its new value when that is valid and keeps
  its old one otherwise. Edit returns the key paths that kept their old
  value, in schema order, and an empty list when none did. The keys it
  applies are one change: the server applies them together, and another
  client sees them in one change event. A key set to its current value
  isn't changed, and an Edit that changes nothing sends nothing. Nothing
  in Edit aborts.
- **R8:** An Edit after which the config's values would pass the values
  limit in [Limits](#limits) applies none of its keys and returns all of
  them.
- **R9:** With `autosave` on, the default, Edit sends its applied keys to
  the server at once, except that one Config sends at most one write
  each 50 ms: Edits within that time are merged, keeping each key's last
  value, and Dispatch sends them once the 50 ms have passed.
- **R10:** With `autosave` off, Edit changes Get at once, and `Save()`
  sends every Edit since the last Save, merged. With nothing unsaved, Save
  sends nothing. Save overwrites a change made elsewhere to a key with an
  unsaved Edit (R75). With `autosave` on, Save sends any merged Edits
  now.
- **R11:** `Reset()` is an Edit that sets every bound key to its default.
- **R12:** Destroying a Config sends its merged autosaved Edits, when it is
  connected, without waiting, and closes its connection; unsaved Edits
  (R10) are discarded. Edits the server never received are lost.

### Change events and the event loop

- **R13:** `OnChange(listener)` adds a listener, called with the new
  values and the changed keys: the key paths whose value in Get changed,
  in schema order, with `Contains(path)`. Listeners run in the order they
  were added, only inside Dispatch, once per change. A change event comes
  from another client's write (R37), a hand edit (R30), the server's
  values arriving (R5, R17), a key the server rejected (R39) and a read
  that succeeds after failing (R41). A
  Config's own Edit, Save and Reset make no change event for it, and a
  change that leaves Get as it was makes none.
- **R75:** While a key has an Edit the server hasn't answered, whether
  unsaved (R10), merged and not yet sent (R9), or sent, with `autosave` on
  or off, a change to that key from elsewhere doesn't change Get. Once the
  server answers the Edit's write, the server holds the Edit's value, as
  Get does, unless the reply rejects the key (R39); a client in conflict
  (R38) keeps its own values.
- **R14:** `EventFd()` returns one descriptor for the Config's whole life,
  readable while Dispatch has work: a message from the server, a
  reconnect or a merged send that is due. `Dispatch()` does all the work
  that is due without blocking, and returns. The library starts no thread,
  installs no signal handler and blocks only in Open (R5). A Config is
  used from one thread.
  Now: config R1, R4: the library also blocks in the synced wait
  (`AwaitSynced`), on the Config's descriptor alone and never past its
  deadline; an In-memory Config has no descriptor (`EventFd()` gives -1)
  and Dispatch does nothing for it.

### When the server can't be reached

- **R15:** While the server can't be reached, because it isn't running,
  is restarting or ended the connection, Open and Edit still succeed, and
  Get serves the values the Config last received, or the defaults when it
  received none, with its own Edits applied.
  Now: config R3, R4: an Open the service refuses is no longer left to the
  caller: the fallback open (`OpenOrInMemory`) says so on standard error and
  gives an In-memory Config, which keeps its values in memory.
- **R16:** Dispatch reconnects: first 100 ms after the connection is lost
  or Open found no server, then after waits that double, up to 2 seconds,
  until it succeeds. The library itself drops the connection, with no
  line, when a server message can't be decoded or doesn't fit the
  Config's schema (a value count, kind or key path unlike its keys'), or
  past the unsent bytes limit ([Limits](#limits)), and reconnects so. A
  server value of its key's kind that fails the library's own checks
  (R39) is served as the key's default, with no drop.
- **R17:** Once reconnected, the library opens the config again and sends
  every Edit the server hasn't acknowledged, merged, so each of those keys
  takes the Edit's value (last write wins). Unsaved Edits (R10) aren't
  sent. The server's values with every pending Edit applied, unsaved ones
  included, become Get's, and the keys whose value changed from what Get
  showed get one change event.
- **R18:** When the server refuses a `hello` or `open` that Open isn't
  waiting for (on a reconnect, or once Open has returned after its 1
  second), or a `write`, or refuses `hello` with `unsupported-version` at
  any time, the library prints
  `config: <app-id> <config-name>: refused: <refusal>` to stderr once,
  closes that Config's connection and stops reconnecting it, so it sends
  nothing more and gets no more change events, and goes on serving and
  editing its values locally.

### Storage

- **R19:** The server keeps each config in its config file, in the
  [Config file](#config-file) format. The library writes no file, and
  nothing the server makes has a name beginning with `.`. No name the
  server makes in a folder for its own use, such as a staging copy (R20,
  R24) or a moved-aside copy, is a valid name for that folder's own
  entries: in a scope root no valid app id, in an app folder no valid
  version, and in a version folder no valid config file name.
- **R20:** Every write replaces the file atomically: the server writes
  `<config-name>.kdl.new` in the version folder, fsyncs it, renames it over
  the config file, then fsyncs the folder. After a crash at any point, the
  config file is the old one or the new one, whole. A leftover `.kdl.new`,
  whatever its kind, is removed when the config is next opened.
- **R21:** The server writes a config's file once 1 second has passed
  since its first change not yet written, so a change is on disk within 2
  seconds. Apart from the following writes, a file is written at most
  once a second. These are made at once, however recently the file was
  written: the writes an open makes before it replies (R24, R27, R28,
  R33); a config's unwritten changes when a client closes it or its
  connection ends; and every unwritten change on `SIGTERM` (R52). A
  failed write is tried again as R40 says.
- **R22:** The server opens every path under a scope root by walking from
  the root's descriptor with `openat` and `O_NOFOLLOW`, so no symlink is
  ever followed.
- **R23:** A write keeps, as they were, every node of the file the server
  doesn't change, unknown and invalid ones included. It writes each key a
  client changed, and adds each missing key (R25). Comments and layout
  aren't kept, which each file's header comment
  ([Config file](#config-file)) and the explanation (R70) say.

### Self-healing

Each case here succeeds for the client, with the outcome it gives.

- **R24:** On each open, before it replies, the server makes the app
  folder, version folder and config file match
  [Owners and modes](#owners-and-modes). It creates a missing folder and
  gives an entry the wrong mode its mode. Except for a reserved app id's
  app folder (R76), it replaces an entry with the wrong owner or group by
  one `config` owns, which it moves aside; a replaced folder holds a copy,
  down through its folders, of every folder and regular file it can read
  in the old one, owned by `config` with the modes of Owners and modes.
  The copy is built under a staging name (R19) and renamed into place; a
  leftover one beside a folder, whatever its kind, is removed when a
  config in that folder is next opened. The copy goes at most 16 folders deep, counting the replaced folder as
  the first, and takes regular files of at most the config file limit
  ([Limits](#limits)) and at most 1024 entries in all, counting only the
  folders and files it copies. Entries it can't read, symlinks and other
  kinds of entry, folders deeper than that, larger files and entries past
  the 1024th are left out of the copy and stay in the moved-aside folder,
  with no line beyond the move's. Which entries are past the 1024th is
  unspecified. Mode
  fixes and added keys (R25) aren't logged. It creates a missing
  file as R33 says, and moves aside a file it can neither read nor
  replace, rebuilding it from the defaults.
- **R25:** A key missing from the file, at any depth, every key of a
  missing group included, is served its default, and the server adds it
  to the file with that default within R21's time.
- **R26:** A key whose node has the wrong shape or type, or whose value is
  invalid or out of range ([Types and constraints](#types-and-constraints)),
  is served its default and logged, each time the server reads the file.
  The node stays as written until a client writes that key, or for a
  group whose node isn't a group, a key in it; that write replaces it.
- **R27:** A file that isn't valid KDL v2, isn't UTF-8, is larger than the
  file limit in [Limits](#limits), or has no `config` node whose `schema`
  is its version folder's number, is moved aside, and the config is
  rebuilt from the defaults.
- **R28:** At an app or version folder's path, anything other than a
  folder, and at a config file's path, anything other than a regular
  file, symlinks included, is moved aside; a folder is then created as
  R24 says, and a file rebuilt from the defaults.
- **R29:** Unknown nodes are ignored when the file is read and kept when
  it is written (R23): a node whose name the schema doesn't have at that
  level, and, of several nodes with one name, every one but the last.

### Hand edits

- **R30:** While a client has a config open, a change to its config file
  made by anything but the server (written in place, replaced by a
  rename, or deleted, alone or with its folders) makes the server read it
  again within 1 second of the change (once the file has been quiet for
  200 ms, and no later than 800 ms after the first change of a burst),
  repairing as R24 to R29 say. Each
  client with the config open then gets one change event for the keys
  whose effective values changed. The server's own writes make no change
  event.
- **R31:** Before writing a config whose file changed since it last read
  it, the server reads it again. The keys clients wrote since the last
  read take the clients' values, and every other node is as the file now
  holds it. The server never writes over a file it hasn't read since that
  file last changed.

### Versions and migrations

- **R32:** When the requested version's config file exists, the server
  uses it, whatever other versions are stored. It never migrates from a
  higher version to a lower one.
- **R33:** Otherwise, the file being missing, deleted by hand (R30)
  included, the server takes the newest version below the
  requested one whose version folder holds that config's file, as a
  regular file not reached through a symlink, and migrates it as R34 says.
  It checks the result against the schema: a missing key takes its
  default, and an invalid value is replaced by its default. The result is
  the requested version's file, and the source file is never changed. The
  migration is done before the server replies to the open. With no
  version below, the config starts from the defaults. A higher stored
  version doesn't change this: with versions 1 and 3 stored, version 2
  migrates from version 1. The source is read
  whatever its owner and mode. When it can't be read, or R27 would move
  it aside, it isn't touched, and the config starts from the defaults,
  logged. A file R24, R27 or R28 moves aside is rebuilt from the
  defaults, not migrated.
- **R34:** `MigrateFrom(n, ops)` is the step from version `n` to the next
  higher `n` the schema declares, or to the schema's own version when
  there is none. From stored version `s`, the server runs the steps from
  the one for `s` upwards, each step's operations in their order. When
  the schema has no step for `s`, the config starts from the defaults and
  this is logged.
- **R35:** An operation that fails ([Migrations](#migrations)) leaves the
  keys it touches to take their defaults, and is logged; the other
  operations still run.
- **R36:** A node of the source that no operation moves or drops and the
  schema doesn't have is kept as an unknown node, as are the source
  file's other top-level nodes and its `config` node's properties other
  than `schema`.

### Several clients

- **R37:** Any number of clients may have one config open. The server
  applies writes in the order they arrive, so the last write of each key
  wins, and every other client with the config open gets a change event
  for each write that changed its values. A write naming a key path more
  than once counts it once, with its last value, and its reply names a
  rejected key at most once.
- **R38:** The schema a config is first opened with is its schema while
  any client that opened it with that schema has it open. A client that
  opens it with a different schema, having other keys, types or
  constraints (defaults and migrations aren't compared), succeeds and is
  served its own defaults; its writes are acknowledged but neither stored
  nor sent on, it gets no change events, and the conflict is logged. A
  client stays in conflict until it closes the config. Once the last
  client that opened it with its schema has closed it and its changes are
  written, the next open sets its schema afresh; while the config is
  failing (R40), an open with another schema is in conflict.
- **R39:** When the server rejects a key of a write, which happens only
  when a client's checks differ from the server's, its reply names the
  key, and the library sets the key back to the server's value with a
  change event. A write naming a key path the schema its client opened
  the config with lacks, in conflict (R38) or not, ends the connection as
  R45 says.

### Disk failures

- **R40:** When a write fails, for a full disk, a read-only filesystem, a
  scope root that is missing or not a folder, or any I/O error, the server
  keeps the values in memory, serves them, replies with success and logs
  the failure. It tries again after 1 second, the wait doubling after
  each failure up to 60 seconds, until a write succeeds. When the scope
  root is missing or not a folder as the server reads a file again
  (R30), it likewise keeps and serves the values it holds, logs it, and
  tries the read again so; R30's repair of a deletion covers the app and version
  folders, not the scope root. A config no client has open is kept while
  it has unwritten changes, counting only keys clients wrote, and is
  dropped otherwise. A config, open or kept, is **failing** while it
  holds keys clients wrote unwritten and either its last write failed or
  a fault holds its writes back: a folder walk failing as above, or R41's
  failing read. A write that succeeds ends it; a config merely waiting
  out R21's 1 second is not failing. Each failing config counts
  for the uid of the last client write it holds unwritten. While 64
  failing configs exist, or 48 counted for `app`, an `open` by `app` of a
  config the server doesn't already hold is refused `limit` (Limits):
  the one case where a disk fault reaches an app, so a healthy disk never
  refuses an open for this. While 64 exist, such
  an open by any other uid but 0 and `display` is refused the same; uid
  0 and `display` are never refused for this. A close never drops
  changes, so more than 64 configs may be kept, as many as the open
  limits let clients hold.
- **R41:** When a config file exists but can't be read for an I/O error,
  the server logs it, doesn't write the file, and tries the read again as
  R40 retries writes. Meanwhile it serves, with clients' writes applied,
  the defaults when the server held no values for the config under its
  schema yet (a config it didn't hold, one dropped and opened again
  included, or one whose schema R38 sets afresh), and the values it holds
  otherwise, whatever caused the read, another client's open included.
  Once a read succeeds, the writes are merged as R31 says, and the keys
  whose values changed get change events.

### Access control

- **R42:** The server takes each connection's uid from `SO_PEERCRED` when
  it accepts it. The connection's `hello` names its one app id, which the
  server refuses with `not-permitted`, ending the connection, when that
  uid may not use it ([Access](#access)). A connection can't change its
  app id (R45).
- **R43:** Every app runs as `app`, so any app can open any app id's
  configs but a reserved one's (R76). Real per-app enforcement waits until apps get identities of
  their own; the explanation records the gap.
  Now: pinned-folders R40, R50: Files and Text Editor no longer open another
  app id's configs, and the gate refuses an open that names another bundle's
  app id.
- **R76:** A **reserved app id** belongs to a system component: each app
  id [Access](#access) maps to a system identity, now
  `org.solibre.display`, and `org.solibre.accounts`. An `app` caller's
  `hello` naming one is refused `not-permitted`. R24 never replaces or
  moves aside a reserved app id's app folder that `config` doesn't own,
  such as display-core R57's root-owned one; the server leaves it and its
  entries as they are, and a write that needs it fails as R40 says.
  Now: pinned-folders R40: `org.solibre.pinned-places` is reserved too, and
  maps to the system identity `pinned-places`.

### Protocol

- **R44:** Clients and the server speak [Protocol](#protocol) over the
  socket, one message per `SOCK_SEQPACKET` packet. `hello` gives the
  lowest and highest protocol versions the client speaks. The server
  answers with the highest one both speak, which is 1 for now, or refuses
  `unsupported-version` and ends the connection.
- **R45:** The server's decoder is hand-written C++23 in the bundle. It
  turns any bytes into one message of [Protocol](#protocol) or a
  rejection. A rejected message, a message before `hello`, a second
  `hello`, a handle the connection doesn't hold, a write naming a key path
  the schema it opened the config with lacks (R39), or a message carrying
  descriptors ends
  the connection without a reply, and is logged.
- **R46:** The server never waits for a client. When a connection can't
  take a message, the server holds it, merging a config's held change
  events into the newest one it holds for that config, with each key's
  latest value, but never across a reply held after it. A connection
  with more than 64 held replies (change events don't count), or more
  than 256 KiB held, is ended as soon as it does, with the rest of what
  it sent that turn unread. A connection whose client has stopped reading,
  so that a send to it fails for good, gets nothing more, and the server
  goes on reading it until the client closes it.
- **R47:** A connection that sends no `hello` within 5 seconds of being
  accepted is ended.
- **R48:** The server and the library keep to [Limits](#limits); going
  past one has the outcome its row gives. No refusal reaches a client
  other than those [Refusals](#refusals) lists.

### The server process

- **R49:** Init service-starts the server from the config bundle as
  `config`'s uid and gid, with no supplementary groups and no capability
  (process-identities R4 and R25).
- **R50:** Before it accepts, the server removes any non-folder at the
  socket's path and moves a folder there aside, then binds and listens on
  a `SOCK_SEQPACKET` socket of [Owners and modes](#owners-and-modes). A
  failure logs `cannot create <path>: <strerror>` and the server exits 1.
- **R51:** Once listening and before it accepts, the server enters
  `org.solibre.sandbox`'s sandbox with an allow-list of the calls it makes,
  which the design lists; any other call kills it (process-identities'
  "killed by the sandbox"). It needs no shared library besides musl's and
  the C++ runtime.
- **R52:** On `SIGTERM` the server writes every unwritten change (R21),
  trying a failing write once more, removes the socket and exits 0. It
  ignores `SIGHUP`, which console-shell R33 sends straight after. On any
  other fatal error it logs it and exits 1.
- **R53:** The server uses no CPU time while no message, hand edit, write
  or retry is due.

### Init

- **R54:** At each boot, unless the command line has `poweroff`, before
  the server first starts, init gives both
  scope roots the owner, group and mode of
  [Owners and modes](#owners-and-modes), following no symlink. A failure,
  including a root that isn't a folder (`ENOTDIR`), prints
  `init: cannot give <path> to the config service: <strerror>`, and init
  carries on; the server then fails its writes there as R40 says.
- **R55:** Before each start of the server, init makes its runtime folder
  match [Owners and modes](#owners-and-modes): it creates it when missing,
  fixes its owner, group and mode, and removes anything else at its path
  first, following no symlink. A failure is a start failure.
- **R56:** Unless the command line has `poweroff`, init starts the server
  after display-core R59's call and before the display's helpers, without
  waiting for it. When it ends, init starts it again no sooner than the
  wait after its previous start. The first restart after an end within
  10 seconds of its start (a quick end) waits 1 second, and each further
  quick end in a row doubles the wait, up to 60 seconds; a run of more
  than 10 seconds brings it back to 1 second. At the third such quick end in a row, init prints
  `init: the config service keeps failing`, once until a run of more than
  10 seconds. A start failure counts as a quick end, and the first in such a
  run prints `init: cannot start the config service: <strerror>`. Init
  prints nothing else when it starts or ends, reaps it as
  console-shell R32 says, and on a shutdown request signals it as every
  other process (console-shell R33) and doesn't start it again.
- **R57:** One supervisor in `src/commands/org.solibre.init/`, generalised from
  `core/display.h` and `steps/display.c` rather than copied, runs the
  config server and the display, from a table that gives each service its
  program, identity, texts and failure policy. display-core R33 to R37
  hold unchanged, and R32 changes as R71 says.

### KDL writer

- **R58:** `src/internal/org.solibre.kdl/` gains `Write(document)`, which returns
  the document as KDL v2 text, or an error for a string that isn't UTF-8
  or nesting deeper than 64. For every document `d` that `Parse` returns,
  `Parse(Write(d))` equals `d`, and `Write(Parse(Write(d)))` equals
  `Write(d)`. Two documents are equal when their nodes match in order,
  with the same type annotations, names, arguments, properties in order,
  children and children blocks; strings are equal, numbers have the same
  value and integer-ness, and integers the same exact value, with `#nan`
  equal to `#nan` and `-0.0` not equal to `0.0`; positions are ignored.

### Library and bundle form

- **R59:** The library is the public header `src/services/org.solibre.config/config.h`
  and the static library `libconfig.a`, which each client links with the
  service kit's `libservicekit.a`, in namespace `solibre::config`,
  C++23 without exceptions or RTTI, with errors as `std::expected`. The
  bundle's layers are `core/` (schema, validation, diff, the protocol and
  the library's session; pure), `file/` (the config file's fix-up and
  migration; pure), `sys/` (the socket client), and `service/core/` (pure)
  and `service/sys/` (files, inotify, repairs, event loop, sandbox). The
  gate's boundary checks enforce them, and the bundle is in `.clang-tidy`'s
  `HeaderFilterRegex` and `scripts/check`'s `CXX_FOLDERS`.

### Probe and tests

- **R60:** The bundle ships `config-probe`, a client built on the library,
  as [Probe](#probe) says.
- **R61:** The smoke test's UEFI session gains the steps of
  [Smoke test](#smoke-test) after `display falls back` and before
  `root listing after display`, and its whole-log checks gain
  `init: the config service keeps failing`.
  Now: smoke-speed R2.
- **R62:** The gate runs unit tests of `core/`, `file/`, `service/core/` and the KDL
  writer; a server integration test that runs the server against a
  temporary scope root and socket and covers R4 to R48, R52 and R74 to
  R76, except what the design names as needing init, uids or QEMU, among
  them R75 with two clients, R33 with versions 1 and 3 stored and
  version 2 opened, R76 with a reserved app folder owned by another uid,
  and R52 with `SIGTERM` followed at once by `SIGHUP`. It leaves out the
  library's reactions to messages the real server never sends (R16's
  message that can't be decoded or doesn't fit the schema, and R18's
  `unsupported-version` refusal), which `config-sys` covers with a
  scripted server. The gate also runs init's native tests
  against its fakes for R54 to R57, and one compile that must fail for
  each case of R2.

### Build, edition and documents

- **R63:** The edition image gains exactly the entries of
  [Edition layout](#edition-layout), each ELF meeting gui-toolchain R40;
  `tests/build/edition_image.bats` checks them.
  Now: mutation-scope R36.
- **R64:** A no-change build (console-shell's definition) runs no step of
  the bundle, and a change to its sources recompiles only it and what
  links it, as gui-toolchain R14 defines; `make_noop_build.bats`,
  `component_rebuilds.bats` and the audit's `no-change build` check cover
  it.
  Now: mutation-scope R36.
- **R65:** `src/services/org.solibre.config/manifest.kdl` is a valid KDL v2 document
  whose only content is a comment saying the manifest format is designed
  later, copied unchanged into the bundle.
- **R66:** `config/identities.kdl` gains `identity "config" uid=104
  gid=104` last, and process-identities' [Identities](../process-identities/spec.md#identities)
  table its row, `config` 104 104 "the config server", with a change log
  row naming this spec's R66.
- **R67:** `config/paths.kdl` gains the file `socket` under
  `/virtual/runtime/machine/{bundle}/`, id
  `virtual-runtime-machine-bundle-socket`, which with the bundle
  `org.solibre.config` is the server's socket.
- **R68:** filesystem-hierarchy changes, each with a change log row naming
  this spec's R68: its Out of scope line no longer lists the settings API;
  its Formats rule says the config server stores program-written settings
  at `<scope root>/{bundle}/<schema-version>/<config-name>.kdl`, in a
  format it owns; its tree lists R67's socket; and its R26 says the
  edition init then gives the two settings roots to `config` (R54).
- **R69:** gui.md's Protocol section names the config server's protocol
  as the second exception to the generator rule, hand-written in its
  bundle and fuzzed until `scene-workers` moves it onto the generator.
- **R70:** The bundle's usage docs are in `src/services/org.solibre.config/docs/`,
  in the four kinds and a README, for app authors, each section of the old
  guide on one page. `README.md` says what the library is, who each page is
  for, and links the other four, this spec, the design and `docs/README.md`.
  `tutorial.md` is one guided path: declare a struct, build the schema, open
  it, read and edit it, run the event loop, and hand-edit the file to see the
  change event. `how-to.md` has a recipe for each task: groups, an enum and a
  colour; a migration; change events and event-loop integration; autosave,
  Edit and Synced (R74, R75); an Apply and Cancel dialog; a hand edit; the
  machine scope; and reading a value with no I/O, with the
  [C++ API](#c-api)'s paint example. `reference.md` has the builder
  reference, types and constraints, migration operations, scopes, limits,
  `Options`, every `Config<T>` call and the refusals of `Error`, and says
  `make docs` builds the complete API pages (R77). `explanation.md` has the
  concepts, why the server owns the files, why there are no config errors and
  no threads, the guarantees (what never fails, the only refusals, and R12's
  lost Edits), a rewrite's loss of a file's comments and layout (R23), R43's
  gap and the rule that secrets never go in a config.
  as the one exception to the generator rule, hand-written in its bundle
  and fuzzed until a later task moves it onto the generator.
- **R70:** `docs/guides/config.md`, for app authors, has: concepts and a
  quick start; a builder reference; types and constraints; scopes;
  migrations; change events and event-loop integration; autosave, Edit and
Synced (R74, R75);
  the guarantees (what never fails, the only refusals, and R12's lost
  Edits); limits; hand edits, saying that a rewrite loses a file's
  comments and layout (R23); R43's gap and the rule that secrets never go in a
  config; and worked examples, one of them the
  [C++ API](#c-api)'s paint example.
- **R71:** display-core's R32 and console-shell's R25 say init starts the
  config server before the display's helpers (R56); console-shell's
  [Edition layout](../console-shell/spec.md#edition-layout) gains this
  spec's entries and its [Smoke test](../console-shell/spec.md#smoke-test)
  this spec's rows and whole-log check. Each has a change log row naming
  this spec's R71.
- **R72:** `config/kernel.config` sets `CONFIG_INOTIFY_USER=y`, so
  `scripts/check-kconfig.sh` fails the build if it doesn't take.
- **R73:** The README's layout section names `src/services/org.solibre.config/` and
  says its usage docs for app authors are in `src/services/org.solibre.config/docs/`,
  that `docs/README.md` indexes the docs, and that `make docs` builds the API
  pages.
- **R77:** `src/services/org.solibre.config/docs/Doxyfile` has Doxygen build API pages
  from `config.h` and `core/types.h`, without the `detail` namespace, into
  `build/docs/org.solibre.config/html/`, which is never committed. It warns of
  every undocumented public declaration and fails on any warning. `make docs`
  runs it in the dev container for every bundle that has a `docs/Doxyfile`,
  and `scripts/check` runs it when a commit changes a bundle's public header
  or `Doxyfile`, so an undocumented public call fails the commit. The
  Dockerfile pins Doxygen's package version.
  Now: gate-speed-2 R6.
- **R78:** `docs/README.md` is the global index: it links the usage docs of
  each bundle that has them (R70), the architecture and each task's spec
  folder, and says each bundle keeps its usage docs in `src/<kind>/<bundle-id>/docs/`.

## Interfaces

### C++ API

The names and behaviour are fixed here; the design settles the exact
templates.

```cpp
namespace solibre::config {
enum class Scope { kEdition, kMachine };
enum class Refusal { kInvalidName, kInvalidSchema, kNotPermitted, kLimit };
struct Error { Refusal refusal; std::string message; };

struct Options {
  std::string_view app;     // app id
  std::string_view name;    // config name
  Scope scope = Scope::kEdition;
  bool autosave = true;
  std::string_view socket_path;  // empty: the service's own socket (config R5)
};

// Schema<T>::Builder(int version)
//   .Key(name, &T::member, constraints...)
//   .Group(name, &T::member, [](auto& g) { g.Key(...); ... })
//   .MigrateFrom(n, {Rename(from, to), Move(from, to), Drop(path),
//                    MapEnum(path, {{"old", "new"}, ...}),
//                    Convert(path, Conversion::kIntToDouble)})
//   .Build() -> std::expected<Schema<T>, Error>
// Constraints: Range{min, max}, MaxLength{bytes}, OneOf<E>{{E::kA, "a"}, ...},
//   MaxCount{n}.

template <class T> class Config {      // movable, not copyable
 public:
  static std::expected<Config, Error> Open(const Options&, const Schema<T>&);
  const T& Get() const;
  bool Synced() const;                  // R74
  std::vector<std::string> Edit(/* callable taking T& */);  // rejected paths
  void Save();
  void Reset();
  void OnChange(/* callable (const T&, const ChangedKeys&) */);
  int EventFd() const;
  void Dispatch();
  // Now: config R1, R3: also
  void AwaitSynced(std::chrono::steady_clock::time_point deadline);
  static Config OpenOrInMemory(const Options&, const Schema<T>&,
                               std::string_view lead);
};
}  // namespace solibre::config
```

Now: config R20: a second public header, `config_watch.h`, holds the loop
watch helper (`WatchedConfig`, `ConfigWatches<Loop>`), which names neither
`config.h` nor the toolkit.

Now: config R5: `Options` gains `socket_path`, which Open connects to when it
is not empty; tests reach a scripted service through it.

The paint example: `struct PaintSettings { std::string foo = "bar";
struct InitialStates { Tool initial_tool = Tool::kBrush; Colour
color{0xFF0000}; double stroke_size = 3.5; } initial_states; };` with
`Schema<PaintSettings>::Builder(2).Key("foo", &PaintSettings::foo,
MaxLength{64}).Group("initial-states", &PaintSettings::initial_states,
[](auto& g) { g.Key("initial-tool", &InitialStates::initial_tool,
OneOf<Tool>{…}); g.Key("color", &InitialStates::color);
g.Key("stroke-size", &InitialStates::stroke_size, Range{0.5, 100.0});
}).MigrateFrom(1, {Rename("tool", "initial-states/initial-tool")}).Build()`.

### Types and constraints

A key's node has no properties; type annotations are ignored when read,
kept on nodes the server doesn't change (R23), and not written on nodes it
writes. A scalar's node has exactly one argument and no children
block.

| Type | Member | Constraints | Valid in the file |
| --- | --- | --- | --- |
| bool | `bool` | none | `#true` or `#false` |
| int64 | `std::int64_t` | optional `Range`, inclusive | an integer within int64, every digit kept |
| double | `double` | optional `Range`, inclusive | a finite number, integer or not |
| string | `std::string` | optional `MaxLength` in bytes, up to 4096; 4096 without one | a string |
| enum | an enum type | `OneOf<E>`, naming each value it allows | a string naming one of them |
| colour | `Colour`, 8-bit red, green, blue and alpha; `Colour{0xRRGGBB}` is opaque | none | a string `#rrggbb` or `#rrggbbaa`, either case; written in lower case, `#rrggbb` when opaque |
| list | `std::vector<S>`, `S` a type above | `MaxCount` from 1 to 256, and `S`'s constraints on each element | the node's arguments, one per element, none when empty |
| group | a struct | none | a node with a children block and no argument |

### Schema rules

`Build()` and the server's `open` check these in order:

1. The version is from 1 to 65535.
2. Each name follows the key name rule and is unique among its siblings,
   and no member is bound twice.
3. At most 512 keys and groups, nested at most 8 deep.
4. Each `Range` has finite bounds with `min` at most `max`; each
   `MaxLength` and `MaxCount` is within the table's bounds; each `OneOf`
   has 1 to 64 entries whose names follow the key name rule, with no name
   or value twice.
5. Each default is a valid value.
6. Each `MigrateFrom` has `n` from 1 to below the version, no `n` twice,
   and operations whose paths are key paths of at most 8 names.
7. The schema, defaults and migrations included, is within the schema
   limit.

### Migrations

A path names, at each level, the last node of its name (R29); an
operation acts on that node only, and earlier nodes of the name stay as
unknown nodes. An operation whose source path holds nothing does
nothing. "Touches" (R35) means the paths the operation names.

| Operation | Does | Fails when |
| --- | --- | --- |
| `Rename(from, to)`, the same as `Move(from, to)` | moves the node at `from`, a key or a whole group, to `to`, making groups along `to` and replacing any node at `to` | a node along `to` isn't a group |
| `Drop(path)` | removes the node at `path` | never |
| `MapEnum(path, {{old, new}, …})` | replaces a string value, or each element of a list of strings, equal to an `old` with its `new`; other strings stay | the value isn't a string or a list of strings |
| `Convert(path, conversion)` | converts the value as below | the value isn't the conversion's source type, or the row says |

| Conversion | From, to | Fails when |
| --- | --- | --- |
| `kIntToDouble` | int64 to double | never |
| `kDoubleToInt` | double to int64, rounded half away from zero | the result is outside int64 |
| `kToString` | bool, int64 or double to a string, as the file writes it | never |
| `kStringToInt` | a decimal string to int64 | it isn't an integer within int64 |
| `kStringToDouble` | a string to double | it isn't a finite number |
| `kToList` | a scalar to a list of one | never |

### Owners and modes

| Path | Type | Owner:group | Mode | Made by |
| --- | --- | --- | --- | --- |
| each scope root | folder | `config:config` | 0755 | early boot; init gives it (R54) |
| app folder, version folder | folder | `config:config` | 0755 | server |
| config file | file | `config:config` | 0644 | server |
| `/virtual/runtime/machine/org.solibre.config/` | folder | `config:config` | 0755 | init (R55) |
| its `socket` | `SOCK_SEQPACKET` socket | `config:config` | 0666 | server (R50) |

### Config file

```kdl
// Written by the config service: org.solibre.paint app-settings.
// Comments are not kept.
config schema=2 {
    foo "bar"
    initial-states {
        initial-tool "brush"
        color "#ff0000"
        stroke-size 3.5
    }
}
```

Every file the server writes begins with those two comment lines, naming
its app id and config name. A file whose first line is the old
`// Written by the config server: ...` is read as before and gets the
new line at its next write. The config node is the last top-level node
named `config`, with the
property `schema`; other top-level nodes are unknown nodes. Its children
are the top-level keys and groups. A node the server adds goes after its
siblings, in schema order. Integers are written in decimal, doubles in the
shortest form that reads back as the same value, with a `.` or an
exponent.

### Access

Every connection has one app id, given in `hello`.

| Caller's uid | May use the app ids |
| --- | --- |
| 0 | any |
| `display` (100) | `org.solibre.display` |
| `pinned-places` (106) | `org.solibre.pinned-places` (pinned-folders R40) |
| `app` (102) | any one but a reserved app id (R76), pledged in `hello` |
| any other | none |

### Protocol

Version 1. The server answers each request in order; `changed` may come
between. The byte layout is the design's.

| Message | From | Fields | Answer |
| --- | --- | --- | --- |
| `hello` | client | lowest and highest version; app id | `welcome` and the version; or `refused` (`unsupported-version`, `invalid-name`, `not-permitted`) and the end of the connection |
| `open` | client | scope (`edition`, `machine`, or `user`, which is refused `not-permitted`); schema version; config name; schema with defaults and migrations | `opened`, a handle and the effective values; or `refused` (`invalid-name`, `invalid-schema`, `limit`) |
| `write` | client | handle; key paths and values | `written`, the handle and the rejected key paths, each with the value the server holds; or `refused` (`limit`) |
| `close` | client | handle | none |
| `changed` | server | handle; key paths and their effective values | none |

### Refusals

`unsupported-version`, `invalid-name` (an app id or config name that
breaks its rule, so no path can leave its folder), `invalid-schema`,
`not-permitted` and `limit`. The library's `Refusal` names all but
`unsupported-version`, which R18 handles.

### Limits

| Limit | Value | Past it |
| --- | --- | --- |
| Connections at once | 128 | the new one is closed at once |
| Connections at once from `app` (102) and every uid [Access](#access) gives no app id, together | 96, so 32 stay for root, `display` and `pinned-places` (pinned-folders R40) | the new one is closed at once |
| Configs open on one connection | 16 | `open` refused `limit` |
| Configs open for one app id, all connections | 64 | `open` refused `limit` |
| Config names stored per app id, scope and version | 64 | `open` of a new name refused `limit` |
| Failing configs (R40), open or kept, all app ids | 64, at most 48 counted for `app` | `open` of a config not held refused `limit` (R40), never for uid 0 or `display`; a close past it still keeps its config |
| Writes on one connection | 1000 a second | `write` refused `limit` |
| A message | 64 KiB | the connection is ended |
| A schema, encoded with its defaults and migrations | 32 KiB | `invalid-schema` |
| A config's values, encoded | 32 KiB | R8; a server-side write refused `limit` |
| A config file | 256 KiB | moved aside (R27); left out of a copy (R24) |
| Unsent bytes on one Config's connection | 256 KiB | the library drops the connection and reconnects (R16, R17) |
| Depth to which the server removes a folder: a leftover `<config-name>.kdl.new` (R20), a leftover staging copy (R24), a moved-aside copy past the newest 3 | 64 levels | entries deeper stay on disk, with no line; a staging name still taken makes the write or open's repair that needs it fail as R40 says |

The schema's own limits are in [Schema rules](#schema-rules) and
[Types and constraints](#types-and-constraints).

### Messages

Server lines begin `config-service: `; `<path>` is absolute, and in the
`cannot write` and `cannot read` rows it is the config file's, whatever
part of the path failed. A line holds
a client's app id, config name or key path only once it meets its rule;
an app id that doesn't is written `an invalid app id`.

| Text | When |
| --- | --- |
| `<path>: broken (<problem>); moved to <name>` | R27; `<problem>` is the parser's message, `not UTF-8`, `too large` or `no config node` |
| `<path>: not a <folder\|file\|socket>; moved to <name>` | R28, R50 |
| `<path>: owned by <uid>:<gid>; moved to <name>` | R24, a wrong owner or group |
| `<path>: cannot read or replace (<strerror>); moved to <name>` | R24 |
| `<path>: cannot migrate from version <s> (<problem>); using the defaults` | R33; `<problem>` as R27's row gives, or `<strerror>` |
| `<path>: <key path>: invalid value; serving the default` | R26 |
| `<path>: migrated from version <s>` | R33 |
| `<path>: migration from version <s>: <operation> failed at <key path>` | R35 |
| `<path>: no migration from version <s>; using the defaults` | R34 |
| `<app-id> <config-name> <version>: schema conflict; the later client gets its own defaults` | R38 |
| `cannot write <path>: <strerror>; retrying in <n> s` | R40 |
| `cannot read <path>: <strerror>; retrying in <n> s` | R40's missing scope root on a reload, R41 |
| `uid <uid>: refused <app-id>: <refusal>` | R42, R48 |
| `uid <uid>: ended the connection: <problem>` | R45, R46, R47 |
| `cannot create <path>: <strerror>` | R50; exits 1 |
| `usage: config-service <edition-id>` | the server's arguments aren't one edition id; exits 1 |
| `<what failed>: <strerror>` | any other fatal error; exits 1 |

### Probe

`/system/current/services/org.solibre.config/config-probe`, the app id
`org.solibre.config-probe`, config name `probe`, scope `edition`, built
with two schemas:

- **Version 1:** `count` int64 `Range{0, 100}`, 1; `title` string
  `MaxLength{32}`, `"probe"`; `tool` enum of `brush` and `pen`, default
  `brush`; group `view` with `zoom` double `Range{0.5, 8.0}`, 1.0, and
  `tint` colour, `#ff0000`; `tags` list of strings `MaxCount{4}`, `"a"`;
  `enabled` bool, `#true`.
- **Version 2:** version 1 with `tool` moved into `view` and `grid` bool,
  `#false`, added, so `view`'s keys are `zoom`, `tint`, `tool` and `grid`
  in that order; `MigrateFrom(1, {Rename("tool", "view/tool")})`.

| Command | Does |
| --- | --- |
| `config-probe show <version>` | once `Synced()` (R74), prints a line `<key path> <value>` per key in schema order, the value as the config file writes it, and exits 0 |
| `config-probe set <version> <path>=<value>…` | once `Synced()`, applies one Edit, values written as in the file; prints `rejected <path>` per rejected key; exits 0 once `Synced()` again |
| `config-probe watch <version> <seconds>` | prints `watching` once `Synced()`; at the first change event prints `changed <path>` per changed key, then `show`'s lines, and exits 0; exits 1 when the seconds pass first |

Each exits 3, printing `config-probe: no server`, when Open fails or a
wait for `Synced()` passes 5 seconds, and 2, printing
`usage: config-probe show|set|watch <version> [...]`, for any other
arguments, a version other than 1 and 2, or a `set` path the version's
schema lacks or value that doesn't parse as its key's type.

### Smoke test

As console-shell's [Smoke test](../console-shell/spec.md#smoke-test). `C`
is the probe's path and `P` is
`/library/settings/editions/dev/org.solibre.config-probe`.

| Label | Sends | Passes when |
| --- | --- | --- |
| `config service` | a shell line printing, for the process whose `comm` is `config-service`, the `Uid`, `Gid`, `Groups`, `CapPrm`, `CapEff`, `CapAmb`, `NoNewPrivs` and `Seccomp` lines of its status; the owner, group and mode of each entry of [Owners and modes](#owners-and-modes) that exists; then its `utime` and `stime` twice, 3 seconds apart | uids and gids 104, no groups, the capabilities 0, `NoNewPrivs` 1 and `Seccomp` 2; the entries as the table says; both printings equal (R53) |
| `config fresh defaults` | `C show 1`, then a line waiting up to 3 seconds for `$P/1/probe.kdl` and printing its owner, group and mode | the seven defaults of version 1 in order, status 0, then `104 104 644` |
| `config survives restart` | `C set 1 count=7 tool="pen"`; a line sending `SIGTERM` to the server and waiting up to 5 seconds for a new one; `C show 1` | no `rejected` line, status 0; a new server; `count 7` and `tool "pen"` |
| `config heals` | a line that removes the file's `title` node and makes its `count` node `count "lots"` by rewriting the file in place, then sets the file's mode to 0000 and `$P/1`'s to 0777; `C show 1 2>&1`; a line waiting up to 3 seconds for the file to hold a `title` node, then printing `$P/1`'s mode, then the file's, then the file, then the kernel log's lines holding `invalid value` | only `show`'s seven lines, among them `count 1`, `title "probe"` and `tool "pen"`, and status 0; `755`, then `644`; the file holds `count "lots"` and a `title "probe"` node; the log holds R26's line for `count` |
| `config hand edit` | a line that starts `C watch 1 10` in the background, waits for `watching`, replaces `count "lots"` with `count 9` by `sed -i`, waits for the job, and prints its output and status, then the file's owner, group and mode | `changed count`, then `count 9`, status 0, within Q3; then `104 104 644` (R24) |
| `config migrates` | a line printing `sha256sum` of `$P/1/probe.kdl`, then `C show 2`, then the sum again, then `ls $P` | `show` holds `count 9`, `view/tool "pen"` and `view/grid #false`; the two sums are equal; `1 2` |

### Edition layout

Owned by uid and gid 0.

```text
services/org.solibre.config/                  dir 0755
services/org.solibre.config/config-service     file 0755
services/org.solibre.config/config-probe      file 0755
services/org.solibre.config/manifest.kdl      file 0644
```

## Quality requirements

- **Q1:** `scripts/check` and the full `scripts/audit` pass with no floor
  or limit lowered: Mull's 80% for every new or changed C and C++ test
  program, the 80% gcovr branch floor over the bundle, the KDL writer and
  the init, and every C++ test program under AddressSanitizer and
  UndefinedBehaviorSanitizer. Code reachable only in QEMU is left out of
  the floor where the design names it, and the smoke steps prove it.
- **Q2:** The audit runs libFuzzer harnesses for 60 seconds each, under
  AddressSanitizer and UndefinedBehaviorSanitizer, from committed seed
  corpora: one over the server's decoder (R45), and one over the KDL
  round trip, which parses any input and, when it parses, checks R58's two
  equalities. A crash, leak, sanitizer report, failed check or timeout
  fails the audit.
- **Q3:** In the smoke boot, each `config-probe` run ends within 3
  seconds, and `config hand edit`'s change event arrives within 3 seconds
  of the edit.
- **Q4:** On `SIGTERM` followed at once by `SIGHUP`, with 64 configs'
  changes unwritten, each of another app id (a single app id holds at
  most 64 config names), the server exits within 2 seconds, inside
  console-shell R33's 3.
- **Q5:** `make smoke-test` still meets console-shell Q1.
- **Q6:** Every new or changed file passes its guide's linters; kinds with
  no guide, such as the seed corpora, go on the scripts' `# No guide`
  lines.

## Constraints

- **Vendor rule, zero legacy folders and incremental builds,** as
  console-shell and gui-toolchain say.
- **C++:** C++23 on musl with gui-toolchain's flags, Clang 18, so no
  reflection: the builder binds members explicitly. No third-party
  library. Hierarchy paths come from `paths.h`, identities from
  `identities.h`, and bundle ids from the Makefile.
- **Reuse:** the server builds on display-core's event loop, `UniqueFd`
  and the former seat helper's listener, moved into the service kit as
  `kit/event_loop.h`, `kit/unique_fd.h` and `kit/seqpacket.h`, and on the
  device helper's runtime-folder repair model, and the library's defaults
  follow `display-core/core/settings.h`'s pattern; the design decides
  where shared code lives.
- **Init:** C99, static, on the container's glibc; its step-import
  allowlist doesn't grow.
- **Sandbox:** `src/commands/org.solibre.sandbox`, unchanged.
- **Host:** as console-shell: QEMU 11.1 from Homebrew, Bash 4.4 or later,
  and Docker.

## Assumptions

- The file is one `config schema=<n> { … }` node, so the version is
  recorded without reserving a key name. Not chosen: a flat file with a
  reserved top-level `version` key.
- Scope is chosen in Open's options, as the instruction's
  `Open({.app, .name, .scope, .autosave})` shows; "declared by the schema"
  is read as declared by the app's code.
- Folders are 0755 and files 0644, like the hierarchy's other settings:
  since any `app` caller can open any app id (R43), tighter modes would
  protect nothing yet. When per-app identities come, the server's repairs
  (R24) apply tighter modes on their own. Not chosen: 0700 and 0600.
- The server has no capability, so it fixes a wrong owner by replacing
  the entry with a copy it owns (R24); the spike tests this. Not chosen:
  `CAP_CHOWN` and `CAP_FOWNER`, which reach every file on the main
  partition.
- Root may use any app id: it can edit the files anyway, and the probe
  runs as root in the smoke test. `display` maps only to its own bundle,
  and `display-worker` and `config` map to none.
- The socket's path is declared as `{bundle}/socket` (R67): a fixed
  segment `org.solibre.config` breaks the naming rule, which allows one
  `.`. Init makes the folder, since only root can write
  `/virtual/runtime/machine`; the server makes the socket, mode 0666,
  since every caller is checked by uid (R42).
- Open waits at most 1 second for the server's values (R5), so an app
  starts with real values rather than a flash of defaults. Not chosen:
  always returning at once with the defaults.
- A Config's own changes make no change event for it (R13), as the
  instruction's "every other subscriber" says.
- Schemas are compared without defaults or migrations (R38), so two
  builds of one app that differ only in a default share the config.
- Migration failure is per operation (R35), so one bad conversion loses
  only its keys; nodes no operation handles are carried forward (R36), so
  no data is lost silently.
- The limits' numbers, the reconnect waits, the 50 ms merge (R9), the 1
  second Open wait and the 3 kept broken copies are first choices, which
  the spike checks.
- The probe ships in the edition, as `sandbox-check` does, because the
  smoke test runs it in QEMU.
- The kernel log takes at most 10 lines in 5 seconds from one writer, so
  a burst of server lines past that is lost.
- User decision, a config service that keeps failing (R56): init keeps
  restarting it, the wait doubling from 1 up to 60 seconds while it keeps
  ending quickly, and prints `init: the config service keeps failing`
  once, so a crash caused by one file or a passing fault heals without a
  reboot; apps keep working on defaults meanwhile. Not chosen: stopping
  it for the rest of the boot after three quick ends, as the display
  does.
- User decision, comments in a hand-edited file (R23, R70,
  [Config file](#config-file)): the KDL parser drops comments, so a
  rewrite loses a file's comments and layout while keeping every node and
  value; each file's header comment and the guide say so. Not chosen:
  making the parser and writer keep comments and layout, a larger change
  to `src/internal/org.solibre.kdl/` and its fuzzing.
- User decision, system components' settings folders (R76, R24,
  [Access](#access)): app ids that belong to system components are
  reserved, refused to `app` callers, and their app folders are never
  replaced or moved aside when another owner has them, so display-core
  R57's root-owned `display.kdl` folder stays as it is. Not chosen:
  leaving every uid-0 app folder alone, or letting the server take the
  display's folder over and changing display-core R57.
- User decision, an older version with a higher one stored (R33): the
  instruction's case 5, "otherwise defaults", is read as only ruling out
  migrating backwards, so a requested version without its file migrates
  from the newest stored version below it, as the instruction's
  `MigrateFrom` line says, whatever higher versions are stored. Not
  chosen: starting from the defaults whenever a higher version is stored.
- User decision, who owns the settings roots (R54, R76): `config` owns
  both scope roots, so R76's protection of a reserved app folder, such as
  display-core R57's root-owned one, is enforced only by the server's
  code, not by the kernel. A compromised server could rename or replace
  it. This is revisited when accounts arrive. Not chosen: sticky
  `root:config 1775` roots, which would stop R24 replacing a wrong-owned
  app folder, or moving system components' settings out of the roots.
- User decision, configs kept for a failing disk (R40, Limits): only
  failing configs, open or kept, whose last write failed or whose writes
  a failed walk or failing read holds back, are counted at each open; configs merely waiting out
  R21's 1 second don't count, so a healthy disk never triggers the cap.
  Past it an `open` of a config the server doesn't hold is refused
  `limit`, the one exception to "the app still gets success" during a
  disk fault. Not chosen: dropping the oldest one's changes, no cap, or
  counting every config with unwritten client keys, which a burst of
  writes on a healthy disk would fill.
- User decision, closes past the cap (R40, Limits): the open check
  counts failing configs whether open or kept, and a
  close never drops changes, so more than 64 may be kept, bounded by the
  open limits, which already bound them while held; apps see nothing
  new. Not chosen: refusing a `write` that would make a 65th, which under
  R18 stops that Config for good, or dropping the oldest kept changes.
- User decision, who fills the cap (R40, Limits): each failing config
  counts for the uid of the last client write it holds unwritten; `app`
  may fill at most 48 of the 64, and uid 0 and `display` are never
  refused for it, so one app can't lock system components out. Not
  chosen: one pool for every uid, or exempting uid 0 and `display` with
  no share for `app`.

## Open questions

None.

## Change log

| Date | Ids | Change | Why |
| --- | --- | --- | --- |
| 2026-11-15 | R24 | The copy of a wrong-owned folder goes at most 16 folders deep, takes regular files of at most 256 KiB and at most 1024 entries; the rest stays in the moved-aside folder | Design author's finding: the copy had no bound on depth or size |
| 2026-11-15 | R21 | The once-a-second spacing excepts an open's writes (R24, R27, R28, R33), the write on close or a connection's end, and `SIGTERM`'s (R52) | Design author's finding: the spacing contradicted R21's own close write and the open's writes |
| 2026-11-15 | R24, Limits | R24's 1024 entries count only the folders and files copied, and which entries are past the 1024th is unspecified; the config file limit's row adds "left out of a copy (R24)" | spec-reviewer 1 and 2 (round 3): the count's order and the row's outcome were unstated |
| 2026-11-15 | Scope | In scope adds `src/internal/org.solibre.service-kit/` and the display bundle's moved files, includes, test kinds and Makefile rules | architecture-reviewer 13 (design round 1): the design moves shared edges into a new bundle the scope didn't name |
| 2026-11-15 | R56 | A run of more than 10 seconds, not 10 seconds or more, brings the wait back to 1 second | Spike: "within 10 seconds" is a quick end, so a run of exactly 10 seconds was both quick and not; display-core R35's tests keep the 10 seconds quick |
| 2026-11-15 | Protocol | `written` carries the value the server holds for each rejected key | Spike: R39 sets the key back to the server's value, which the library can't know from the path alone |
| 2026-11-15 | Q4 | The 64 configs are of 64 app ids | Spike: the limit of 64 config names for one app id, which the probe's own `probe` counts in, refused the 64th |
| 2026-11-15 | R17 | Unsaved Edits aren't sent on a reconnect | Spike: R17 said every unacknowledged Edit, and R10 sends an unsaved one only on Save |
| 2026-11-15 | R4 | Open is refused `limit` when the process can't make the Config's own descriptors | spec-reviewer 5, bug-reviewer 12 (spike 1): R4's closed list didn't cover descriptor exhaustion |
| 2026-11-15 | R17 | Get is the server's values with every pending Edit applied, unsaved ones included | spec-reviewer 15 (spike 1): the sentence read as dropping unsaved Edits from Get |
| 2026-11-15 | R19, Definitions | No name the server makes for itself is a valid app id, version or config file name; only a name of exactly the moved-aside shape is a moved-aside copy | bug-reviewer 4, security-reviewer 4 (spike 1): `<app>.new` and `org.example.broken-…` were other apps' folders |
| 2026-11-15 | R20 | A leftover `.kdl.new` is removed whatever its kind | bug-reviewer 14 (spike 1): a folder there failed every write |
| 2026-11-15 | R24, R28, R33 | A missing file, a hand-deleted one included, is built as R33 says; a file moved aside is rebuilt from the defaults, not migrated | bug-reviewer 7 (spike 1): R24's "from the defaults" and R33's migration overlapped |
| 2026-11-15 | R36, Migrations | A migration keeps the source's other top-level nodes and the `config` node's other properties; a path names the last node of its name, and an operation acts on that one only | spec-reviewer 17, bug-reviewer 9 (spike 1): which nodes a migration carries and which it acts on were unstated |
| 2026-11-15 | R38 | A config's schema is set afresh only once its unwritten changes are written | bug-reviewer 8 (spike 1): a reset dropped changes R40 still promised to write |
| 2026-11-15 | R39, R45 | A write naming a key path the schema lacks ends the connection, rather than being rejected with a value | spec-reviewer 16, security-reviewer 2 (spike 1): the server holds no value for such a path, and echoing paths let a client inflate held replies |
| 2026-11-15 | R40 | A scope root missing on a reload keeps the values held and retries; R30's repair covers the app and version folders only | bug-reviewer 6 (spike 1): R30 and R40 disagreed when the root went |
| 2026-11-15 | R46, Limits | A connection holding more than 256 KiB is ended; `app` may hold at most 96 of the 128 connections | security-reviewer 2 (spike 1): held replies were bounded by count only, and one uid could take every connection |
| 2026-11-15 | R56 | The keeps-failing line is printed again only after a run of more than 10 seconds | spec-reviewer 14 (spike 1): the two clauses disagreed on a run of exactly 10 seconds |
| 2026-11-15 | R59 | A client links `libconfig.a` with `libservicekit.a` | architecture-reviewer 9 (spike 1): an app's link line needs the kit |
| 2026-11-15 | Schema rules | Rule 6 bounds migration paths to 8 names | security-reviewer 7 (spike 1): a deep `Rename` built a document the writer can't write |
| 2026-11-15 | Messages | A client's app id, config name or key path is logged only once it meets its rule; the server's usage line is listed | security-reviewer 1, spec-reviewer 13 (spike 1): forged log lines and an unlisted line |
| 2026-11-15 | Constraints | Reuse names the kit's `event_loop.h`, `unique_fd.h` and `seqpacket.h` | spec-reviewer 22 (spike 1): the move deletes the files it named |
| 2026-11-15 | Assumptions | `config` keeps both scope roots; R76 is enforced by the server's code only, revisited with accounts | security-reviewer 3 (spike 1); user decision |
| 2026-11-15 | R40, Limits, Assumptions | At most 64 configs with unwritten changes and no client are kept; past that an `open` of a config not held is refused `limit` | resource-leak-reviewer 1 (spike 1): kept configs had no bound; user decision |
| 2026-11-15 | R19 | A name the server makes in a folder is no valid name for that folder's own entries, level by level | spec-reviewer 1 (spike spec 1): `probe.kdl.new` is a valid app id, so the rule as written contradicted R20 |
| 2026-11-15 | R39, R45 | A write is checked against the schema its client opened the config with, in conflict or not | spec-reviewer 2 (spike spec 1): R45 ended a client in conflict on every write, and R39 acknowledged it |
| 2026-11-15 | R4 | `limit` covers the descriptors behind `EventFd()`; a socket that can't be made is an unreachable server | spec-reviewer 3 (spike spec 1): R14 names one descriptor, and the socket's failure read two ways |
| 2026-11-15 | R4 | Open's "no disk error" excepts R40's limit on kept configs | spec-reviewer 4 (spike spec 1): R4 and R40 disagreed on their face |
| 2026-11-15 | R40, Messages | A scope root missing on a reload is logged with the `cannot read` line | spec-reviewer 5 (spike spec 1): whether it was logged was unstated |
| 2026-11-15 | R16, Limits | The library drops its connection, with no line, for a server message unlike its schema or past 256 KiB unsent | spec-reviewer 6 (spike spec 1): the library's own causes were undescribed and unbounded |
| 2026-11-15 | R24 | A replaced folder's copy is built under a staging name, and a leftover one is removed on the next open | spec-reviewer 7 (spike spec 1): a leftover copy's fate was unstated |
| 2026-11-15 | Messages | In the `cannot write` and `cannot read` rows `<path>` is the config file's | spec-reviewer 1 (spike spec 2): which path a missing scope root logged was unstated |
| 2026-11-15 | R16 | The library also drops for a message it can't decode or naming a key path it lacks; a value of the right kind that fails the library's own checks is served as the default, with no drop | spec-reviewer 13, bug-reviewer 4 (spike 2): the library dropped for causes R16 didn't name, and an older library looped dropping a value a newer server accepts |
| 2026-11-15 | R40 | A config with no client is kept only while keys clients wrote are unwritten | bug-reviewer 3 (spike 2): an unreachable load kept configs nobody had written, filling the cap |
| 2026-11-15 | R41 | A read failing after the first keeps serving the values held, not the defaults | bug-reviewer 8 (spike 2): a passing `EIO` would have sent every client the defaults |
| 2026-11-15 | R59, R62 | Fix-up and migration are a `file/` layer of their own, apart from `core/` | architecture-reviewer 5 (spike 2): the library's half of `core/` was a list of names spelt twice |
| 2026-11-15 | Limits | Uids Access gives no app id share `app`'s 96 connections, so 32 stay for root and `display` | security-reviewer 2 (spike 2): `display-worker` could hold the other 32 |
| 2026-11-15 | Limits | The server removes a folder to 64 levels; deeper entries stay on disk | resource-leak-reviewer 4 (spike 2): a remnant's fate was unstated |
| 2026-11-15 | R4, R40, Limits, Assumptions | The cap counts configs with unwritten client keys, open or kept; a close never drops changes, so more than 64 may be kept, bounded by the open limits | resource-leak-reviewer 1 (spike 2): closes during a fault kept configs past 64 unchecked; user decision |
| 2026-11-15 | R40, Limits, Assumptions | Each such config counts for the uid of the last write that left it so; `app` fills at most 48 of the 64, and uid 0 and `display` are never refused for it | security-reviewer 1 (spike 2): one app could fill the pool and lock out root and the display; user decision |
| 2026-11-15 | Assumptions | The kept-configs decision states the cap as R40 does: failing configs, open or kept, counted at each open | spec-reviewer 1 (spike-2 spec 1): the entry still said at most 64 kept, against R40 and Limits |
| 2026-11-15 | R41 | A failed read serves the defaults only when the server held no values for the config under its schema yet, whatever caused the read | spec-reviewer 2 (spike-2 spec 1), architecture-reviewer 1 (spike-2 design 1): "the config's first read" let a second client's open with a passing `EIO` reset every client to the defaults |
| 2026-11-15 | Limits | The depth row names R20's leftover `.kdl.new`, and a staging name still taken fails the write or repair that needs it as R40 says | spec-reviewer 4 (spike-2 spec 1): the row missed R20's leftover and the taken name's outcome |
| 2026-11-15 | R4 | R4 names R40's limit on failing configs | spec-reviewer 5 (spike-2 spec 1): R4's wording lagged R40's |
| 2026-11-15 | R4, R40, Limits, Assumptions | The cap counts only failing configs: client keys unwritten and the last write failed, or a failed walk or R41's failing read holding writes back, until a write succeeds; configs waiting out R21's 1 second don't count, so a healthy disk never refuses an open | spec-reviewer 3 (spike-2 spec 1): a burst within the debounce filled the cap with no disk fault; user decision |
| 2026-11-15 | Change log | This round's interim rows now record the committed wording, and a superseded R40 row is dropped | spec-reviewer 1 (spike-2 spec 2): three rows contradicted the spec |
| 2026-11-15 | R38 | An open with another schema is in conflict while the config is failing (R40), not only while a write fails | spec-reviewer 2 (spike-2 spec 2): R40's failing also covers writes a failed walk or read holds back |
| 2026-11-16 | R46 | Held change events merge into the newest of their config, not only the last message held, never across a reply; only replies count against the 64; a connection past a limit is ended as soon as it is, not at the next flush | bug-reviewer 6, spec-reviewer 1, security-reviewer 1 (rebuild 1): alternating configs never merged and ended a slow client the spec would keep; one write could hold gigabytes before the check |
| 2026-11-16 | Moved aside | A copy's number is one past the highest held for its second | spec-reviewer 2 (rebuild 1): a freed number was reused and Prune removed the newest copy |
| 2026-11-16 | R37 | A write naming a key path twice counts it once with its last value, and the reply names a rejected key once | security-reviewer 1 (rebuild 1): 512 repeats of one rejected key amplified a reply 6000-fold |
| 2026-11-16 | R30 | The read waits for 200 ms of quiet, at most 800 ms from the burst's first event | bug-reviewer 3 (rebuild 1): an editor that truncates then writes was read empty and moved aside |
| 2026-11-16 | Probe | The probe prints `config-probe: no server` and exits 3 also when Open fails | Rebuild batch 2: the probe's failed Open had no stated outcome |
| 2026-11-17 | R62 | The integration test also covers R16's drop past 256 KiB unsent against the real server; R62 leaves out only what needs init, uids or QEMU and the library's reactions to messages the real server never sends | spec-reviewer 1 (rebuild 2): the user chose to cover every id the real server can reach, not to narrow R62 |
| 2026-11-17 | R62, R46 | R62 leaves out only R16's undecodable or misfit message and R18's `unsupported-version` refusal, which the real server never sends; R18's `write` refusal is reachable (the server refuses `limit` past 1000 writes a second, and a manual-save Config's `Save` sends at once), so the integration test covers it; R46 says what the server does with a connection whose client has stopped reading | spec-reviewer 1 and 2 (rebuild 3): the first wording named `write` among the messages the real server never sends, and gave "not to narrow R62" as the reason for a row that narrowed it |
| 2026-11-19 | R70, R73, R78, Scope, Summary, R23, R43 | The usage guide `docs/guides/config.md` becomes the bundle's `src/services/org.solibre.config/docs/`: a README, a tutorial, how-to guides, a reference and an explanation, each section of the old guide on one page; R73 names the folder, and R78 adds the global `docs/README.md` index | User decision (2026-11-19): each bundle keeps its docs in `src/<kind>/<bundle-id>/docs/` in the four Diátaxis kinds, indexed from `docs/README.md` |
| 2026-11-19 | R77, R70 | The reference is also built from the public headers by Doxygen (`make docs`, `src/services/org.solibre.config/docs/Doxyfile`), and `scripts/check` fails a commit that leaves a public declaration undocumented | User decision (2026-11-19): the reference is both a hand-written page and generated API pages |
| 2026-11-21 | R69 | gui.md names the config server's protocol as the one exception to the generator rule, until a later task, not `scene-workers` | port onto master: scene-workers moved the seat helper's decoder onto the generator and left this one hand-written |
| 2026-11-21 | R66, smoke rows | The `config` identity is 104 104, not 103 103 | port onto master: scene-workers gave 103 to `display-sweeper` |
| 2026-11-21 | R56, R71, Reuse | Init starts the server before the display's helpers, the device helper and the process helper, in place of the seat helper that seat-helper-split split in two; Reuse names the former seat helper's listener and the device helper's repair model | port onto master: seat-helper-split |
| 2026-11-30 | R77 | The gate builds the pages when a header or `Doxyfile` is changed or deleted, staged or not. | gate-speed-2 R6: a deleted header built no pages. |
| 2026-12-05 | fuzz quality requirement | With `FUZZ_TIME` set, the audit runs each harness for that many seconds, not 60; unset, 60. | two-instances R43 (R48). |
| 2026-12-06 | Q2 | Each fuzz harness explored runs at least 60 seconds from its seed corpus and its fuzz corpus, and an unchanged harness replays them instead; `FUZZ_ALL=1` explores every harness | fuzz-memory R1 to R6, R20. |
| 2026-12-13 | R63, R64 | Each gains `Now: mutation-scope R36.` (every bats test, and the checks that ran them, were removed) | mutation-scope R40 |
| 2026-12-13 | R61 | Gains `Now: smoke-speed R2.` (the config rows run between the kill rows) | smoke-speed smoke-speed R15. |
| 2026-12-13 | Scope, R57, R58, R59, R65, R70, R73, R77, R78, Constraints, Assumptions, Change log | Paths moved by source-layout. Renamed by source-layout. The Config file section says the first line names the config service, and a file with the old line is read as before and gets the new line at its next write. | source-layout R14, R22, R25, R36. |
| 2026-12-20 | C++ API | `Options::socket_path`, the public way to open at a given socket | config R5, R6 |
| 2026-12-20 | R14, R15, R74, C++ API | `Now:` lines and the `AwaitSynced` and `OpenOrInMemory` calls: the synced wait, the fallback open and the In-memory Config | config R1, R3, R4 |
| 2026-12-20 | C++ API | `config_watch.h` joins `config.h` as public API | config R20 |
| 2026-12-21 | R43, R76, Access, Limits | R43 and R76 gain `Now: pinned-folders` lines, the Access table gains `pinned-places` (106) and its one app id, and the `app` pool's row says its 32 reserved connections serve it too | pinned-folders R40 and R47. |
