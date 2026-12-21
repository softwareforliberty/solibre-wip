# Spec: seat-helper-split

## Summary

The display's one root helper, `seat-helper`, becomes two programs in the
display bundle, split by the powers each needs, as
`docs/architecture/gui.md` ("Isolation, uids and crash survival") is
changed to say. The **process helper** alone keeps `CAP_SETUID` and
`CAP_SETGID`. It starts scene workers and test clients, signals them, and
runs the leftover sweep. The **device helper** opens the screen and input
devices for the core, takes them back, and makes the runtime folder, with
no capability once the folder is made and its socket bound, confined by
Landlock path rules and a seccomp list. Each helper has its own socket,
its own versioned interface generated from the KDL schema, and its own
fuzzer harness. Init starts and supervises all three display processes. A
crashed helper is restarted without ending the other helper, the core or
the windows on screen, and the core reconnects to it. The users are M2's
crash survival and `toolkit-demo`, which build on the display, and the
developer, through `make run` and `make smoke-test`.

## Scope

**In scope:**

- `src/services/org.solibre.display/`: the two helpers in place of `seat-helper/`,
  the code they share in `helper-common/`, the core's side of both
  connections, `shared/`, and the schemas in `protocol/`.
- `src/commands/org.solibre.init/`'s display supervision.
- `src/commands/org.solibre.sandbox/`'s path rules, `sandbox-check`'s seventh case
  and `config/kernel.config`'s Landlock options (R36, R37).
- The Makefile, `scripts/check`, `scripts/audit`, the import checks, the
  smoke scripts, the tests and fuzz seeds under `tests/`, and the README.
- `docs/architecture/gui.md`, and the edits R32 makes to display-core,
  scene-workers, process-identities, console-shell and test-scaffolding.

**Out of scope:**

- M2: workers outliving the core, and re-adoption by a new core.
- A mount namespace for either helper, and path rules or a seccomp list
  for the process helper.
- Any change to what the core, the workers or the test client draw, or to
  the `worker` and `app` interfaces.
- Restarting the core's screen without exiting after the screen is taken
  back (R16).

## Definitions

- **display-core, scene-workers, process-identities, console-shell,
  gui.md:** as display-core defines them. "display-core R7" is its R7.
- **Device helper:** the program `device-helper` in the display bundle.
  **Process helper:** the program `process-helper` there. **The helpers:**
  the two of them. **Core, worker, test client, runtime folder, service
  start, protocol error, started process, end the processes of an
  identity:** as display-core and scene-workers define them.
- **Device socket:** `seat/devices` in the runtime folder. **Process
  socket:** `seat/processes`. Paths are in [Runtime folder](#runtime-folder).
- **Stopping:** a helper that gets `SIGTERM` first sends `stopping` on its
  connection (R4, R13). **Arrived:** a message the helper sent before its
  connection ended, whether or not the core has read it. Before it judges
  an end, the core reads every message that arrived. **Stop:** the end of a
  helper connection after
  `stopping` arrived on it, or while the helper process that served it
  still runs 1 second after the end (a process that has ended runs no more,
  whether or not it has been reaped), which means the helper ended it itself
  (R3, R9) and has taken back its devices or swept. **Crash:** any other end
  of a helper connection.
- **Claimed process:** a process the process helper didn't start that it
  takes as started on a connection (R10).
- **The rest rule:** scene-workers' rule that a smoke row that ends a
  display process starts no sooner than 11 seconds after the running core
  and helpers started.

## Requirements

### Device helper

- **R1:** Init service-starts the device helper as uid 0 and gid 0, with no
  supplementary groups.
- **R2:** At its start, before it makes any entry, the device helper
  empties its bounding, inheritable and ambient capability sets and keeps
  only `CAP_CHOWN` in its permitted and effective sets. Then, before it
  listens, it makes the entries that [Runtime folder](#runtime-folder) gives
  it, as display-core R2 says, with display-core R2's messages and exit
  status 1, replacing anything other than a folder at the device socket's
  path. It leaves an existing folder that already has its table's owner,
  group and mode as it is, so a restart never changes it, even for a
  moment. It changes nothing inside `core/`, `apps/` or `workers/`, and
  nothing at the process socket's path.
- **R3:** display-core R3 to R7, the `open` table and display-core R54
  hold for the device helper's socket and the `devices` interface. It takes
  one connection at a time, only from `display`'s uid. It never waits to
  send. A message its decoder rejects ends the connection. When the
  connection ends while the device helper runs on, it takes back every
  device it opened for that connection.
- **R4:** On `SIGTERM`, the device helper sends `stopping` on its
  connection, if one is open, before it takes any device back. Then it acts
  as display-core R7 says: it takes back every device, removes the device
  socket and exits 0. Any other end of the device helper, a fatal error's
  included, takes no device back, so the core carries on with them (R17).
- **R5:** The device helper does nothing else. It starts no process and
  signals none. It opens only allowed devices, the runtime folder's
  entries, and the folders it resolves them from: `/`, the machine runtime
  folder, `/virtual/devices/` and `/virtual/kernel`, and
  `/virtual/devices/dri` and `/virtual/devices/input` for its path rules
  (R35). It writes only the
  runtime folder, and prints only its messages. It links nothing besides
  musl, the C++ runtime and the sandbox archive (R6), and imports no
  function that starts, runs or signals a process or changes its ids.
  Before it listens, once R2's entries are made and its socket is bound, it
  sets `no_new_privs`. It then empties its permitted and effective sets, so
  all five sets are empty, and makes itself non-dumpable, since otherwise
  the process helper, also uid 0, could trace it or take its descriptors.
  It reads no request before then.
- **R6:** Next, still before it listens, the device helper enters its
  sandbox through `src/commands/org.solibre.sandbox`: first R35's path rules, then
  a seccomp allow-list. The list holds no call
  that signals a process, changes a file's owner or mode, starts a process
  or runs a program. It allows `ioctl` only with `EVIOCREVOKE` and
  `DRM_IOCTL_DROP_MASTER`, through argument rules (scene-workers R56).
  Under the list, any call off it is killed by the sandbox.
- **R35:** The device helper's path rules (R36) allow only:
  - reading, writing and device `ioctl`s on the files beneath
    `/virtual/devices/dri` and `/virtual/devices/input`, nodes added there
    later included;
  - removing a file from `seat/`, which it does to the device socket alone
    (R4). A rule can't name one file, so this would also let it remove the
    process socket, which denies the display no more than refusing every
    `open` already could.

  It resolves devices through `/virtual/kernel` with no rule there, since
  Landlock checks neither `O_PATH` opens, `readlinkat` nor `fstatat`.
  Every other open of a file to read or write it, and every making,
  removing, renaming, linking or truncating, fails with `EACCES`: a write
  to `/virtual/processes/sys/kernel/core_pattern` or
  `/virtual/processes/sysrq-trigger`, a read of a file beneath
  `/virtual/kernel`, or a read-write open of a block node, for example. Of
  `dri/` and `input/`, one missing at its start gets no rule. When an open
  of a node beneath one of them fails with `EACCES` because that folder had
  no rule or has been removed since its start (devtmpfs removes it with its
  last node), the device helper prints `<the folder's path> was made after
  its start` and exits 1, so init starts it again with a rule for the
  folder now there (R22), and the core survives the end as a crash (R17,
  R18). When R36's call fails, the device helper prints display-core's
  `<what failed>` line and exits 1.

### Sandbox helper and kernel

- **R36:** `src/commands/org.solibre.sandbox` gains `sandbox_restrict_paths`,
  declared in [Sandbox path rules](#sandbox-path-rules). It sets
  `no_new_privs`, then restricts the calling thread, and every thread and
  process it starts later, with a Landlock ruleset that handles every
  filesystem access right the running kernel's Landlock has. Each rule
  allows its rights on its file, or on everything beneath its folder; any
  other access fails with `EACCES`. It returns 0, or, changing nothing:
  - `-EINVAL` when `rules` is `NULL` and `count` isn't 0, `count` is above
    `SANDBOX_MAX_PATH_RULES`, a rule's rights are 0 or hold an unknown bit,
    or a file's rule holds `SANDBOX_PATH_REMOVE`;
  - `-EBADF` for a descriptor that isn't open;
  - `-EOPNOTSUPP` when the kernel has no Landlock, has it disabled, or has
    an ABI below 5, which lacks the device `ioctl` right.

  Any other refusal returns the kernel's negative errno, `no_new_privs`
  perhaps set. process-identities R15 holds for it. `config/kernel.config`
  sets `CONFIG_SECURITY_LANDLOCK=y` and a `CONFIG_LSM` that names
  `landlock`, so `scripts/check-kconfig.sh` fails the build if either
  doesn't take.
  Now: pinned-folders R51: the rights gain `SANDBOX_PATH_CONNECT`, a
  file's or a folder's, which an unknown bit no longer includes; on an ABI
  below 9 it is accepted and has no effect.
- **R37:** `sandbox-check` gains a seventh case, after process-identities'
  six, `path rules refuse what they leave out`. Its child opens
  `/virtual/processes/sys/kernel/core_pattern`,
  `/virtual/processes/sysrq-trigger` and `/virtual/devices/vda` read-write,
  and `/virtual/kernel/kernel/uevent_seqnum` to read, closing each and
  writing nothing. Then it enters path rules allowing reading, writing and
  device `ioctl`s beneath `/virtual/devices/dri` and
  `/virtual/devices/input`, as R35 gives the device helper, and opens the
  four again. It passes when the child exits 0, having opened each of the
  four before the rules, got `EACCES` from each after them, and opened
  read-write an `event<n>` node beneath `/virtual/devices/input` after
  them. It makes, removes and writes no file, so process-identities R18
  holds as written, and the `sandbox` smoke rows of process-identities and
  console-shell pass on seven `ok` lines.

### Process helper

- **R7:** Init service-starts the process helper as uid 0 and gid 0, with
  no supplementary groups.
- **R8:** Before it listens, the process helper binds the process socket,
  with the owner and mode [Runtime folder](#runtime-folder) gives it. First
  it waits until `seat/` is a folder, not a link, with owner `root`, group
  `display` and mode 2750, checking every 100 ms for up to 5 seconds, then
  prints `<the path of seat/> is not ready` and exits 1. It replaces
  anything other than a folder at the socket's path, and prints
  `<the socket's path> is a folder` and exits 1 when a folder is there. A
  failure to remove, bind or set the socket prints `cannot create <the
  socket's path>: <strerror>` and exits 1. It makes and changes no other
  runtime folder entry.
- **R9:** display-core R3 and R6 hold for the process socket and the
  `processes` interface. scene-workers R9 to R13 hold for `start-worker`,
  `start-app`, `signal`, `ended` and the sweep, with this spec's R10 to R13
  added.
  scene-workers' `Workers and apps the helper holds` limit holds, claimed
  processes included. scene-workers R13's sweep at a connection's end runs
  only when that connection's `claim` arrived, since the core may end a
  connection before it sends one (R15).
  Now: toolkit-demo R6, R8 (`start-app` also starts the demo, and the
  interface is version 2).
  Now: desktop R10 to R12: `start-app` is `start-test-client`, and
  `start-bundle` and `start-desktop` start the others; the interface is
  version 3.
- **R10:** The first request after `hello` on each connection is `claim`.
  Any other first request, or a second `claim`, is a protocol error.
  - **Both lists empty:** the helper runs scene-workers R13's sweep, then
    replies `ok`.
  - **Otherwise:** the helper claims each listed pid that is alive with the
    real uid of its list's identity (`display-worker` for `workers`, `app`
    for `apps`). It replies `ok`, then sends `ended` with how `gone` for
    each other listed pid. A pid listed twice is a protocol error.
  Now: desktop R11: `claim` has a third list, `desktop`, claimed as the
  desktop's uid, and `apps` holds the found apps' pids as well as a test
  client's; `workers` takes 17.
- **R11:** A claimed process counts as started on that connection for
  scene-workers R9 to R13. Since the helper can't reap it, its end is sent
  as `ended` with how `gone` and value 0.
  Now: desktop R11: the desktop's and a found app's processes count too,
  claimed as the desktop's and the app's uid.
- **R12:** A worker or test client the helper starts runs its program only
  once the helper, having sent its `ok`, lets it. If the helper ends before
  then, the process ends without running it.
  Now: toolkit-demo R6 (the demo is started this way too).
  Now: desktop R10, R11: an app of the core's finding and the desktop are
  started this way too.
- **R13:** On `SIGTERM`, the process helper sends `stopping` on its
  connection, if one is open, then runs scene-workers R13's sweep, removes
  the process socket and exits 0. Any other end of the process helper
  leaves every worker and app running.
- **R14:** The process helper does nothing else. It starts only
  scene-workers R9's and R10's processes and R13's short-lived signalling
  children, and signals only as scene-workers R11 and R13 say, claimed
  processes included (R11). It opens only the two programs those processes
  run from the display bundle, `/virtual/processes`, `seat/`, the process
  socket, and the folders on the way to each from `/`. It opens no device
  and links nothing besides musl and the C++ runtime. It writes only the
  process socket, prints only its messages, and imports no `ioctl`. At its
  start, before it waits for `seat/` (R8), it empties its bounding,
  inheritable and ambient capability sets and keeps only `CAP_SETUID` and
  `CAP_SETGID` in its permitted and effective sets, which it holds from
  then on. Before it listens, once its socket is bound, it sets
  `no_new_privs`.
  Now: toolkit-demo R6 (it also opens the demo's program,
  `/system/current/applications/demo.app/demo`, and starts no other).
  Now: desktop R10, R11: it opens the desktop's program and, for
  `start-bundle`, one entry of an `.app` folder of the bundle roots, each
  without following a symlink, and starts no other.

### Display core

- **R15:** The core connects to each socket as display-core R9 and
  scene-workers R16 say for the helper socket. It tries every 100 ms, a
  fixed step, until 10 seconds after its start, or after a crash for 5
  seconds (R17). A try counts as not made, and the core ends it, when its
  connection ends before the helper's `hello` or the `hello` hasn't arrived
  100 ms after the connect. At the core's start, a process helper
  connection also counts as not made when it ends before the reply to the
  first `claim` arrives (R19), a `stopping` in its place included. When the
  time runs out, the core prints
  `cannot reach the device helper: <strerror>` or `cannot reach the process
  helper: <strerror>`, with the last try's error, and exits 1. That error is
  the connect's own, `ECONNRESET` when the connection ended before the
  `hello` or the first claim's reply, or `ETIMEDOUT` when the `hello`
  hadn't arrived within 100 ms or the core still awaits the first claim's
  reply.
- **R16:** On a stop, the core prints `lost the device helper` or `lost the
  process helper` and exits 1, as display-core R9 did for the seat helper.
  The end of the device helper's connection before the core has its screen
  (display-core R10) does the same. A helper message that the core's
  decoder rejects, or a valid one that breaks a rule of
  [Interfaces and messages](#interfaces-and-messages), is a protocol error:
  the core prints `device helper: <problem>` or `process helper:
  <problem>` and exits 1, since the helper takes back its devices or
  sweeps once the connection ends (R3, R9). So is any message after
  `stopping`, which is the last a helper sends, and an `ended` with how `gone`
  and a value other than 0. So is a reply to the core's
  `open` or `close` that hasn't arrived 250 ms after the request, with the
  problem `no reply within 250 ms`.
- **R17:** On a crash, the core carries on. It keeps its screen, cursor,
  card, windows, workers, app connections and every descriptor it holds,
  and input still reaches it. It connects to that socket again as R15 says,
  the 5 seconds counted from the crash.
- **R18:** Once it is connected to a new device helper, the core opens
  every input device again through that helper and closes the descriptors
  the old helper gave. So each input descriptor it then holds came from the
  helper now running, and a device added while none ran is used. It keeps
  its screen descriptor. Every key and button held when it opens them again
  is released, and each release is handled as any release the user makes,
  changing the keyboard state and display-core R22's click included. These
  two promises are libinput's, and only the smoke test of the spike showed
  them: no test of the rebuild holds a key across the device helper's kill
  (Unattended decision, 2026-11-21, in the change log). While it has no device helper,
  libinput's `open`
  fails with `ENODEV`, as does an `open` whose reply hadn't arrived when
  the device helper's connection ended.
- **R19:** On each connection to the process helper, the core's first
  request is `claim`, with the pids of the workers and test clients it
  holds that haven't been reported ended. At its start that is none, so
  both lists are empty. Until the claim's reply arrives it sends no other
  request, and a reply other than `ok` is a protocol error (R16). After
  that reply, it sends, in order, the requests it would have sent while it
  had no connection and those whose reply hadn't arrived when the last
  connection ended.
  Now: toolkit-demo R8 (the requests are those of version 2).
  Now: desktop R11, R21: the claim also lists the desktop's pid, and each
  found app that runs, under `apps`; the requests are those of version 3.
- **R20:** For scene-workers R47, a worker's `ended` with how `gone` counts
  as an exit with status 0 when the core holds none of that worker's
  windows but has held one. Otherwise it is a crash, printed `worker <pid>
  ended: gone`, a worker that ended without running (R12) included.
- **R21:** At its start, the core does scene-workers R16's removal of
  `workers/` entries and binds the app socket once the reply to its first
  `claim` arrives, in place of the helper's `hello`. display-core R13's
  descriptors "from the helper" are those from the device helper.

### Init

- **R22:** In place of display-core R32's helper, init starts the device
  helper, then the process helper, then the core. It starts the core only
  while both helpers run. display-core R33, R35 to R37 and the display
  failure definition hold for each of the three. Each is started again when
  it ends, no sooner than 1 second after its previous start. Three quick
  ends in a row of any one of them are a display failure. After a failure,
  each that runs gets `SIGTERM`. When one ends by a signal, init writes
  `init: the device helper ended by signal <n>`, `init: the process helper
  ended by signal <n>` or `init: the display core ended by signal <n>` to
  the kernel log at its default level, which console-shell R42 keeps off
  the consoles, as the display's messages are, in place of display-core
  R33's silence; an exit, with any status, still prints nothing.
- **R23:** A start failure prints `init: cannot start the device helper:
  <strerror>`, `init: cannot start the process helper: <strerror>` or
  display-core R34's core line.
- **R24:** scene-workers R52 and R54 hold. scene-workers R53 holds only
  before init releases `tty1` after a display failure. A helper's start
  after its first is preceded by no sweep.
  Now: desktop R11: scene-workers R53 also ends the processes of `desktop`.
- **R25:** A helper's end and its restart signal nothing else and wait for
  nothing else. The other helper and the core run on.

### Protocol

- **R26:** `protocol/` holds `devices.kdl` and `processes.kdl` in place of
  `seat.kdl`, each one interface at version 1 with the messages in
  [Interfaces and messages](#interfaces-and-messages). scene-workers R2 to
  R7 hold for both.
  Now: toolkit-demo R8 (`processes` is version 2, as `app` and `worker` are).
- **R27:** Each helper decodes the core's messages with its interface's
  generated decoder, and the core decodes each helper's with the other
  side's.

### Build, edition and documents

- **R28:** The edition image loses `seat-helper` and gains exactly the
  entries in [Edition layout](#edition-layout). Both helpers meet
  gui-toolchain R40. `tests/build/edition_image.bats` checks them.
  Now: mutation-scope R36.
- **R29:** A no-change build runs no step of either helper. Editing one
  helper's sources recompiles only that helper, and editing `shared/` or
  `helper-common/` recompiles only what uses it. `make_noop_build.bats`,
  `component_rebuilds.bats` and the audit's `no-change build` check cover
  them.
  Now: mutation-scope R36.
- **R30:** The native tests cover:
  - the device helper's folder (R2), as uid 0 with only `CAP_CHOWN` in the
    audit's container, and its requests and take-back (R3 to R6) over
    socket pairs, including a fatal error's exit, which takes no device
    back;
  - the device helper's path rules (R35) in its sandboxed test, over the
    lookup test's fake tree: writing the tree's stand-in for
    `/virtual/processes/sys/kernel/core_pattern`, opening read-write its
    stand-in for a block node, and reading a file beneath its stand-in for
    `/virtual/kernel`, all files the test could reach before, each fail
    with `EACCES`, while opens through the lookup still succeed; and an
    open beneath an `input/` removed and made again after the rules exits
    1 with R35's line;
  - the sandbox's path rules (R36): each bad list, changing nothing, and an
    access no rule allows failing with `EACCES`;
  - the process helper's requests, claims, start order and stop (R8 to
    R14), as a non-root uid with only `CAP_SETUID` and `CAP_SETGID` in the
    audit's container, including a connection that ends before its `claim`
    and sweeps nothing;
  - the core's connects, stops, crashes, re-opens, claims, held requests
    and `gone` (R15 to R21), against fake helpers, including a helper that
    ends the connection and keeps running, a helper message the core
    rejects, a `hello` or reply that doesn't arrive in time, and a helper
    that ends with messages the core hasn't read;
  - init's supervision of the three (R22 to R25), against its fakes,
    including the line for an end by a signal and none for an exit.
- **R31:** In gui.md:
  - "The seat helper holds the root powers" names the two helpers, the
    jobs and powers of each, the device helper's confinement (R5, R6) with
    the paths R35 allows it, and that a crash of either leaves the other,
    the core and the windows running. It says that the process helper,
    holding `CAP_SETUID`, can in effect do anything root can, and is kept
    safe only by its size, its fuzzer and its narrow interface. Its "Not
    chosen" gains one helper with both jobs, and a private mount namespace
    for the device helper.
  - "Leftovers in M1" and "Startup" say what R13, R22 and R24 say.
  - The Open items line on the runtime folder says what this task settled
    ([Runtime folder](#runtime-folder)).
- **R32:** display-core's, scene-workers' and process-identities' specs
  change as the [Requirement map](#requirement-map) says: each mapped
  requirement, definition or table keeps its text and id, and gains a last
  line `Now: seat-helper-split <the ids or sections its row gives it>.`,
  such as `Now: seat-helper-split Runtime folder.` Where a row names each
  item with its own part, the item takes only that part's ids or
  sections, such as `Now: seat-helper-split Messages.` for display-core's
  Message definition. In console-shell, R25
  and R41 gain that line for R22, its Smoke test's `sandbox` row gains it for
  R37, and its Edition layout names the two helpers in place of
  `seat-helper`. In test-scaffolding, R20's reasons name the
  device helper's lookup test and each helper's privileges test in place
  of the seat helper's. Each spec gains a change log row naming this
  spec's R32.
- **R33:** The README's layout section names both helpers and what each
  does.
- **R34:** The smoke test changes as [Smoke test](#smoke-test) says, and
  scene-workers R63's `make run` still holds.
  Now: toolkit-demo R71 (its second boot also runs the demo's rows).

## Interfaces

### Edition layout

Owned by uid and gid 0. `device-helper` links the C++ runtime, and the
sandbox archive statically. `process-helper` links only the C++ runtime.

```text
services/org.solibre.display/device-helper        file 0755
services/org.solibre.display/process-helper       file 0755
```

### Runtime folder

This replaces display-core's and scene-workers' tables. Paths are relative
to `/virtual/runtime/machine/org.solibre.display/`, and `seat/socket` is no
longer made.

| Path | Type | Owner:group | Mode | Made by |
| --- | --- | --- | --- | --- |
| `.` | folder | `root:root` | 0755 | device helper |
| `seat/` | folder | `root:display` | 2750 | device helper |
| `seat/devices` | `SOCK_SEQPACKET` socket | `root:display` | 0660 | device helper |
| `seat/processes` | `SOCK_SEQPACKET` socket | `root:display` | 0660 | process helper |
| `core/` | folder | `display:display` | 0755 | device helper |
| `core/frame-times`, `core/windows` | file | `display:display` | 0644 | core |
| `core/apps` (Now: desktop R21) | file | `display:display` | 0644 | core |
| `apps/` | folder | `display:app` | 2750 | device helper |
| `apps/socket` | `SOCK_SEQPACKET` socket | `display:app` | 0660 | core |
| `workers/` | folder | `display-worker:display` | 2770 | device helper |
| `workers/<pid>` | `SOCK_SEQPACKET` socket | `display-worker:display` | 0660 | worker |

Only root and `display` can search `seat/`, so only the core can reach
either socket. Its set-group-id bit gives both sockets the `display` group
with no capability.

### Interfaces and messages

Both have sides `core` and `helper`, and a `max-size` of 512. Each helper
answers each request, in order, with one `reply`, or with `opened` for an
`open` that succeeds. `ended` may come between them. `stopping` is the last
message a helper sends.

`devices`:

| Message | From | Fields |
| --- | --- | --- |
| `open`, `close`, `reply`, `opened` | as scene-workers' `seat` | as there |
| `stopping` | helper | none |

`processes`, with a struct `process` holding `pid`, an `i32` of at least 1:

| Message | From | Fields |
| --- | --- | --- |
| `claim` | core | `workers` and `apps`, each a list of at most 16 `process` |
| `start-worker`, `start-app`, `signal`, `reply` | as scene-workers' `seat` | as there |
| `ended` | helper | `pid`; `exited` and its status, `killed` and its signal, or `gone` and 0 |
| `stopping` | helper | none |

Now: toolkit-demo Process interface (`start-app` takes `program`, and its
`title` is 0 to 64 bytes).

Now: desktop R10 to R12: version 3, with a `max-size` of 1024: `start-app`
is `start-test-client` (a `title` of 1 to 64 bytes), and `start-bundle` and
`start-desktop` are added; `claim` has `workers` of at most 17, `apps` of at
most 16 and `desktop` of at most 1.

### Messages

These replace display-core's `seat-helper` rows and its two core lines
about the seat helper, and scene-workers' helper row.

| Program | Text | Then |
| --- | --- | --- |
| device helper | `device-helper: ` and display-core's five `seat-helper` texts | as there |
| device helper | `device-helper: <path> was made after its start`, with the folder's full path | exits 1 (R35) |
| process helper | `process-helper: <path> is not ready`, `process-helper: <path> is a folder`, `process-helper: cannot create <path>: <strerror>`, each with the full path R8 names | exits 1 (R8) |
| process helper | `process-helper: <what failed>: <strerror>`, for any other fatal error | exits 1 |
| process helper | `process-helper: display processes remain after 5 seconds` | carries on |
| core | `display-core: cannot reach the device helper: <strerror>`, and the same for `the process helper` | exits 1 |
| core | `display-core: lost the device helper`, `display-core: lost the process helper` | exits 1 |
| core | `display-core: device helper: <problem>`, `display-core: process helper: <problem>` | exits 1 (R16) |
| core | `display-core: worker <pid> ended: gone` | R20 |
| init | `init: cannot start the device helper: <strerror>`, and the same for `the process helper` | a display failure |
| init | `init: the device helper ended by signal <n>`, and the same for `the process helper` and `the display core`, in the kernel log | as R22 says |

### Sandbox path rules

Added to `sandbox.h` (R36), with `sandbox_restrict_paths` marked
`SANDBOX_MUST_USE`:

```c
#define SANDBOX_MAX_PATH_RULES 8
#define SANDBOX_PATH_READ   0x1U /* read files; list folders */
#define SANDBOX_PATH_WRITE  0x2U /* write files */
#define SANDBOX_PATH_DEVICE 0x4U /* ioctl on device files */
#define SANDBOX_PATH_REMOVE 0x8U /* remove a file from a folder */
#define SANDBOX_PATH_CONNECT 0x10U /* connect to a pathname unix socket */

struct sandbox_path_rule {
	int fd;              /* an open descriptor of a folder or a file */
	unsigned int rights; /* SANDBOX_PATH_* allowed on and beneath it */
};

int sandbox_restrict_paths(const struct sandbox_path_rule *rules,
			   size_t count);
```

Now: pinned-folders R51: `SANDBOX_PATH_CONNECT` is added, as above.

### Requirement map

Each requirement, definition and table of display-core and scene-workers
that names the seat helper, and process-identities R9, R16, R24, its
Sandbox check cases and its `sandbox` smoke row, now holds as this table
says.

| Requirement | Now |
| --- | --- |
| display-core Definitions: Helper, Helper socket, The display, Display failure, Message | Helper: the two helpers (R1, R7); Helper socket: the device socket and the process socket (Runtime folder); The display: the core and both helpers (R22); Display failure: of any of the three (R22); Message: written by either helper or the core (Messages) |
| display-core R1 | each helper: R1, R7 |
| display-core R2 | the device helper, R2; the process socket, R8 |
| display-core R3, R6, R54; scene-workers R6, R8 | each helper on its own socket and interface: R3, R9, R27 |
| display-core R4, R5, R7, Helper requests | the device helper: R3, R4 |
| display-core R8; scene-workers R15 | R5 and R6; R14 |
| display-core R9; scene-workers R16 | R15 to R17, R21 |
| display-core R10, R12, R13 | the core with the device helper; R18, R21 |
| display-core R32 to R37 | R22 to R25; R33's "prints nothing when either … ends" holds only for an exit (R22) |
| display-core Edition layout | R28, Edition layout |
| display-core R46; scene-workers R64 | R30 |
| display-core R47, R48; scene-workers R58 | R28, R29 |
| display-core R59 | init disables Ctrl-Alt-Del before it starts the device helper (R22) |
| display-core Q1's unreached outcomes | still accepted for the device helper's take-back (R3, R4): R30 tests that it makes the calls, and the spike checks the master release once |
| display-core Q2, Q4; scene-workers Q2, Q4 | Q2, Q3 |
| scene-workers Q1's sanitizer exemption | Q1 |
| scene-workers Definitions: helper, the `seat` interface, Protocol error "In the helper" | helper: the helper that serves the connection (R3, R9); the `seat` interface: `devices` and `processes` (R26); Protocol error "In the helper": each helper (R3, R9) |
| scene-workers R1 | R26 |
| scene-workers R9 to R13, the helper's limit | the process helper: R9 to R13; R13's "display-core R7's take-back follows" is dropped, since the device helper takes back on its own (R3, R4) |
| scene-workers R14 | the device helper, which no longer empties `workers/` (R2) |
| scene-workers R18, R20, R41, R45, R48 | the core with the process helper (R9) |
| scene-workers R47 | R20 adds `gone` |
| scene-workers R53 | R24 |
| scene-workers Window record | a pid from the process helper (R9) |
| process-identities R24 | gui.md names the two helpers and the jobs of each (R31) |
| process-identities R9, R16 | the sandbox's path rules and Landlock's kernel options (R36) |
| process-identities Sandbox check cases, its Smoke test's `sandbox` row | a seventh case, and seven `ok` lines (R37) |
| Runtime folder tables, Messages rows | this spec's [Runtime folder](#runtime-folder) and [Messages](#messages) |
| display-core's `display identities`, `seat restarts`, `display falls back`; scene-workers' rest rule | [Smoke test](#smoke-test) |

### Smoke test

Now: smoke-speed R2 (the config rows run between the kill rows).

The `sandbox` row passes on R37's seven `ok` lines. The rest rule covers
the core and both helpers. `display identities`
prints the status lines of `device-helper` and `process-helper` in place of
`seat-helper`'s, with a `Seccomp` line for each, and passes when:

- the device helper is at R1's ids, with `CapPrm`, `CapEff`, `CapBnd` and
  `CapAmb` all 0, `NoNewPrivs` 1 and `Seccomp` 2;
- the process helper is display-core's old helper row: R7's ids,
  `CapPrm` and `CapEff` `00000000000000c0`, `CapBnd` and `CapAmb` 0,
  `NoNewPrivs` 1 and `Seccomp` 0;
- the entries the helpers make, and `core/frame-times`, are as the table
  above says. scene-workers' `worker identities` still checks
  `apps/socket`, `core/windows` and `workers/<pid>`.

`seat restarts` sends `SIGTERM` to the device helper. It passes when a new
device helper and a new core run within 10 seconds, then `scene-light`
shows within 30 seconds, and the kernel log holds `display-core: lost the
device helper`. `display falls back` also needs no device helper and no
process helper to remain.

The two new rows run between `windows return` and `window close`. Each
starts once the rest rule allows it.

| Label | Sends | Passes when |
| --- | --- | --- |
| `device helper killed` | `SIGKILL` to the device helper; once a new one runs, an absolute move to (320, 200), a click on `Two`'s button, then `SIGKILL` to `Two`'s worker | A new device helper within 5 seconds, and these pids unchanged: the core's, the process helper's, both test clients' and `One`'s worker's. No `display-core: lost` line, and `init: the device helper ended by signal 9` in the kernel log. `scene-light` within 10 seconds of the kill, compared in the bottom-right 100 by 100 pixels alone, since the windows cover the rest. `cursor-moved` in its regions within 5 seconds. The new helper's descriptors name every event device (`/event<n>` paths) the core's do. `device-helper-click` (`Two`'s count 1) in `Two`'s frame within 5 seconds, the frame compared alone. Within 10 seconds of the worker's kill, `Two` is `ok` with a new worker pid, and `device-helper-click` is in its frame |
| `process helper killed` | `SIGKILL` to the process helper; once a new one runs, an absolute move to (320, 200), a click on `Two`'s button, then `SIGKILL` to `Two`'s worker | A new process helper within 5 seconds, and these pids unchanged: the core's, the device helper's, both test clients' and both workers'. No `display-core: lost` line, and `init: the process helper ended by signal 9` in the kernel log. `scene-light` within 10 seconds of the kill, compared as in the device row. `cursor-moved` in its regions within 5 seconds. `process-helper-click` (`Two`'s count 2) in `Two`'s frame within 5 seconds, the frame compared alone. Within 10 seconds of the worker's kill, `Two` is `ok` with a new worker pid, `process-helper-click` is in its frame, and the old worker's pid is gone |

Each click reference holds `Two`'s button as its row leaves it: hovered in
the device row, whose move enters it, and not in the process row, whose
pointer is already at (320, 200) after the device row's worker restart
drew the button unhovered.

## Quality requirements

- **Q1:** `scripts/check` and the full `scripts/audit` pass with no floor
  or limit lowered:
  - Mull's 80% for every C and C++ test program;
  - the 80% gcovr branch floor over the new and changed C++, over the
    init, and over the sandbox's path rules (R36);
  - every C++ test program run under AddressSanitizer and
    UndefinedBehaviorSanitizer.

  The one exception besides the worker's `sandboxed` test (scene-workers
  Q1) is the device helper's sandboxed test, which runs R6's real
  allow-list and so runs without both sanitizers (a User decision entry).
  Every other test of both helpers runs under them. Code that needs a real
  device or QEMU is left out of the floor, as display-core Q1 says, and the
  design names it; R37's case, which runs only on the booted system, is
  among it, as `sandbox-check`'s six are.
- **Q2:** The audit runs a libFuzzer harness over each generated decoder:
  one per interface and receiving side, eight in all. It also runs
  scene-workers Q2's path-check harness, over what the `devices` decoder
  accepts, and display-core's KDL harness. Each runs for 60 seconds under
  AddressSanitizer and UndefinedBehaviorSanitizer, from a committed seed
  corpus that `make update-fuzz-seeds` rewrites. A crash, leak, sanitizer
  report or timeout fails the audit.
- **Q3:** Each helper holds at most 2,000 lines, counted
  by `scripts/count-code-lines.sh` as scene-workers Q4 counts:
  - over its own sources, `src/services/org.solibre.display/helper-common/` and
    `src/services/org.solibre.display/shared/`, with code the two helpers share
    counted in both;
  - without generated code, `shared/transport.*` or `shared/sealed.*`.

  The gate fails naming the helper, its count and its limit.
- **Q4:** `make smoke-test` still meets console-shell Q1.
- **Q5:** Every new or changed file passes its guide's linters. The schemas
  go on the scripts' `# No guide` lines.

## Constraints

- **As scene-workers' Constraints say:** the vendor rule, zero legacy
  folders, incremental builds, and C++23 on musl with `-fno-exceptions`,
  `-fno-rtti` and `std::expected` errors. Identities come from
  `config/identities.kdl`, and the sandbox helper is
  `src/commands/org.solibre.sandbox`. Our libudev, `src/libraries/org.solibre.udev`, is
  unchanged. Python tools import as `tools.<pkg>` and run as
  `python -m tools.<pkg>`.
- **Init:** C99, static, on the container's glibc. Its step-import
  allowlist doesn't grow, and only `sys/pid1.c` and `sys/sweep.c` signal.
- **Host:** as display-core.

## Assumptions

- **Names:** the programs are `device-helper` and `process-helper`, the
  interfaces `devices` and `processes`, and the sockets live together in
  `seat/`. Not chosen: a folder for each socket.
- **`seat/` is set-group-id (2750):** a socket bound in it takes the
  `display` group, so neither helper needs `CAP_CHOWN` to bind.
- **`CAP_CHOWN` alone makes the folder (R2):** a folder whose owner, group
  or mode differs from the table's is given owner and group root, then the
  table's mode, then the table's owner and group. Its owner may change its
  mode with no `CAP_FOWNER`, a caller in its group keeps its set-group-id
  bit with no `CAP_FSETID`, and Linux keeps a folder's set-group-id bit
  across `chown`. The helper reaches each entry from its parent, which root
  owns, so it needs no access to `apps/` or `workers/` once `display` owns
  them. The device socket is made with owner root and takes `seat/`'s
  group, and root, as its owner, sets its mode.
- **A claim with both lists empty sweeps (R10):** the core sends one at its
  start (R19), when no worker or app should remain from an older core, and
  later only when it holds none, so any `display-worker` or `app` process
  left then is one no core can reach.
- **A running helper's end of a connection is a stop:** a helper ends a
  connection itself only on the core's fault (R3, display-core R6), and the
  take-back or sweep that follows leaves the core nothing to carry on with.
  It can't always send `stopping` first, since a reply it can't send is one
  such fault.
- **`workers/` is emptied by the core alone, at its start (scene-workers
  R16):** a device helper restarted while workers run must not remove their
  reconnect sockets.
- **`stopping` tells a stop from a crash:** a stopped helper takes back the
  devices (display-core R7) or ends the workers and apps (scene-workers
  R13). The core can't carry on after that, so it exits as display-core R9
  had it, and `seat restarts` keeps its meaning. Only a crash is survived.
- **After a device helper crash, the core keeps its screen descriptor
  (R18):** only the process that opened a DRM file may drop its master
  without `CAP_SYS_ADMIN`, so a new helper couldn't take it back. Reopening
  would blank the screen to the kernel console. The master is freed when
  the core's last copy closes. The processes a compromised core could have
  passed it to are ended at the core's end (scene-workers R13 and R52).
- **`gone` (R11, R20):** Linux gives a process's exit status only to its
  parent. A claimed process's parent is init, so its status is unknown.
- **Leftovers after a process helper crash:** a process the old helper
  started that the core doesn't list in its `claim` stays until the
  connection's next end (scene-workers R13). R12's start order means there
  is no such process unless the core lost track of it. A listed one that
  never ran is reported `gone`, a crash (R20).
- **The process helper stays uid 0:** `CAP_SETUID` can make any uid uid 0,
  so a separate identity would add nothing.
- **gui.md's Task sequence is unchanged:** its rows record what each task
  delivered.
- **Smoke time:** the two new rows and their rests add about a minute. The
  spike measures whether Q4 still holds.
- **Spike risks, per the task:**
  - the device helper opening the DRM and evdev nodes, revoking them and
    dropping master with its reduced powers;
  - the device helper making the runtime folder's owners and modes,
    holding only `CAP_CHOWN` before its drop (R2, R5);
  - init supervising the three processes, with the core reconnecting to
    each helper.
- **Spike checks for the device helper's powers:**
  - `DRM_IOCTL_DROP_MASTER` without `CAP_SYS_ADMIN` on Linux 7.3.3, which
    no run reaches today (display-core Q1);
  - the core keeping master, with the kernel console drawing nothing, after
    the device helper is `SIGKILL`ed (R17);
  - libinput reopening every device through a new helper (R18);
  - the calls musl and libc++ make under R6's list;
  - as uid 0 holding only `CAP_CHOWN`, the order in the `CAP_CHOWN`
    assumption giving every folder of the table its owner, group and mode,
    set-group-id bits included, both when it is new and when it exists with
    another owner, group and mode, and the device socket `root:display`
    0660. If it can't, the user is asked, naming the extra capability and
    why;
  - R35's path rules allowing all the device helper does, hotplug
    included, and Landlock running in the audit's container for R30's
    tests.
- **User decision, the device helper's powers (R1, R5, R6; 2026-11-19):**
  uid 0, every capability dropped after setup, `no_new_privs`, and a
  seccomp allow-list. devtmpfs makes every DRM and evdev node `root:root`
  0600, at boot and on hotplug, so the opener must be their owner. Opening
  a node, getting master, `EVIOCREVOKE` and the opener's
  `DRM_IOCTL_DROP_MASTER` need no capability. Hotplug needs no libudev or
  netlink in the helper. The list closes uid 0's signals to init and the
  process helper, its mode and owner changes, and any process start. The
  path rules close the file access seccomp can't see in `openat2` (the
  next decision), so uid 0 still gives it only R35's paths: every DRM and
  input node, and removing `seat/`'s entries. Not chosen:
  - the same without the allow-list;
  - an identity of its own, `display-devices`, with init re-owning every
    node at boot and on each hotplug from PID 1, racing the core's open;
  - an identity of its own with `CAP_DAC_OVERRIDE`.
- **User decision, the device helper's path rules (R6, R35, R36;
  2026-11-19):** with no capability, uid 0 still passes every owner check
  on root-owned files, folders, nodes and sysctls. Under the seccomp list
  alone, a compromised device helper could write
  `/virtual/processes/sys/kernel/core_pattern`, so that its next kill runs
  a program of its choosing as root, write
  `/virtual/processes/sysrq-trigger`, which signals every process, write
  the main and boot partitions' block nodes, and make, truncate or remove
  files in any root-owned folder. Landlock path rules, applied before the
  list, close all of these. Narrowed after the spike-2 review: no rule
  reads beneath `/virtual/kernel`, since the lookup's `readlinkat` and
  `fstatat` need none, and the rule let it read and map sysfs files such
  as a PCI device's I/O ports and the framebuffer. Not chosen:
  - a private mount namespace holding only the paths it needs;
  - accepting it, with the spec and gui.md saying that a compromise of the
    device helper is a compromise of the machine.
- **User decision, removing files in `seat/` (R35; 2026-11-19):** the
  device helper's rule lets it remove any file in `seat/`, the process
  socket included, since a Landlock rule can't name one file, and it keeps
  display-core R7's removal of its socket at `SIGTERM`. Not chosen: no
  removal right, with the device helper leaving its socket for the next
  start to replace, which changes display-core R7.
- **User decision, the process helper's confinement (R14, R31;
  2026-11-19):** gui.md says plainly that the process helper, holding
  `CAP_SETUID`, is in effect root, kept safe by its size, its fuzzer and
  its narrow interface. Not chosen: a seccomp list of its own and making it
  non-dumpable in this task.
- **User decision, a line for an end by a signal (R22; 2026-11-19):** init
  writes a kernel-log line when the core or either helper ends by a
  signal, so a seccomp kill or a probe of the device helper leaves a trace;
  an exit stays silent. It changes display-core R33. Not chosen: keeping
  init silent on every end; a line for every end, exits included.
- **User decision, the line limits (Q3; 2026-11-19):** 2,000 lines for each
  helper, counted as scene-workers Q4 counts, with shared code in both. It
  supersedes 1,700, chosen on estimates of about 1,550 each, after the
  design's per-file estimate came to about 1,852 for the device helper and
  1,874 for the process helper. The spike's count confirms the limits, and
  the user is asked again if either helper goes over. Not chosen: counting
  only the shared files each helper compiles; 1,900, which leaves too
  little margin.
- **User decision, the device helper non-dumpable (R5; 2026-11-19):** it
  makes itself non-dumpable before its sandbox, as the worker does, so the
  process helper, also uid 0 with a superset of its capabilities, can
  neither `ptrace` it nor take its descriptors with `pidfd_getfd`. Not
  chosen: leaving it dumpable.
- **User decision, the runtime folder (R2, R5; 2026-11-19):** the device
  helper makes the folders as root at each start, holding `CAP_CHOWN` only
  then, and drops every capability before it reads any request. A new
  entry belongs to its creator, so only `CAP_CHOWN` or another filesystem
  uid or gid could give `core/`, `apps/` and `workers/` their owners and
  groups. Not chosen:
  - init making the folders once a boot;
  - each owner making its own entries, which needs a 0666 app socket and a
    `workers/` that anyone can write.
- **User decision, the device helper's sandboxed test (Q1; 2026-11-19):**
  it runs without AddressSanitizer and UndefinedBehaviorSanitizer, as the
  worker's `sandboxed` test does, since their runtimes make calls R6's list
  forbids. The device helper's code it runs is under both in its other
  tests. Not chosen: keeping the bar for it.
- **User decision, init's sweep before a helper restart (R24;
  2026-11-19):** scene-workers R53's sweep is dropped for helper restarts,
  since it would end the core and the windows. It still runs before `tty1`
  is released. A new process helper claims what the core lists (R10), and
  the next connection end sweeps the rest (scene-workers R13). Not chosen:
  keeping it for the process helper only, whose crash would then end the
  core and every window.
- **User decision, a device folder made after the start (R35;
  2026-11-19):** when an open beneath a `dri/` or `input/` that was missing
  at the device helper's start, or removed and made again since, fails
  with `EACCES`, the device helper prints its line and exits 1, so its
  restart's rules name the folder now there. Not chosen: refusing that
  folder's nodes until the device helper's next start, which may never
  come and would leave the machine without input after every input device
  was unplugged.
- **User decision, a booted check of the path rules (R37; 2026-11-19):**
  `sandbox-check` keeps a seventh case, so the refusals are shown on
  Solibre's own kernel and not only on the audit container's, writing no
  file so process-identities R18 holds. Not chosen: dropping the case and
  relying on R30's sandboxed test alone.

- **Unattended decision, duplication markers (2026-11-21):** the two
  helpers' `main.cc` (their include lists and their `kIds`, `Report` and
  `Fail`) and `sys/service.cc` (the `Receive` that carries a decoded message)
  are alike, and the device helper's `sys/allow_list.h` and `sys/sandbox.cc`
  repeat the display worker's scaffolding. Each carries a
  `jscpd:ignore-start` and `jscpd:ignore-end` pair around only the cloned
  lines, with the reason beside it, as the two bats files do, so the
  duplication check (`jscpd`, which fails on any clone) still reads the rest
  of those files. `.jscpd.json` keeps master's `ignore` list. Not chosen:
  sharing them in `helper-common/`, which `check-lines` counts in both
  helpers' budgets (1,999 and 1,997 of 2,000, so a share of a line or two
  each is over Q3); sharing the sandbox setup in `shared/`, where the sandbox
  header may not be included beyond each binary's own sandbox files; and
  whole-file entries in `.jscpd.json`, which process-identities' design
  rejects as loosening a gate for new code. The tests share their set-up in
  headers under `src/services/org.solibre.display/tests/` and add no marker.

## Open questions

None.

## Change log

| Date | Ids | Change | Why |
| --- | --- | --- | --- |
| 2026-11-19 | R5, R31 | The device helper makes itself non-dumpable before its sandbox, and gui.md names its confinement | design-1 architecture-reviewer 1: the design added it, and with empty sets it is otherwise open to the process helper's `ptrace` and `pidfd_getfd` |
| 2026-11-19 | R18 | Keys and buttons held when input is reopened are released | design-1 architecture-reviewer 6: reopening removes every device, which releases them |
| 2026-11-19 | Scope, Q3 | `helper-common/` is in scope and counted in each helper | design-1 architecture-reviewer 5: the shared helper code lives there, not in `shared/` |
| 2026-11-19 | Q3, Assumptions | Each helper's limit is 2,000 lines, in place of 1,700; the line-limit decision entry records why | design-1 architecture-reviewer 3: the per-file estimate is about 1,852 and 1,874; the user's decision |
| 2026-11-19 | R5, Assumptions | A User decision entry records the device helper being non-dumpable | design-1 architecture-reviewer 1: the user confirmed it |
| 2026-11-19 | R29 | Editing `helper-common/` recompiles only what uses it | spec-4 spec-reviewer 1: the shared helper code moved there |
| 2026-11-19 | R18 | The releases on reopen are handled as any user release, display-core R22's click included | spec-4 spec-reviewer 2: "as when a device is removed" pointed to unspecified behaviour |
| 2026-11-19 | Smoke test | `scene-light` is compared in the bottom-right corner and the click references in the frame of `Two` alone | spike: the windows cover the scene, and a whole-screen compare with a region needs the rest of the screen to match |
| 2026-11-19 | Summary, Scope, R6, R35, R36, R30, R31, Sandbox path rules, Requirement map, Assumptions | The device helper enters Landlock path rules before its seccomp list, through a new `sandbox_restrict_paths`, with Landlock in the kernel config; the powers decision says what uid 0 still allows, and a decision entry records the rules | spike-1 security-reviewer 1: uid 0 with no capability can still write `core_pattern`, `sysrq-trigger`, block nodes and root-owned folders; the user's decision |
| 2026-11-19 | Definitions, R18, R19, R30 | The core reads every message that arrived before it judges an end, and resends only requests whose reply hadn't arrived | spike-1 bug-reviewer 1: a reset reported before queued replies made the core resend answered `start-worker`s and miss `stopping` |
| 2026-11-19 | R9, R30 | The sweep at a connection's end runs only once its `claim` arrived | spike-1 bug-reviewer 2: a try the core gave up on after the accept ended every worker and app |
| 2026-11-19 | R15, R16, R30 | A try's `hello` must arrive within 100 ms and an `open` or `close` reply within 250 ms; the start allows 10 seconds, including the first claim's reply, and an end before that reply is a try not made | spike-1 bug-reviewer 3, performance-reviewer 2, 3, 4 and 7, spec-reviewer 13: unbounded waits froze the core, and the start's budget equalled the process helper's wait for `seat/` |
| 2026-11-19 | R19 | A claim reply other than `ok` is a protocol error | spike-1 spec-reviewer 13, bug-reviewer 4 |
| 2026-11-19 | R12, R20, Assumptions | A helper lets a started process run only after its `ok`; `gone` for a worker that never held a window is a crash | spike-1 spec-reviewer 15, bug-reviewer 6: a worker stopped at its gate by a helper crash closed its app |
| 2026-11-19 | Scope, R31 | gui.md says the process helper can in effect do anything root can; its path rules or seccomp list are out of scope | spike-1 security-reviewer 3 |
| 2026-11-19 | Smoke test | `display identities` checks the process helper's `Seccomp` 0 and the entries the helpers make; the process row compares `scene-light` and `Two`'s frame alone; the click references' hover is stated | spike-1 spec-reviewer 5, 11, 12 and 14 |
| 2026-11-19 | Summary | The device helper holds `CAP_CHOWN` until its socket is bound | spike-1 spec-reviewer 18 |
| 2026-11-19 | R22, R30, Messages, Requirement map, Assumptions | Init writes `init: the … ended by signal <n>` to the kernel log when the core or either helper ends by a signal, in place of display-core R33's silence for those ends | spike-1 security-reviewer 2; the user's decision |
| 2026-11-19 | Assumptions | User decision entries record the removal right in `seat/` and the process helper's confinement | the user's answers to the designer's spike-1 points 1 and 4 |
| 2026-11-19 | R35, R30, Assumptions | No path rule reads beneath `/virtual/kernel`; such a read fails with `EACCES`, the sandboxed test shows it, and the powers and path-rules decisions say so | spike-2 security-reviewer 1: the lookup never used the right, which reached sysfs's device ports and framebuffer |
| 2026-11-19 | R35, R30, Messages | An `EACCES` open beneath a `dri/` or `input/` that had no rule or was removed since the start makes the device helper print `<path> was made after its start` and exit 1, so its restart's rules name the new folder | spike-2 bug-reviewer 3: devtmpfs removes an emptied folder and makes a new one, which no rule names, so hotplug failed until a restart |
| 2026-11-19 | Smoke test | Each kill row also needs init's `ended by signal 9` line for its helper | spike-2 spec-reviewer 2 |
| 2026-11-19 | Messages | Init's signal line's Then is "as R22 says" | spike-2 spec-reviewer 6: a third quick end or a display failure restarts nothing |
| 2026-11-19 | Assumptions | A User decision entry records the exit when a device folder is made after the start | spike-2 bug-reviewer 3; the user's decision |
| 2026-11-19 | R37, Scope, R32, Requirement map, Smoke test, Assumptions | `sandbox-check` gains a seventh case, writing no file, that shows R35's refusals and an allowed open on Solibre's kernel; process-identities' cases and both `sandbox` rows map to it; a User decision entry records it | spike-2 spec-reviewer 1: the spike's case was in no spec and created a file; the user's decision |
| 2026-11-19 | Q1 | The 80% gcovr branch floor also covers the sandbox's path rules (R36); R37's case, booted only, is left out as `sandbox-check`'s six are | spec-5 spec-reviewer 1: the new C was under no floor |
| 2026-11-19 | R15 | The last try's error is named: the connect's own, `ECONNRESET` for an end before the `hello` or the first claim's reply, `ETIMEDOUT` for a late one | spec-5 spec-reviewer 2 |
| 2026-11-19 | R22 | Init's signal line is written at the kernel log's default level, which console-shell R42 keeps off the consoles | spec-5 spec-reviewer 3 |
| 2026-11-19 | R5 | The device helper's opens include `/virtual/devices/dri` and `/virtual/devices/input`, for its path rules | spec-5 spec-reviewer 4 |
| 2026-11-19 | Change log | Three rows of spike-1's changes name R30, which they also changed | spec-5 spec-reviewer 5 |
| 2026-11-19 | R32 | console-shell R41 gains a `Now:` line for R22, whose signal line stays off the consoles | spec-6 spec-reviewer 1: R41 says init's messages reach every console |
| 2026-11-21 | R31 | gui.md's device helper bullet names the Landlock rules: read, write and device `ioctl`s on the nodes beneath `/virtual/devices/dri` and `/virtual/devices/input`, removing a file in `seat/`, and `EACCES` for the rest; `readme.bats` checks the paths | rebuild-1 spec-reviewer 1, project-docs-reviewer 5, security-reviewer 1 |
| 2026-11-21 | R18 | Unattended decision: the release of the keys and buttons held when input is reopened, and the use of a device added while no device helper ran, are not shown by a test of the rebuild; they are libinput's own behaviour on the removal and the opening of devices, which the rebuild's tests of `Input::Reopen` cannot reach (the libinput edge is outside the floor). The options not chosen: the smoke test's `device helper killed` row holding a key and a button through the kill and plugging a keyboard in between the kill and the new helper, each checked by its effect; its cost is a QMP-driven timing the guest's shell cannot make reliable without a rebuild of the row | rebuild-1 spec-reviewer 3 |
| 2026-11-21 | R32, Requirement map | display-core's Helper requests tables and Edition layout and scene-workers' Limits table and Definitions line gain the `Now:` lines the map names; the map gains a row for display-core's Edition layout | rebuild-1 project-docs-reviewer 1 to 4 |
| 2026-11-21 | R15, R16, Interfaces | A `stopping` read where the start's first claim reply is awaited is an end before the reply, a try not made and tried again; any message after `stopping` is a protocol error, and so is `ended` with how `gone` and a value other than 0 | rebuild-1 bug-reviewer 2 and 3, spec-reviewer 6 |
| 2026-11-21 | Interfaces (Sandbox path rules) | The four `SANDBOX_PATH_*` constants are spelled `0x1U` to `0x8U`, as `sandbox.h` has them; value and type are unchanged | rebuild-2 spec-reviewer 2 |
| 2026-11-21 | Assumptions | An Unattended decision entry records the `jscpd:ignore-start` markers in the helpers' `main.cc` and `sys/service.cc` and the device helper's `sys/allow_list.h` and `sys/sandbox.cc`, and the options not chosen | rebuild-3 project-docs-reviewer 1, cleanliness-reviewer 1 to 5 |
| 2026-11-21 | Assumptions | The Unattended decision entry says the tests add no marker, as test_display_model.cc and test_process_ops.cc keep master's | rebuild-4 spec-reviewer 1 |
| 2026-11-26 | R34 | R34 gains a `Now: toolkit-demo R71` line: the second boot also runs the demo's rows | toolkit-demo R68 (build batch 7, entry 7.3) |
| 2026-11-26 | R9, R12, R14, R19, R26, Interfaces and messages | These gain `Now: toolkit-demo` lines: `start-app` also starts the demo, which the helper opens and starts as it does a test client, and `processes` is version 2. | toolkit-demo R68 (build batch 7, entry 7.8). |
| 2026-11-28 | R24 | A `Now: desktop R11` line: scene-workers R53 also ends the processes of `desktop`. | desktop R67 (rebuild-2 entry 10). |
| 2026-11-28 | R9, Interfaces and messages | `Now: desktop R10 to R12` lines: `start-test-client`, `start-bundle` and `start-desktop`, and `processes` version 3 with a `max-size` of 1024. | desktop R67 (rebuild-3 entry 18). |
| 2026-11-28 | R10, R11, R12, R14, R19 | `Now: desktop R11` lines: `claim` lists the desktop, and the apps of the core's finding; `workers` takes 17. | desktop R67 (rebuild-3 entry 19). |
| 2026-11-28 | Runtime folder | A `core/apps` row (`Now: desktop R21`). | desktop R67 (rebuild-3 entry 20). |
| 2026-11-28 | R11, R14 | `Now: desktop R11` and `Now: desktop R10, R11` lines: the desktop's and found apps' processes are claimed too; the helper opens the desktop's program and `start-bundle`'s entry. | desktop R67 (rebuild-3 entry 21). |
| 2026-12-05 | fuzz quality requirement | With `FUZZ_TIME` set, the audit runs each harness for that many seconds, not 60; unset, 60. | two-instances R43 (R48). |
| 2026-12-06 | Q2 | Each fuzz harness explored runs at least 60 seconds from its seed corpus and its fuzz corpus, and an unchanged harness replays them instead; `FUZZ_ALL=1` explores every harness | fuzz-memory R1 to R6, R20. |
| 2026-12-13 | R28, R29 | Each gains `Now: mutation-scope R36.` (every bats test, and the checks that ran them, were removed) | mutation-scope R40 |
| 2026-12-13 | Smoke test | The introduction gains `Now: smoke-speed R2.` | smoke-speed smoke-speed R15. |
| 2026-12-13 | Scope, R6, R36, Q3, Constraints, Assumptions | Paths moved by source-layout. | source-layout R14. |
| 2026-12-21 | R36, Sandbox path rules | R36 and the path rules gain `Now: pinned-folders R51` lines: `SANDBOX_PATH_CONNECT`, 0x10, Landlock's `RESOLVE_UNIX`. | pinned-folders R51 and R47. |
