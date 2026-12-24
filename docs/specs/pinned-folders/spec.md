# Spec: pinned-folders

## Summary

The pinned folders get a service of their own, `org.solibre.pinned-places`,
which alone keeps them. It stores the list in the config service under its
own app id and serves it over a socket to a static client library in the
same bundle. Files and Text Editor switch onto that library and stop
opening Files' `sidebar` config, so no app opens another app id's config.
Every change, from any app, reaches every connected client at once: each
Files sidebar and each open Save or Open window of Text Editor follows it.
Init starts the service as a new identity, `pinned-places`. ADR 0029
records the rule behind it: a component reads and edits only its own
configs, and state several components share gets a service that owns it.
The users are Files and Text Editor users, app authors (through the
bundle's docs) and the later file-chooser library.

## Scope

**In scope:**

- `src/services/org.solibre.pinned-places/`: the service, the client
  library, the probe, the protocol schema, the manifest, tests and docs,
  and its `services/org.solibre.pinned-places` line in
  `config/kind-map.txt` (ADR 0015).
- Files and Text Editor moving onto the client library; Files' `sidebar`
  config and its code deleted; their docs updated (R54).
- The config service's access rules for the new identity (R40), and the
  sandbox helper's connect right (R51).
- Init's service table, `config/identities.kdl`, the edition image, the
  smoke test's text checks, the gate's boundary rules, ADR 0029, the
  glossary, `docs/README.md`, the README, and `Now:` lines in the specs
  R47 names.

**Out of scope:**

- Step 3's file-chooser and file-operations libraries; their pins port is
  backed by this client then.
- Enforcing config ownership at run time, which waits for per-app
  identities (the sandbox vibe).
- Reordering pins: pins stay in the order added; a move request is a
  later task (user, 2026-12-21).
- Removing or marking pins whose folder is gone: they stay as R49 says
  until a later task (user, 2026-12-21).
- Pinning files, and per-app pin lists.
- Spreadsheet's pins and every other app's adoption, which wait for the
  adoption vibe (user, 2026-12-21).
- Carrying over the pins in Files' `sidebar` config, and removing that
  orphaned config file (config-service leaves garbage collection out too).
- New QEMU reference images.

## Definitions

- **files-app, config, config-service, process-identities, console-shell,
  text-editor, seat-helper-split:** the specs in
  `docs/specs/<name>/spec.md`; "files-app R20" is its R20. Pinned folder,
  Pinned-places service, App id and In-memory Config are as the glossary
  says.
- **The service:** the pinned-places service. **Client library:** its
  static library. **Client:** one connection to the service's socket; a
  **Pins client** is one object of the client library.
- **Pin path:** a string of 1 to 1,024 bytes of valid UTF-8 that begins
  with `/`, is one or more segments joined by single `/`, none of them
  empty, `.` or `..`, and doesn't end in `/`. `/users/user/Notes` is one;
  `/`, `notes`, `/a//b`, `/a/` and `/a/../b` aren't.
- **The list:** the pinned folders, in order: at most 16 pin paths, no
  two equal.
- **At or below:** a pin is at or below a path when it equals the path or
  begins with the path followed by `/`.
- **Change:** a request or stored-list update after which the list
  differs.
- **Unreachable:** the service's socket is missing, refuses the
  connection, or the connection ended.
- **Logged:** the service writes the line of [Messages](#messages) to
  stderr, which is the kernel log.

## Requirements

### Requests

- **R1:** `pin` with a path appends it to the list. It is refused
  `invalid-path` when the path isn't a pin path, and otherwise `full` when
  16 are pinned and the path isn't one of them. A path already pinned is no
  change, answered `done`. A path that is empty or over 1,024 bytes never
  gets this far: the message doesn't decode (R15), for R2 to R4 as well.
- **R2:** `unpin` with a path removes it, keeping the others' order;
  refused `invalid-path` when it isn't a pin path; a path not pinned is no
  change, answered `done`.
- **R3:** `follow` with an old and a new path replaces, in each pin at or
  below the old path, that leading old path with the new one, in place
  (files-app R20's rename). Afterwards a pin over 1,024 bytes is removed,
  and of pins now equal the first in the list is kept. Refused
  `invalid-path` when either path isn't a pin path. Acceptance: list
  `/h/a`, `/h/a/b`, `/h/c`, `follow /h/a /h/z` gives `/h/z`, `/h/z/b`,
  `/h/c`.
- **R4:** `drop` with a path removes every pin at or below it (files-app
  R20's Trash); refused `invalid-path` when it isn't a pin path.
- **R49:** The service checks paths as text only and never looks at the
  file system for them: a pin whose folder is gone, or never was a
  folder, stays until `unpin`, `follow` or `drop` changes it, and the
  sidebar shows files-app R20's can't-open message when it is clicked.
- **R5:** The service handles one request at a time, across every
  connection, in the order it reads them, and answers each on its own
  connection in order, every answer carrying the list as it then is. Two
  clients pinning different paths at the same moment both land, in the
  order handled, and both end with the same list.
- **R6:** After each change, every other connection that has had its
  `welcome` gets `changed` with the new list, before the service handles
  another request; each connection sees the lists in the order the changes
  were made. No change sends no `changed`.

### Storage

- **R7:** The service keeps the list in the config of
  [Stored config](#stored-config) through the config library, and is the
  only component that opens it. Each change is one Edit of `pinned`,
  autosaved (config-service R9).
- **R8:** With no stored list the list is empty; the service never reads
  Files' `sidebar` config, so the pins it held aren't carried over. After
  the service restarts, it serves the list last stored (config-service
  R21's timing bounds what a crash loses).
- **R9:** When the config's values break the list's rules, as a hand edit
  can, the service serves and stores the list with each element that
  isn't a pin path, each later duplicate and each element after the 16th
  removed, order kept, and logs how many it dropped.
- **R10:** A change event of its config (config-service R13), such as a
  hand edit, makes the service apply R9 and send `changed` to every
  welcomed connection when the list differs.
- **R11:** The service opens its config with the fallback open (config R3)
  and accepts no connection until `Synced()` is first true, dispatching
  the config meanwhile, before it enters the sandbox; clients see it as
  unreachable until then. Later
  losses of the config service don't stop it: it serves and changes the
  list, and the config library sends it on reconnecting (config-service
  R15 to R17).

### Connections

- **R12:** Only once `Synced()` is first true (R11), the service removes
  a non-folder at its socket's path, then binds and listens on a
  `SOCK_SEQPACKET` socket of [Owners and modes](#owners-and-modes), then
  enters the sandbox (R20), then accepts; until then clients find a stale
  socket or none. A folder at that path, or any
  failure, logs `cannot create <path>: <strerror>` and exits 1.
- **R13:** The service takes each connection's uid from `SO_PEERCRED` and
  serves uid 0 and `app`; any other uid's connection is closed at once and
  logged.
- **R14:** Clients and the service speak [Protocol](#protocol), one
  message a packet. A client's first message is `hello` with the lowest
  and highest versions it speaks; the service answers `welcome` with the
  highest both speak (1 for now) and the list, or `refused
  unsupported-version` and ends the connection.
- **R15:** A message that doesn't decode (a message of the service's kind,
  `welcome`, `done`, `refused` or `changed`, counts as one, and so does a
  `pin`, `unpin`, `follow` or `drop` whose path is empty or over 1,024
  bytes), a message before `hello`, a
  second `hello`, a message carrying descriptors, or no `hello` within 5
  seconds of the accept ends the connection without a reply, logged.
- **R16:** The service never waits for a client. It holds what a
  connection can't take, keeping only the newest held `changed` after the
  last held answer. A connection with more than 64 held answers or 64 KiB
  held is ended at once. A connection whose sends fail for good gets
  nothing more and is read until it closes.
- **R17:** The service keeps to [Limits](#limits).
- **R18:** The protocol is a schema in the bundle from which
  `tools/protogen` emits the encoders and decoders, as gui.md's
  "Defined by a schema" rule requires of every parser of untrusted data.

### The service process

- **R19:** Init service-starts `pinned-places-service` from the bundle as
  `pinned-places`' uid and gid, with no supplementary groups and no
  capability (process-identities R4, R25), and no arguments; given any,
  it logs its usage line and exits 1.
- **R20:** Once listening and before it accepts, the service enters
  `org.solibre.sandbox`'s sandbox with an allow-list of the calls it
  makes, which the design lists, and limits its file access with
  `sandbox_restrict_paths` to two rules: removing its socket from its own
  runtime folder, and R51's connect right on the config service's runtime
  folder, `/virtual/runtime/machine/org.solibre.config/`, so its config
  can reconnect (source: research/landlock-unix-connect.md). Its
  `socket` call is allowed only for `AF_UNIX`. It needs no
  shared library besides musl's and the C++ runtime. Acceptance: the
  `pinned-places-sandboxed` test enters the service's syscall rules in a
  child, where `socket(AF_UNIX)` works and `AF_INET` and `AF_INET6` end
  the child with `SIGSYS`; and the smoke test's `pinned places reconnect` row, run after the config
  service's restart, finds a pin made then in the stored config; its
  `pinned places service` row finds the usage line of R19 and `SIGHUP`
  ignored (R21).
- **R21:** On `SIGTERM` the service runs the synced wait on its config
  (config R1, R2) to a deadline 1 second later, removes its socket and
  exits 0. It ignores `SIGHUP`. Any other fatal error is logged and exits
  1.
- **R22:** The service uses no CPU time while no message, config dispatch
  or reconnect is due.
- **R51:** `sandbox.h` gains `SANDBOX_PATH_CONNECT`, `0x10U`: connecting
  to, or sending with an explicit address to, a pathname `AF_UNIX` socket
  that is the rule's file or beneath its folder; it is Landlock's
  `LANDLOCK_ACCESS_FS_RESOLVE_UNIX`. Without this right such a connect,
  to a socket whose listener isn't in the caller's Landlock domain, fails
  with `EACCES` on the pinned kernel (source:
  research/landlock-unix-connect.md). On a kernel whose Landlock doesn't
  handle that access (ABI below 9) the right is accepted and has no
  effect. seat-helper-split R36 holds otherwise; the sandbox library's
  tests cover the mapping.

### Init and identity

- **R23:** Init's service table gains the service's row after the config
  service's, so `SERVICES_MAX` becomes 5. Init starts it only while the
  config service runs, without waiting for it otherwise; it backs off,
  prints and is signalled as config-service R56 says of the config
  service, with the texts `the pinned-places service` in
  `init: cannot start the pinned-places service: <strerror>` and
  `init: the pinned-places service keeps failing`. Before each start
  init makes its runtime folder as config-service R55 says, with
  [Owners and modes](#owners-and-modes). The leftover sweep doesn't end
  it.
- **R24:** `config/identities.kdl` gains `identity "pinned-places"
  uid=106 gid=106` last, so the generated header has it.

### The client library

- **R25:** The client library is one public header,
  `src/services/org.solibre.pinned-places/pinned_places.h`, and a static
  library, in namespace `solibre::pinned_places` with the Pins client as
  class `Pins` (ADR 0003), C++23 without exceptions or RTTI. Apps include
  nothing else of the bundle. The call names and shapes are the design's
  API section, which binds the docs (R43).
- **R26:** Opening a Pins client takes a lead text and, optionally, a
  socket path to connect to instead of the service's own (the test seam).
  It never fails and returns without waiting.
- **R27:** `Pinned()` returns the list last received on the current
  connection, or the last one held, empty if none, with each of the Pins
  client's own unanswered requests applied in order by R1 to R4's rules.
  It does no I/O.
- **R28:** Pin, unpin, follow and drop apply to `Pinned()` at once and
  send the request. Each returns whether `Pinned()` changed, or the
  refusal R1 to R4 give, in which case nothing is sent.
- **R29:** A change listener is called, inside Dispatch only, with the new
  list each time `Pinned()` changes other than by the Pins client's own
  request: another client's change, the first list, a reconnect (R33), or
  an answer that differs from what the client applied, such as a `full`
  refusal after another app pinned. A listener is not called when the list
  is unchanged.
- **R30:** The Pins client has one descriptor for its whole life, readable
  while Dispatch has work (a message, a reconnect due); Dispatch does all
  the work due without blocking. It starts no thread, installs no signal
  handler, and blocks only in R31's wait. It is used from one thread, and
  config's loop watch helper (config R20) watches it unchanged. When it
  can't make its descriptor, it has none (-1) for its whole life, writes
  R32's line at once and never connects, `Pinned()` and the requests
  working as R27 and R28 say, and R31's wait running to its deadline.
- **R31:** The wait, given a deadline, dispatches until the Pins client
  holds a list received on its current connection and every request it
  sent is answered, or the deadline passes, blocking on its descriptor
  alone between dispatches. A signal doesn't end it early; begun synced or
  past its deadline, it dispatches once and returns.
- **R32:** While the service is unreachable, `Pinned()` and the requests
  work as R27 and R28 say. The first time in its life a Pins client finds
  the service unreachable it writes, in one write to standard error,
  `<lead>cannot reach the pinned-places service; keeping the pinned
  folders in memory` and a newline, and never again. It reconnects first
  100 ms later, then after waits that double up to 2 seconds. A Pins client
  that holds more than 256 KiB the service hasn't taken drops its
  connection as one it found unreachable, and reconnects the same way.
- **R33:** On each `welcome`, the Pins client sends its unanswered
  requests in order, those made while unreachable included, and the
  service's list with them applied becomes `Pinned()`.
- **R34:** The Pins client drops its connection, with no line, when a
  service message doesn't decode (a message of the client's kind, `hello`,
  `pin`, `unpin`, `follow` or `drop`, counts as one), when a message is cut
  short by the 32 KiB limit or carries descriptors, or when one comes out
  of turn, such as an answer to no request, and reconnects as R32 says.
- **R35:** Destroying a Pins client closes its connection without
  waiting; requests the service hasn't read are lost.

### Files and Text Editor

- **R36:** Files' `PinStore` is backed by a Pins client opened with lead
  `files: `. Add to Sidebar and Remove from Sidebar send `pin` and
  `unpin`, with files-app R19's enabling rules unchanged; a rename sends
  `follow` and a move to the Trash `drop` (files-app R20), and Files no
  longer rewrites the list itself.
  Now: file-libraries R4, R11: the port is the file-chooser library's
  `PinStore`, and the adapter that backs it is `PinnedPlacesStore`, in
  `file_chooser/pinned_places_store.{h,cc}` of this bundle, not Files'.
- **R37:** Every Files window's sidebar shows `Pinned()` and follows each
  change at once, Files' own and every other client's.
- **R38:** Files watches the Pins client with config's loop watch helper,
  named `pinned-places`, as config R8 to R10 say of its configs, and runs
  R31's wait with its `windows` synced wait to one deadline 1 second
  after opening, and again after `Run` returns, as config R11 says.
- **R39:** Text Editor opens a Pins client with lead `text-editor: `,
  watches it as R38 says and runs no wait.
  Now: file-libraries R11: it opens the adapter of R36's note.
  Each Save and Open window shows
  `Pinned()` when it opens and its sidebar follows each change while it is
  open.
  Now: adoption R1, R2: Spreadsheet and the demo do the same, with leads
  `spreadsheet: ` and `demo: ` and their own `cannot watch the
  pinned-places config` lines.
- **R40:** The config service lets `pinned-places`' uid use only the app
  id `org.solibre.pinned-places`, which becomes a reserved app id
  (config-service R76), refused `not-permitted` to `app`. Its connections
  count with root's and `display`'s, outside the pool config-service's
  Limits give `app`.
- **R41:** `browse/sys/pins_config.{h,cc}`, `SidebarConfig`, its schema,
  their tests and Files' `sidebar` config are deleted. When the run ends,
  every config library open in `src/` outside the config bundle names its
  own bundle's app id. Spreadsheet's windows still show no pinned folders.
  Now: adoption R1, R2: Spreadsheet's and the demo's windows show the
  pinned folders, as R39 says; each links the client library as Text
  Editor does.

### Rules, docs and other specs

- **R42:** The gate's boundary rules refuse an include of the bundle's
  service or internal files from outside the bundle, and an include from
  an app of any file of the bundle but the client library's public
  header. Each rule has a breach patch in `scripts/breaches/` that it
  refuses.
  Now: file-libraries R11: the client library has a second public header,
  `file_chooser/pinned_places_store.h`, which Files and Text Editor may
  include and which names only the header, the vocabulary and the
  file-chooser library's port; an app names `pinned_places.h` nowhere.
  Now: adoption R3: Spreadsheet and the demo are held by the same rules
  and may include that header from their `main.cc` alone; two more
  breach patches refuse the rest.
- **R50:** A gate rule refuses a config library open, in any source
  outside the config bundle, whose app id is another bundle's, telling a
  config open's app id from other uses of a bundle id (such as the
  desktop naming `org.solibre.files` to launch it) as the design says.
  It has a breach patch it refuses.
- **R43:** The bundle's docs in `src/services/org.solibre.pinned-places/docs/`:
  `README.md` says what the service and library are, who each page is
  for, and links the others, this spec, the design and `docs/README.md`;
  `tutorial.md` opens a Pins client, shows the list, pins a folder and
  sees another client's change; `how-to.md` wires it to the toolkit's loop,
  waits at start and exit, follows a rename, and tests against a socket;
  `reference.md` has every call, request, refusal, limit and message;
  `explanation.md` has why a service owns the pins (ADR 0029), the live
  update, the in-memory fallback, the ordering of R5, and that gone
  folders' pins and reordering wait for a later task. A `Doxyfile` builds
  the public header's API pages as config-service R77 says.
  Now: file-libraries R11: `reference.md` also has `PinnedPlacesStore`'s
  calls, `how-to.md` hands it to `FolderChooser`, and the `Doxyfile` builds
  `file_chooser/pinned_places_store.h` too.
- **R44:** `docs/adr/0029-*.md` records that a component reads and edits
  only its own app id's configs, and that state several components share
  gets a service that owns it; it cites config-service R43 as the gap,
  names R50's rule as the build-time check, and says run-time enforcement
  waits for per-app identities in the sandbox vibe. The config bundle's
  `explanation.md`, where it says any app can open any other app's
  configs, gains that an app opens only its own app id and the gate
  refuses another bundle's (R50), linking ADR 0029.
- **R45:** `docs/README.md` indexes the bundle's docs, ADR 0029 and this
  spec; the README's layout section names the bundle.
- **R46:** The edition image gains exactly [Edition layout](#edition-layout);
  `manifest.kdl` is as config-service R65's. `config/kind-map.txt` gains
  `services/org.solibre.pinned-places`. The smoke test gains
  [Smoke test](#smoke-test)'s rows after the config rows, so after
  `config survives restart`, and its
  whole-log checks gain `init: the pinned-places service keeps failing`.
- **R47:** Each of these gains a `Now: pinned-folders Rn` line and a change
  log row: files-app R19, R20, R31 and Files config (R36 to R39, R41);
  config's first (step 3) and pinned-folders Out of scope lines, its
  Config edge definition (`ConfigPins`), R8, R10, R11, R12 and its
  `files: cannot keep the <name> config` Messages row (R38, R39, R41),
  R17 (R50) and R20, which also watches a Pins client (R30);
  config-service R43, R76, Access and its Limits row for `app`'s pool
  (R40); process-identities' Identities table, a `pinned-places` 106 106
  row (R24); seat-helper-split R36 and its Sandbox path rules (R51);
  text-editor's `cannot watch the sidebar config` Messages row (R39);
  scene-workers' Schema files, whose top node gains an optional
  `namespace` (default `display`, a hyphen written as an underscore in the
  C++ namespace), and Q4 and R2, whose shared transport's codec types move
  to the service kit (R18);
  console-shell R25 (R23), its Edition layout and Smoke test (R46);
  filesystem-hierarchy's tree, whose
  `/virtual/runtime/machine/{bundle}/socket` is each service's own socket,
  the config and pinned-places services' (R12).
- **R48:** The gate runs unit tests of the pure parts; an integration test
  that runs the service against temporary sockets and a file-and-pipe
  double of the config library's store, covering R1 to R22 and R49 but what
  the design names as needing init, uids or QEMU, and but the service's
  edge over the real config library (R7, R10 and R11's reconnect), which
  the smoke rows cover. No gate check covers R11's fallback open: its
  line, `pinned-places-service: cannot keep the pinned folders: <message>`,
  shows on the console only when the stored config can't be opened. Client library tests against a scripted service for R26
  to R35; the probe's tests for R52; the sandbox library's tests for R51;
  the config service's tests for R40 (`not-permitted` to `app`'s hello
  naming the app id, allowed for `pinned-places`); the identities
  generator's test for R24; init's native tests for R23; Files' and Text
  Editor's tests for R36 to R39; and the smoke rows for R20 and R51 on the
  pinned kernel.
- **R52:** The bundle ships `pinned-places-probe`, built on the client
  library, as in [Probe](#probe).
- **R53:** The two later tasks, reordering pins and removing or marking
  pins whose folder is gone, are each written as a todo item in the
  git-ignored `.vibes/ideas/pinned-folders-later.md`, and the run's final
  report lists them.
- **R54:** Files' `docs/explanation.md` and `docs/reference.md` and Text
  Editor's `docs/explanation.md` say the pinned folders come from the
  pinned-places service through the client library and follow every
  change live, linking the bundle's docs, and no longer mention the
  `sidebar` config.

## Interfaces

### Protocol

Version 1; the byte layout is the generator's. `<list>` is the whole list.

| Message | From | Fields | Answer |
| --- | --- | --- | --- |
| `hello` | client | lowest and highest version | `welcome`, version, `<list>`; or `refused unsupported-version` and the end |
| `pin`, `unpin`, `drop` | client | path | `done <list>` or `refused <refusal> <list>` |
| `follow` | client | old path, new path | as `pin` |
| `changed` | service | `<list>` | none |

Refusals: `unsupported-version`, `invalid-path`, `full`.

### Stored config

Edition scope, app id `org.solibre.pinned-places`, config name `pinned`,
schema version 1: key `pinned`, a list of strings, `MaxCount{16}`, each
`MaxLength{1024}`, default empty.

### Owners and modes

| Path | Type | Owner:group | Mode | Made by |
| --- | --- | --- | --- | --- |
| `/virtual/runtime/machine/org.solibre.pinned-places/` | folder | `pinned-places:pinned-places` | 0755 | init (R23) |
| its `socket` | `SOCK_SEQPACKET` socket | `pinned-places:pinned-places` | 0666 | service (R12) |

### Limits

| Limit | Value | Past it |
| --- | --- | --- |
| Connections at once | 64 | the new one is closed at once |
| A message | 32 KiB | the connection is ended (R15) |
| Held for one connection | 64 answers or 64 KiB | the connection is ended (R16) |
| Unsent bytes of a Pins client | 256 KiB | the client drops the connection and reconnects (R32) |

### Messages

Service lines begin `pinned-places-service: `.

| Text | When |
| --- | --- |
| `cannot keep the pinned folders: <message>` | R11, the fallback open's lead |
| `dropped <n> stored pins that break the rules` | R9 |
| `uid <uid>: refused` | R13 |
| `uid <uid>: ended the connection: <problem>` | R15, R16 |
| `cannot create <path>: <strerror>` | R12; exits 1 |
| `usage: pinned-places-service` | R19; exits 1 |
| `<what failed>: <strerror>` | any other fatal error; exits 1 |

App lines: `<lead>cannot reach the pinned-places service; keeping the
pinned folders in memory` (R32), and config R10's `<app>: cannot watch the
pinned-places config` (R38, R39). `files: cannot keep the sidebar config:
…` goes.

### Edition layout

Owned by uid and gid 0.

```text
services/org.solibre.pinned-places/                         dir 0755
services/org.solibre.pinned-places/pinned-places-service    file 0755
services/org.solibre.pinned-places/manifest.kdl             file 0644
services/org.solibre.pinned-places/pinned-places-probe      file 0755
```

### Probe

`/system/current/services/org.solibre.pinned-places/pinned-places-probe`,
with lead `pinned-places-probe: `. Each command runs R31's wait to a
deadline 5 seconds after opening, and again after its request.

| Command | Does |
| --- | --- |
| `pinned-places-probe list` | prints each pin on a line, in order, and exits 0 |
| `pinned-places-probe pin <path>`, `unpin <path>` | sends the request; on a refusal prints `refused <refusal>` and exits 1, otherwise exits 0 |

Each exits 3, printing `pinned-places-probe: no service`, when a wait
ends with the Pins client not synced (R31), and 2, printing
`usage: pinned-places-probe list|pin|unpin [<path>]`, for any other
arguments.

### Smoke test

`X` is the probe's path and `F` is the stored config file,
`/library/settings/editions/dev/org.solibre.pinned-places/1/pinned.kdl`.

| Label | Sends | Passes when |
| --- | --- | --- |
| `pinned places reconnect` | `X pin /smoke/pinned`; a line waiting up to 3 seconds for `F` to hold `/smoke/pinned` and then printing `found`; a hand edit of `F` that changes `/smoke/pinned` to `/smoke/edited`; a line waiting up to 3 seconds for `X list` to name `/smoke/edited` and then printing `edited`; `X unpin /smoke/edited`; `X list` | status 0 with no `refused` line; `found`; `edited`; status 0; no `/smoke/pinned` or `/smoke/edited` line (R10, R20, R51) |
| `pinned places service` | a shell line printing, for the process whose `comm` is `pinned-places-s` (the name's first 15 bytes), the `Uid`, `Gid`, `Groups`, `CapPrm`, `CapEff`, `CapAmb`, `NoNewPrivs`, `Seccomp` and `SigIgn` lines of its status; the owner, group and mode of each entry of [Owners and modes](#owners-and-modes); then its `utime` and `stime` twice, 3 seconds apart; and the service's file run with the argument `x`, then `status` and its status | uids and gids 106, no groups, capabilities 0, `NoNewPrivs` 1, `Seccomp` 2, `SigIgn` with the `SIGHUP` bit set (R21); the entries as the table says; both printings equal (R22); the line `pinned-places-service: usage: pinned-places-service` and `status 1` (R19) |

## Quality requirements

- **Q1:** `scripts/check` and the full `scripts/audit` pass with no floor
  or limit lowered: Mull's 80% for each new or changed test program, the
  80% gcovr branch floor over the bundle, the sandbox library and init,
  and every C++ test program under AddressSanitizer and
  UndefinedBehaviorSanitizer.
- **Q2:** The audit fuzzes the service's generated decoder as it does
  every generated decoder.
- **Q3:** In the integration test, a change by one client reaches another
  Pins client's listener within 100 ms.
- **Q4:** On `SIGTERM` followed at once by `SIGHUP`, the service exits
  within 2 seconds, inside console-shell R33's 3.
- **Q5:** `make smoke-test` still takes under 420 seconds, console-shell
  Q1's limit as desktop Q5 changed it.
- **Q6:** Every new or changed file passes its guide's linters.

## Constraints

- C++23 on musl, Clang 18, no exceptions or RTTI, errors as
  `std::expected`; no third-party library; vendor sources untouched.
- The service builds on the service kit (event loop, owned descriptor,
  seqpacket listener) and the config library; the client library sits
  below the toolkit and names no toolkit header (ADR 0026), and is watched
  through `Application::Watch` (ADR 0028).
- Identities from `identities.h`, paths from `paths.h` (the socket is
  `virtual-runtime-machine-bundle-socket`, config-service R67), bundle ids
  from the Makefile.
- Init: C99; its step-import allowlist doesn't grow. The sandbox helper
  changes only by R51.
- The kernel is Linux 7.3.3, Landlock ABI 11 (source:
  research/landlock-unix-connect.md).
- Tests are native; the smoke test adds text checks only. Tests name ids
  as `Covers: pinned-folders Rn`.
- American spelling; "service", never server or daemon; no `-service`
  affix in the bundle id.

## Assumptions

- User decision, the name (2026-12-21): the bundle, its config's app id,
  identity, runtime folder and program are named for `pinned-places`; the
  user-facing term stays Pinned folder, since what is pinned is still only
  folders. Not chosen: `org.solibre.pinned-folders`, `org.solibre.sidebar`.
- User decisions (2026-12-21): the list starts empty (R8); reordering and
  gone folders' pins wait for a later task (Out of scope, R49);
  Spreadsheet shows no pins (R41); a gate rule checks config app ids
  (R50).
- The program is `pinned-places-service`, as the config service's is
  `config-service`; only bundle ids drop the affix.
- `pin` of an already-pinned path and `unpin` of an unpinned one succeed
  with no change, so two apps doing the same at once both succeed.
- After `follow`, a pin past 1,024 bytes is removed, as Files' `Pins`
  does today, and a duplicate keeps the first, since a gone folder's pin
  (R49) can collide.
- Only uid 0 and `app` may connect (R13): no other identity needs the
  pins yet.
- Requests made while unreachable are replayed on reconnect (R33), as
  config-service R17 resends Edits; since requests are operations, not
  whole lists, they merge with other apps' changes.
- The service waits for its config before listening (R11), so clients
  replay onto the stored list instead of an empty one overwriting it.
- R20's connect rule is on the config service's runtime folder rather
  than its socket, since the service removes and remakes the socket on
  each start and a rule names an open descriptor.
- Files and Text Editor watch the Pins client through config's loop watch
  helper unchanged, so its line says `pinned-places config`.
- A Pins client's own requests call no listener (R29), as a Config's own
  Edits make no change event; Files updates its windows itself.
- The reconnect waits, limits and 1-second waits follow the config
  service's and Files' existing ones.

## Open questions

None.

## Change log

| Date | Ids | Change | Why |
| --- | --- | --- | --- |
| 2026-12-21 | R20 | Acceptance names the `pinned-places-sandboxed` test of the `socket` rule | rebuild-3 spec-reviewer 1: the AF_UNIX clause had no evidence |
| 2026-12-21 | R19, R21, Smoke test | The `pinned places service` row runs the service with an argument and checks `SigIgn` | rebuild-2 spec-reviewer 2: the usage line, its status and the `SIGHUP` ignore had no evidence |
| 2026-12-21 | R10, Smoke test | The `pinned places reconnect` row makes a hand edit of the stored list and lists it | rebuild-2 spec-reviewer 3: no check made the real config library's change event reach the service |
| 2026-12-21 | R48 | R11's fallback open is named as covered by no gate check, and how its line shows | rebuild-2 spec-reviewer 3: R48 claimed smoke coverage that doesn't exist |
| 2026-12-21 | R20 | The `socket` call is allowed only for `AF_UNIX` | rebuild-1 security-reviewer 1: the service takes untrusted packets and needs no network socket |
| 2026-12-21 | R9 | Elements after the 16th are removed and counted | rebuild-1 spec-reviewer 4: the code did it, the spec was silent |
| 2026-12-21 | R1, R15 | A path that is empty or over 1,024 bytes doesn't decode | rebuild-1 spec-reviewer 5: the schema limits the path field, so the connection ends |
| 2026-12-21 | R32, Limits | A Pins client drops the connection past 256 KiB unsent | rebuild-1 spec-reviewer 6: the code did it, the spec was silent |
| 2026-12-21 | R34 | A message cut short, with descriptors or out of turn drops the connection with no line | rebuild-1 spec-reviewer 7, bug-reviewer 2 |
| 2026-12-21 | R48 | The integration test names its file-and-pipe double | rebuild-1 spec-reviewer 3: the design's change log moved it, the spec was never changed |
| 2026-12-21 | R30 | A Pins client that can't make its descriptor has none, says R32's line at once and never connects | Design: R26's open never fails, so this case needed an outcome |
| 2026-12-21 | Probe | Exit 3 when a wait ends with the Pins client not synced, rather than with no list received | Design: the probe uses the public `Synced()`, so a request left unanswered is also no service |
| 2026-12-21 | R30 | A client with no descriptor works as R27 and R28 say and its wait runs to its deadline, instead of "as R32 says" | design-1 spec-reviewer-spec-3 1: R32 also reconnects, which such a client never does |
| 2026-12-21 | R47 | Scene-workers' Schema files, Q4 and R2 gain `Now:` lines | design-1 project-docs-reviewer 1: the design adds the schema's `namespace` and moves the codec types to the service kit |
| 2026-12-22 | R36, R39, R42, R43 | `Now: file-libraries` lines: the adapter is the bundle's `file_chooser/pinned_places_store.h`, a second public header apps may include; the docs cover it | file-libraries R11, build batch 3. |
| 2026-12-24 | R42 | A `Now: adoption R3` line: Spreadsheet and the demo are held by the same rules and may include the adapter header from `main.cc` alone | adoption R3, build batch 1, entry 1. |
| 2026-12-24 | R39, R41 | `Now: adoption R1, R2` lines: Spreadsheet and the demo open a Pins client with leads `spreadsheet: ` and `demo: ` and their windows show the pinned folders | adoption R1, R2, build batch 3, entries 1 and 2. |
