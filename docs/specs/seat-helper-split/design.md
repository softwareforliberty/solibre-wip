# Design: seat-helper-split

## Kind of software

The kinds and conventions of `docs/specs/display-core/design.md` and
`docs/specs/scene-workers/design.md` (stamps, digests, flags files,
`<bundle>-<layer>` test kinds, `check-lines.sh` rules, Mull, fuzz, the edge
lint), which this design extends:

- **OS components** (the OS components guide): the two helpers are the
  privileged halves of the display's privilege split, each a pure core with
  thin edges and one single-threaded `poll` loop. The core gains a second
  helper connection that outlives its helper. Init's display supervision
  grows from two processes to three, in its C core, steps and sys edges.
- **Build tooling, test tooling and gates:** the two programs, their test
  kinds, imports checks, size gate, fuzz harnesses and smoke rows.

Each part marked **(S*n*)** is one the design can't vouch for without
building it; [Testing](#testing) lists what the spike must show for each.

## Approach

`<D>/seat-helper/` splits along the powers of R1 to R14:

- `<D>/device-helper/` takes the device side as it is (`policy`,
  `connection`, `lookup`, `device_ops`, `runtime_folder`), speaks `devices`,
  and adds a seccomp allow-list through the sandbox archive the worker
  links.
- `<D>/process-helper/` takes the process side as it is (`processes`,
  `process_ops`, `dir_names`), speaks `processes`, and adds `claim`.
- `<D>/helper-common/` holds what both run the same way: the `poll` loop
  with one connection from `display`'s uid, binding the socket, signals,
  capabilities, files and the lines' format. It is compiled into each
  helper.

The core's `SeatClient` splits into a `DeviceClient` and a `ProcessClient`,
each over a `HelperConnection` that owns the socket, a pidfd of the helper
process, the reconnect schedule and its timer. Init's display supervisor
gains a third process. The sandbox archive gains Landlock path rules,
which the device helper enters before its seccomp list.

Decisions, each with what wasn't chosen:

- **A stop is told from a crash by a pidfd of the helper,** read at connect
  with `getsockopt(SO_PEERPIDFD)` (the pid that called `listen`, so the
  helper itself) **(S4)**. At a connection's end without `stopping`, the
  end is undecided: the loop watches that pidfd, and the link's timer runs
  1 second. The pidfd turning readable means the process has ended (a
  zombie included), a crash; the timer firing first means a stop. The loop
  presents and reads input meanwhile **(S11)**. Not chosen: a pid from
  `SO_PEERCRED` (it can be reused); a blocking `poll` of the pidfd, which
  freezes frames and input for the whole second when a helper closes and
  runs on, and for each link in turn. If the
  spike finds `SO_PEERPIDFD` missing from the toolchain's headers, the
  number comes from the kernel's UAPI header; if it fails at run time,
  `pidfd_open` of `SO_PEERCRED`'s pid right after `connect`, checked against
  the `hello` that follows, is the fallback.
- **The core drains a connection before it judges its end** (the spec's
  Arrived). Every path that finds the end, a read or a failed send,
  receives with `MSG_DONTWAIT` until end-of-file or `EAGAIN`, taking
  `ECONNRESET` as the end and reading on, since a `SOCK_SEQPACKET` socket
  reports a reset before the packets still queued **(S11)**. It handles
  every `reply`, `ended`, `opened` and `stopping` it reads, so
  `ProcessQueue::Lost()` holds only requests with no reply, and a
  `stopping` queued behind a reset still makes a stop. Not chosen: judging
  at the first failed read, which loses them.
- **The core's loop waits only with a bound.** A try's `hello` waits 100 ms
  (R15), and a device `open` or `close` reply 250 ms (R16), since
  libinput's callbacks need their answer at once. Each is a `poll` of the
  socket for the time left. The claim's reply after a reconnect, every
  other process reply and the end's judgement are events of the loop. Only
  the start, before the loop runs, waits longer, within R15's 10 seconds,
  since the claim's sweep can take 5. Not chosen: `SO_RCVTIMEO`, which
  would also bound the loop's own reads.
- **The process helper sweeps at a connection's end only once its `claim`
  arrived** (R9), so a try the core ends after the accept ends nothing.
  A quiet sweep takes one round: it returns as soon as a count finds no
  process.
- **Only an explicit take-back revokes.** `DeviceTable`'s destructor closes
  its descriptors without `EVIOCREVOKE` or `DROP_MASTER`, and the loop's
  fatal paths return without the session's end actions, so a fatal exit or
  a seccomp kill takes nothing back (R4). `TakeBackAll` runs only when a
  connection ends while the helper runs, and after `SIGTERM`. The process
  helper's fatal paths likewise skip the sweep (R13). Not chosen: a flag on
  the destructor, which a later edit could set wrong.
- **Shared helper code lives in `<D>/helper-common/`, counted in both
  helpers (Q3).** `shared/` stays the pure facts the core uses too. Not
  chosen: system code in `shared/`, which breaks its pure-layer rule; a
  copy in each helper, which drifts.
- **`seat/` is set-group-id and both sockets are bound under `umask(0117)`**
  (the assumption in the spec), so neither bind needs a capability. The
  process helper never holds `CAP_CHOWN`.
- **The device helper's folder order** is the spec's `CAP_CHOWN`
  assumption. Each entry is reached by name from its parent's `O_PATH`
  descriptor, read with `fstatat(AT_SYMLINK_NOFOLLOW)`, and changed with
  `fchownat(AT_SYMLINK_NOFOLLOW)` and `fchmodat` with no flag, which follows
  a link. That is safe because only root can write `.` and `seat/`, the
  parents. musl's `fchmodat` with `AT_SYMLINK_NOFOLLOW` falls back to
  `/proc`, which Solibre doesn't have **(S3)**. Not chosen: opening each
  folder to `fchmod` it, which needs read access to `apps/` and `workers/`
  once `display` owns them.
- **The device helper sets `PR_SET_DUMPABLE` 0** before its sandbox (R5),
  in its `EnterSandbox`, as the worker does. Without it the process helper,
  being uid 0 with a superset of its capabilities, could `ptrace` it or take
  its descriptors with `pidfd_getfd` **(S6)**.
- **The core reopens input with `libinput_suspend` then `libinput_resume`**
  (R18). Suspending calls `close_restricted` for every device, which closes
  the old helper's descriptors. Resuming enumerates through our libudev and
  calls `open_restricted` through the new helper, so a device added in the
  gap is found **(S4)**. Not chosen: tracking libinput's devices in the
  core.
- **The process helper opens a started process's gate after its `ok` is
  sent (R12).** `Start` forks and keeps the gate's write end. The loop
  sends the reply, then calls `Delivered`, which writes the byte, or closes
  the gate unwritten if the reply wasn't sent. Not chosen: opening the gate
  before the reply, which R12 forbids.
- **A claimed process's end is seen on its pidfd,** opened by `Claim`, which
  the loop watches beside the `SIGCHLD` signalfd. Init reaps it, so its end
  is `gone` with 0 (R11). Not chosen: polling `/virtual/processes`.
- **The core's process requests go through one pure queue** that holds each
  request, with its descriptors, until its reply. That makes R19's resend
  possible: a `start-worker` with no reply is sent again with the same app
  copy and channel end. Not chosen: closing the descriptors once sent, as
  today, after which nothing could be resent.
- **The device helper's path rules** (R35, R36) are a Landlock ruleset
  that a new call of the sandbox archive builds, entered before the
  seccomp list. `main.cc` has `O_PATH` descriptors of
  `/virtual/devices/dri`, `/virtual/devices/input` and `seat/` opened
  before the sandbox, and `EnterSandbox` passes them. The
  archive maps its four rights to Landlock's: read to `READ_FILE`, and
  `READ_DIR` on a folder; write to `WRITE_FILE`; device to `IOCTL_DEV`;
  remove to `REMOVE_FILE`. It handles every filesystem right the running
  kernel accepts: the set its table gives for the kernel's ABI, widened
  one bit at a time while `landlock_create_ruleset` accepts the wider
  contiguous mask (each probe's descriptor closed), so a right newer than
  the table is handled, and so denied. It defines each right's
  value where the build's headers lack it, as `sys/sandbox.c` does for
  `SECCOMP_FILTER_FLAG_TSYNC_ESRCH` **(S10)**. The lookup's walk through
  `/virtual/kernel` needs no rule: Landlock checks neither `O_PATH` opens,
  `readlinkat` nor `fstatat`. Not chosen: paths in the archive's
  interface, which would make it resolve them; a rule reading beneath
  `/virtual/kernel`, which the lookup never uses and which reaches sysfs's
  device ports and framebuffer; failing above the highest ABI the table
  was checked against, which ends the display at a kernel bump.
- **A rule folder made after the start ends the device helper** (R35). A
  Landlock rule is bound to the folder's inode, and devtmpfs removes an
  emptied `dri/` or `input/` and makes a new one for the next node. On an
  `open` that fails with `EACCES`, `DeviceTable` asks `FolderMadeLater`
  whether the node's folder had no descriptor at the start or its kept
  descriptor's `fstat` gives `st_nlink` 0; if so the port's open gives
  that folder, `DeviceSession` makes a fatal `Step` with R35's line, and
  the restart's rules name the folder now there.
  Not chosen: R35 refusing such nodes until a restart that may never
  come, leaving the machine with no input.
- **The device helper's allow-list** (R6), for x86-64, with the aarch64
  names chosen by `#ifdef` as the worker's list does: `read`, `write`,
  `writev`, `close`, `poll` or `ppoll`, `listen`, `accept4`, `getsockopt`,
  `recvmsg`, `sendmsg`, `shutdown`, `openat`, `openat2`, `newfstatat`,
  `fstat`, `readlinkat`, `unlinkat`, `unlink` (x86-64, which musl uses),
  `ioctl`, `brk`, `mmap`, `munmap`,
  `mremap`, `madvise`, `exit`, `exit_group` and `rt_sigreturn`. One
  argument rule allows `ioctl` only with `EVIOCREVOKE` and
  `DRM_IOCTL_DROP_MASTER` as its second argument. `kForbidden` holds R6's
  classes (`kill`, `tkill`, `tgkill`, `pidfd_send_signal`,
  `rt_sigqueueinfo`, `rt_tgsigqueueinfo`; `chown`, `fchown`, `lchown`,
  `fchownat`, `chmod`, `fchmod`, `fchmodat`, `fchmodat2`; `fork`, `vfork`,
  `clone`, `clone3`; `execve`, `execveat`), plus `ptrace`,
  `process_vm_readv`, `process_vm_writev` and `pidfd_getfd`. The final list
  is the calls the spike sees musl and libc++ make **(S5)**.

## Components

`<D>` is `src/services/org.solibre.display`; `<DH>`, `<PH>`, `<HC>`, `<C>` and `<W>`
are its `device-helper/`, `process-helper/`, `helper-common/`,
`display-core/` and `display-worker/`. Each helper compiles with `-I` of
its own folder, `<D>` and `build/obj/protogen`, and `<HC>`'s own test
kinds with `-I<D>` alone; no build has `-I<HC>`. A helper's file names its
own layers as `"core/…"` and `"sys/…"`, and the rest as
`"helper-common/core/…"`, `"helper-common/sys/…"`, `"shared/…"` and
`"protocol/<interface>.h"`. `<HC>`'s files name each other only as
`"helper-common/core/…"` and `"helper-common/sys/…"`, through `-I<D>`.

### Schemas: `<D>/protocol/`

- **Job:** R26. `devices.kdl` and `processes.kdl` replace `seat.kdl`. They
  give the spec's tables as `message` nodes, numbered in table order, with
  `hello` added by the generator. `processes` declares struct `process` and
  adds `gone` to `ended-how`.

### Shared facts: `<D>/shared/`

- **Job:** the [Runtime folder](spec.md#runtime-folder) table as data.
- **Interface:** `runtime_layout` replaces `kSocketPath` with
  `kDeviceSocketPath` and `kProcessSocketPath`, drops `LayoutEntry::emptied`,
  and makes `RuntimeLayout(ids)` the device helper's rows. `SeatFolderEntry
  (ids)` gives `seat/`'s row, which `RuntimeLayout` uses and the process
  helper waits for.
  `devices`, `interface.h`, `unique_fd.h`, `transport` and `sealed` are
  unchanged.

### Helper common: `<HC>/`

- **Job:** what both helpers run the same way; counted in both (Q3).
- **Depends on:** `core/` on `shared/` and the standard library; `sys/` on
  them, `shared/transport.h`, libc and the kernel's UAPI headers. No
  protocol header.
- **Interface:**
  - `core/lines`: `HelperLines{program}`, the one place a helper's prefix
    is set. `Prefixed(text)` gives `<program>: <text>`, and `Failure(what,
    reason)`, `IsAFolder(path)` and `CannotCreate(path, reason)` give the
    lines both helpers print through it. Each helper's `core/messages`
    defines its one `kLines` value and builds its own lines with
    `kLines.Prefixed`; its `main.cc` passes the same value to `<HC>`.
  - `core/step.h`: `Step<Message>`, what one request gives over a
    generated interface: the messages to send, with their borrowed
    descriptors, whether to end, whether it is `fatal`, and the lines.
    `DeviceSession` and `ProcessSession` return it, `Begin` and `Stopping`
    included.
  - `sys/carry.h`: `CarryStep<Codec>(Step) -> Reaction`, which encodes each
    message with the interface's generated encoder and copies `end`,
    `fatal` and the lines; both services' `Carry` are it. Both are templates, so `<HC>` names no protocol header.
  - `sys/serve`: the `Service` port, one helper's side of a connection.
    Every call returns a `Reaction {std::vector<Outgoing> send; bool end;
    bool fatal; std::vector<std::string> lines;}`, whose descriptors are
    borrowed until the send.
    - `Hello()`, called on accept.
    - `Receive(Incoming &&)`, which decodes the packet and handles it. The
      transport's `Receive` takes `int flags = 0`, so the core's reads pass
      `MSG_DONTWAIT`.
    - `Delivered(bool sent)`, after the loop sends a reaction (default:
      nothing).
    - `Watched()` and `OnWatched(fd)`, for extra descriptors (default:
      none).
    - `Stopping()`, the `stopping` message.
    - `Ended() -> lines`: the connection is over, or `SIGTERM` came with no
      connection.

    `Serve(listener, term_fd, display_uid, Service &, log) ->
    std::expected<void, ServeEnd>` is display-core R3 and R6's loop, with
    one connection from `display`'s uid. On `SIGTERM` it sends
    `Stopping()`, shuts the connection down, calls `Ended()` and returns.
    On the peer's end, a rejected packet or a failed send, it calls
    `Ended()` and accepts again. A `ServeEnd` is `{kFailed, error}` for a
    fatal `poll` or `accept`, its line not yet printed, or `{kFatal}` for a
    `Reaction` with `fatal` set, whose lines it has printed; neither calls
    `Ended()` (R4, R13, R35).
  - `sys/socket`: `BindHelperSocket(path) -> std::expected<UniqueFd,
    SocketError>`. It removes whatever is at `path` unless it is a folder
    (`kIsAFolder`), then binds a non-blocking socket under `umask(0117)`
    through `BindAt`. `Listen(fd)` starts it listening.
  - `sys/signals`: `WatchStop()`, a `signalfd` for `SIGTERM`, blocked
    first; `TakeStop(fd)`. The process helper's `SIGCHLD` is its own.
  - `sys/capabilities`: `enum class Power { kChown, kSetUid, kSetGid }`.
    `KeepOnly(std::span<const Power>)` empties the bounding, inheritable and
    ambient sets and sets the permitted and effective sets to those powers
    (an empty span empties all five), mapping each to its kernel constant
    in the `.cc`; `SetNoNewPrivs()`. So no `main.cc` names a system
    constant.
  - `sys/files` and `sys/path_join`, moved unchanged less `OpenProgram`,
    which goes to `<PH>`.

### Device helper: `<DH>/`

- **Job:** R1 to R6.
- **Depends on:** `core/` on `<HC>/core/`, `shared/` and
  `protocol/devices.h`; `sys/` on those, `<HC>/sys/`, libc, the kernel's
  UAPI headers and `<sandbox.h>` (in `sys/sandbox.cc` and
  `sys/allow_list.h` alone); `main.cc` on `<solibre/paths.h>` and
  `<solibre/identities.h>`.
- **Interface:**
  - `core/policy`: moved unchanged, over `protocol::devices`.
  - `core/connection`: moved, over `protocol::devices`, with one change:
    the `DeviceOps` port's `Open` fails with an `OpenRefused {int error;
    std::optional<std::string> made_later;}`, `made_later` being the
    folder R35's restart is for, and `Handled` carries it.
  - `core/device_session`: `DeviceSession`, one connection's protocol: the
    `hello` exchange (scene-workers R5), `open` and `close` through
    `Connection`, `Stopping()`, and `Finish()`, which is `TakeBackAll` with a
    line for each failure. A `Handled` with `made_later` gives a `fatal`
    `Step` with `MadeAfterStartMessage` and no reply (R35).
  - `core/messages`: `kLines` (`device-helper`), `NotAFolderMessage`,
    `CannotTakeBackMessage` and `MadeAfterStartMessage(path)`
    (`<path> was made after its start`).
  - `sys/lookup`: moved unchanged.
  - `sys/device_ops`: `DeviceTable` as before, except that its destructor
    only closes, and it borrows the `SandboxFolders`: an open refused with
    `EACCES` sets `made_later` from `FolderMadeLater` (R35).
  - `sys/runtime_folder`: `MakeRuntimeFolder(machine_fd, path, layout)`. It
    gives R2's order through each parent's `O_PATH` descriptor, as
    [Approach](#approach) says: `mkdirat` when missing; nothing when the
    owner, group and mode (setgid bit included) already match; otherwise
    `fchownat` to root, `fchmodat` to the table's mode, then `fchownat` to
    the table's owner and group **(S3)**. `EmptyFolder` goes. The device
    socket's path is cleared by `BindHelperSocket`, not here.
  - `sys/service`: `DeviceService`, the `Service` over `DeviceSession` and
    the generated codec, its `Carry` being `CarryStep`. It holds no rule.
  - `sys/sandbox_folders`, plain folder facts with no sandbox:
    - `OpenSandboxFolders(root_fd, machine_fd, devices_folder) ->
      std::expected<SandboxFolders, int>`, the `O_PATH` descriptors of
      `dri/`, `input/` and `seat/` beneath `devices_folder`, the devices
      folder's path, which `main.cc` passes; a missing `dri/` or `input/` left out,
      kept open for the helper's life;
    - `FolderMadeLater(const SandboxFolders &, node path) ->
      std::optional<std::string>`: the full path of the `dri/` or `input/`
      the node is beneath, when that folder has no descriptor or its
      `fstat` gives `st_nlink` 0 (R35).
    - `OpenFolderAt(base_fd, relative) -> std::expected<UniqueFd, int>`,
      the one `O_PATH` folder open that `OpenSandboxFolders` and
      `runtime_folder`'s `Maker` both use, so the runtime folder unit (R2)
      includes this unit's header for it and for nothing else.
  - `sys/allow_list.h`: `kAllowList`, `kArgRules` and `kForbidden`, as
    [Approach](#approach) gives them. `sys/sandbox`:
    `EnterSandbox(const SandboxFolders &)`, which is
    `prctl(PR_SET_DUMPABLE, 0)`, `sandbox_restrict_paths` with R35's
    rights, then `sandbox_enter_args` (R5, R6, R35).
  - `main.cc`: in R2, R5 and R6's order: `WatchStop()`,
    `KeepOnly({Power::kChown})`, `MakeRuntimeFolder`, `BindHelperSocket`,
    `SetNoNewPrivs`, `KeepOnly({})`, opening `/`, the devices folder and
    the sandbox folders, `EnterSandbox`, `Listen`, `Serve`. After a
    `SIGTERM`, `RemoveFile` of the socket and exit 0. `Serve`'s `kFatal`
    exits 1, its line already printed (R35). Any other failure, `kFailed`
    included, prints its line and exits 1.

### Process helper: `<PH>/`

- **Job:** R7 to R14.
- **Depends on:** as the device helper, with `protocol/processes.h`, no
  `<sandbox.h>` and no `ioctl`.
- **Interface:**
  - `core/processes`: `ProcessOps` gains:
    - `Claim(pid, Program) -> bool`: alive with the identity's real uid,
      and now held;
    - `Release(pid)` and `Abandon(pid)`, which write or close the gate of a
      process `Start` left waiting;
    - `Gone() -> std::vector<pid>`: claimed processes whose pidfd says they
      ended, which are then dropped.

    `Processes::Handle(const Claim &)` gives the reply, the `gone` pids and
    the lines of the sweep it ran itself (R10), in place of a flag the
    session acts on; a pid listed twice makes the claim `invalid`, the first
    of it is claimed, and the connection ends and sweeps all the same. `Handle(StartWorker)` and
    `Handle(StartApp)` also give the pid whose gate waits. Claimed pids
    count in R9's limit of 16. `Sweep(ProcessOps &) -> lines` is
    scene-workers R13's sweep, which `Finish()` and the service's
    no-connection `SIGTERM` both call.
  - `core/process_session`: `ProcessSession`. It checks `hello`, then
    `claim` first and only once (R10), and dispatches to `Processes`. It
    makes the `ended` messages from `SIGCHLD` reaps and from `Gone()` (R11),
    gives `Stopping()`, and makes `Finish()` the sweep, once its claim has
    arrived or after `Stopping()` (R9, R13). It notes the pids to `Release`
    or `Abandon` when `Delivered` is called.
  - `core/messages`: `kLines` (`process-helper`), `NotReadyMessage` and
    `ProcessesRemainMessage`.
  - `sys/process_ops`: `ProcessTable` as before, plus claims, each a pidfd
    from `pidfd_open` with `/virtual/processes/<pid>/status` read after it
    and the pidfd checked still alive, as the sweep does **(S9)**. `Start`
    no longer opens the gate. `Signal` serves claimed processes through
    their pidfds as it serves children. `PidFds()` lists the claimed pidfds
    for the loop.
  - `sys/seat_wait`: `WaitForSeat(machine_fd, SeatFolderEntry(ids)) ->
    std::expected<void, int>`, R8's check every 100 ms for 5 seconds with
    `fstatat(AT_SYMLINK_NOFOLLOW)`.
  - `sys/service`: `ProcessService`, the `Service` over `ProcessSession`.
    It blocks `SIGCHLD` and makes its own signalfd for it. `Watched()` is
    that signalfd and the claimed pidfds. `Ended()` with no connection
    calls `Sweep`.
  - `sys/dir_names`, and `sys/programs` (`OpenProgram`, moved).
  - `main.cc`: in R14 and R8's order: `WatchStop()`,
    `KeepOnly({Power::kSetUid, Power::kSetGid})`, `WaitForSeat`, opening the two
    programs, `BindHelperSocket`, `SetNoNewPrivs`, `Listen`, `Serve`. After
    a `SIGTERM` (the sweep ran in `Ended()`), `RemoveFile` of the socket
    and exit 0. It branches on `ServeEnd`'s kind as the device helper's
    does.

### Display core: `<C>/core/` (pure)

- **Job:** R15 to R17's rules, R19 and R20.
- **Interface:**
  - `helper_state.h`: `HelperEnd JudgeEnd(bool stopping, bool
    process_ended)`, the spec's stop and crash rule.
    `HelperState`, with:
    - `Start(started_at)`, which opens R15's 10 seconds from the core's
      start, the same time for both links;
    - `Survive()`, after which a crash is survived: the process link calls
      it at once, the device link once the screen is held (R16);
    - `Ended(bool stopping, now) -> kStop | kUndecided`, always a stop
      before `Survive()` or with `stopping`; an undecided end's second
      runs from `now`;
    - `Judged(bool process_ended, now) -> kStop | kCrash`, through
      `JudgeEnd`, when the pidfd turns readable or the second runs out; a
      crash opens R17's 5 seconds;
    - `NextTry() -> std::optional<ms>`;
    - `TryFailed(now, errno) -> std::optional<errno>`, which gives the
      errno once the 10 seconds from the start or the 5 from the crash are
      spent (R15, R17);
    - `Connected()`.
  - `process_queue.h` (from `seat_queue.h`): `ProcessPurpose` (was
    `SeatPurpose`) and `ProcessQueue`. It holds each request, its purpose
    and its descriptors, held or sent:
    - `Add` gives whether to send it now;
    - `Connected()` starts the claim;
    - `Claimed() -> requests` gives every held request, in order, now sent;
    - `Answered() -> ProcessPurpose` pops the oldest sent request and
      closes its descriptors;
    - `Lost()` puts every sent request back in front of the held ones, in
      order (R19).
  - `display_model.h`: `HeldProcesses() -> Claim` lists the workers' pids
    and the test clients' pids, kept from `StartsTestClient` replies until
    their `ended` (R19). `OnEnded` takes `gone` as R20 says, from whether
    the worker has held a window.
    `OnSeatReply` becomes `OnProcessReply`.
  - `messages.h`: the core's rows of [Messages](spec.md#messages).

### Display core: `<C>/sys/`, `devices/` and composition

- **Job:** R15 to R18 and R21's descriptors and sockets.
- **Interface:**
  - `helper_link`: `HelperLink`, one try's socket and the helper's pidfd:
    `TryConnect(path) -> std::expected<void, int>` (a `SOCK_NONBLOCK`
    connect, then `SO_PEERPIDFD`), `Fd()`, `PidFd()`, `CloseSocket()`,
    which keeps the pidfd for an undecided end, `ClosePidFd()`, and
    `Close()`, both. A helper's
    full listen queue fails the connect at once with `EAGAIN`, a failed
    try, where a blocking one would wait until the helper accepts. A
    failed try closes both before it returns.
  - `helper_read.h`: `Greet<Iface>(link, 100 ms)` and `ReadFrom<Iface>(link,
    bound)`, templates over a generated interface: the `hello` check, and
    the bounded and the draining reads ([Approach](#approach)), which both
    clients share.
  - `helper_connection`: `HelperConnectionBase`, the part that names no
    interface, and `HelperConnection<Iface>`, which adds the reads; both are
    one link's R15 to R17. `Iface` is a struct (`DevicesInterface`,
    `ProcessesInterface`, in `helper_read.h`) that names a generated codec,
    since a namespace is not a template argument. It owns the `HelperLink`,
    the `HelperState` and the link's `Timer`, and reads the `Clock` it was
    given (the system's by default), so no call below takes `now`. It gives
    each client:
    - `ConnectAtStart(started_at, confirm = {}) -> std::expected<void, int>`:
      `HelperState::Start(started_at)`, then a try every 100 ms, each
      `TryConnect`, `Greet` and the optional `confirm`, which counts as part
      of the try, until 10 seconds after `started_at` (R15), so a link that
      starts late has only what is left. A refused `hello` or claim is
      `EPROTO` at once, and a `kProtocolError` change for `TakeChange()`;
    - `Send`, and the reads of `helper_read.h`;
    - `Ended(bool stopping)`, once the client has drained;
    - `Survive()`;
    - `Fd()`, `TimerFd()`, and `PidFd()` while an end is undecided, the
      descriptors `display.cc` watches;
    - `OnPidFd()` and `OnTimer() -> {kWaiting, kCrashed, kStopped,
      kConnected, kGaveUp(errno)}`: the judgement of an undecided end, and
      a try when one is due;
    - `Generation()`, the connection's number;
    - `SocketUnwatched()`, which closes the ended socket alone
      (`CloseSocket()`), and `PidFdUnwatched()`, which closes the pidfd
      once its end is judged a crash. An ended socket or a judged pidfd
      stays open, unused, until `display.cc` has unwatched it and called
      one of them (`EventLoop::Watch`'s contract).

    Each client composes one and exposes no link or state. Toward
    `display.cc` each passes through `Fd()`, `TimerFd()`, `PidFd()`,
    `OnPidFd()`, `OnTimer()`, `Survive()`, `SocketUnwatched()` and
    `PidFdUnwatched()`, unchanged except on `kConnected`, where the device
    client takes the connection's new `Generation()`, so every older
    descriptor is closed locally (R18), and the process client calls
    `ProcessQueue::Connected()`, so it holds every request until the
    claim's reply (R19). When it sets `kEnded`, the process client calls
    `ProcessQueue::Lost()`.
  - `device_client` (the device half of `SeatClient`): `Open`, `Close`,
    `OpenRestricted` and `CloseRestricted` as before, each waiting 250 ms
    at most for its reply; a reply that doesn't come is
    `kProtocolError{"no reply within 250 ms"}` (R16). A `SeatDevice` and
    each restricted descriptor carry the `Generation` that opened it, and
    an old one is closed locally without a `close` (R18). With no
    connection, `open` gives `ENODEV`, as does an `open` whose reply hadn't
    arrived at the end. Each client keeps one pending `HelperChange`
    (`kNone`, `kEnded`, `kStopped` or `kProtocolError{problem}`; the first
    one found is kept). Every path that finds the end or a protocol error
    drains, then sets it: `OnReadable`, a failed send, and a wait for a
    reply inside `Open`, `Close`, `OpenRestricted` or `CloseRestricted`, so
    an end found inside a libinput callback or `Reopen` is not lost.
    `OnReadable` reads with `MSG_DONTWAIT` until `EAGAIN`, takes `stopping`,
    and any other unexpected message as a protocol error (R16).
    `TakeChange() -> HelperChange` gives the pending change and clears it.
  - `process_client` (the process half): `ProcessClient` implements
    `ProcessRequests` (was `HelperRequests`) through `ProcessQueue`. The
    port's `StartWorker` and `Signal` return `void`; `StartApp` returns
    `std::expected<void, int>`, `EINVAL` for a title the encoder can't
    carry, checked before it is queued. A send's failure reaches
    `display.cc` only as the client's `HelperChange`. `Claim(Claim)` sends
    `claim` on a new connection with the lists `display.cc` gives; the
    reply is read in the loop, a reply other than `ok` being a protocol
    error (R19). `StartAtStart(started_at)` is `ConnectAtStart(started_at)` with the
    empty `claim` and the wait for its reply as the `confirm`, trying again
    when the connection ends first; a reply other than `ok` is `EPROTO`. The retries and the wait for the reply run to
    the same deadline, 10 seconds after `started_at`; a reply not in by
    then is `ETIMEDOUT` (R15, R21). It keeps a pending `HelperChange` as the
    device client does, and keeps `reply` and `ended` events for
    `TakeEvents()`.
  - `timer`: `Timer`, a `timerfd` for each link's tries and undecided end,
    watched by the loop. The `EventLoop`'s own timer stays the pump's.
  - `devices/input`: `Input::Reopen() -> std::expected<void, std::string>`
    is `libinput_suspend` then `libinput_resume`.
  - `locations`: `DeviceSocket()` and `ProcessSocket()` replace
    `HelperSocket()`.
  - `display.cc`, at start: reads the clock once as `started_at`, then the
    device client's `ConnectAtStart(started_at)`, then
    `ProcessClient::StartAtStart(started_at)`, then empty `workers/` and bind the app
    socket (R21), read the startup file, take the screen, then `Survive()`
    on the device connection (R16). A `HelperKind { kDevice, kProcess }`
    names the helper in every line.

    In the loop, after each handler it runs (as it takes `TakeEvents()`),
    `display.cc` takes each client's `TakeChange()`, which replaces
    today's `Lost()`, and handles it the same way for both:
    - `kStopped` prints `lost the … helper` and exits 1.
    - `kProtocolError` prints `… helper: <problem>` and exits 1.
    - `kEnded` unwatches the socket, calls the client's
      `SocketUnwatched()`, and watches the pidfd.

    On the pidfd or the timer, the outcome of `OnPidFd` or `OnTimer`:
    - `kCrashed` unwatches the pidfd and calls `PidFdUnwatched()`; the
      tries are scheduled.
    - `kStopped` prints `lost the … helper` and exits 1.
    - `kConnected` watches the new socket. For the device client it calls
      `Input::Reopen`; for the process client, `Claim` with
      `model.HeldProcesses()`.
    - `kGaveUp` prints `cannot reach the … helper: <strerror>` and exits 1.

    `FailOr` asks both clients before choosing its message.

### Init: `src/commands/org.solibre.init/`

- **Job:** R22 to R25.
- **Interface:**
  - `core/display.c`: `enum display_which` becomes
    `DISPLAY_DEVICE_HELPER`, `DISPLAY_PROCESS_HELPER`, `DISPLAY_CORE`.
    `display_next` starts them in that order, each no sooner than 1 s after
    its last start. It starts the core only while both helpers' pids are
    set. It gives `DISPLAY_END_LEFTOVERS` only before a later start of the
    core (R52) and before `RELEASE_TTY1` (R53), never before a helper's
    start (R24). `display_end_all` is true only before the release.
    `display_ended`'s three quick ends count per process, as now.
    `display_find(pid) -> which` names the process an end belongs to, so
    the step can word R22's line before `display_ended` clears the pid.
  - `sys/process.c`: `process_reap_signal(&pid, &signal)` gives the signal
    that ended a child, 0 for an exit; `process_reap` calls it.
    `sys/console.c`: `console_log(kmsg, fmt, ...)` writes one `init: ` line
    to the kernel log device. No existing sys edge could: `console_say`
    writes to the consoles and `process_reap` dropped the status **(the
    spike found)**. Both are new `sys/` functions, which the step-import
    check allows as it does every `sys/` symbol, so the allowlist doesn't
    grow.
  - `steps/display.c`: a table of the three, each with its command, R23's
    label and its ids (both helpers 0:0, no groups). It writes R22's
    signal line through `console_log` to the `kmsg` path it already
    resolves for the display processes' output.
  - `steps/console-shells.c`: `pid1_disable_cad()` before the first start
    of the device helper.

### Sandbox: `src/commands/org.solibre.sandbox/` and the kernel config

- **Job:** R36, R37.
- **Depends on:** as now. `sys/paths.c` includes no `<linux/landlock.h>`:
  the glibc build's copy lacks `LANDLOCK_ACCESS_FS_IOCTL_DEV`, so it
  defines the structs by layout, the constants by value and the three
  system call numbers where `<sys/syscall.h>` lacks them **(S10)**. It asks
  `statx` (`AT_EMPTY_PATH`) through `syscall` whether a descriptor is a
  folder, so the edge's imports stay `prctl`, `syscall` and `errno`.
- **Interface:**
  - `sandbox.h` gains the spec's [Sandbox path
    rules](spec.md#sandbox-path-rules).
  - `core/paths.c` (pure): checks a list as R36 says, and gives the
    Landlock masks for an ABI version: every filesystem right that version
    has as the handled set (`RESOLVE_UNIX`, bit 16, from ABI 9: Linux 7.3.3
    is ABI 11, Docker Desktop's kernel ABI 6, and a ruleset naming a bit
    the kernel lacks fails with `EINVAL`), and each rule's rights mapped as
    [Approach](#approach) says, for a file or a folder.
    Now: pinned-folders R51: `SANDBOX_PATH_CONNECT` maps to `RESOLVE_UNIX`,
    and `sandbox_paths_grant` masks each rule's access with the handled set,
    so below ABI 9 the right is accepted and has no effect.
  - `sys/paths.c`: `sandbox_restrict_paths`: the ABI version
    (`landlock_create_ruleset` with `LANDLOCK_CREATE_RULESET_VERSION`),
    the handled set widened by the probe ([Approach](#approach)),
    `statx` of each descriptor, the check, `no_new_privs`, the ruleset, a
    `LANDLOCK_RULE_PATH_BENEATH` rule for each, `landlock_restrict_self`,
    and the ruleset closed. Calls go through `syscall`, as the filter's do.
  - `sandbox-check.c`: R37's case, after the six, through
    `sandbox_restrict_paths`; it opens and closes, and makes no file.
- `config/kernel.config`: `CONFIG_SECURITY_LANDLOCK=y`, and `CONFIG_LSM`
  as the merged config writes it, a whole line for `check-kconfig.sh`
  **(S10)**. The line already names `landlock` first, as the kernel's
  default does with `CONFIG_SECURITY_LANDLOCK` off, so only the option
  changes the build; the line is written out so that a later default can't
  drop it.

### Build: the Makefile

- **Job:** R28, R29.
- **Interface:**
  - `DEVICE_HELPER_COMMAND` and `PROCESS_HELPER_COMMAND` replace
    `SEAT_HELPER_COMMAND` in `DISPLAY_FILES`, `INIT_CPPFLAGS` and
    `STAGE_EDITION`.
  - Stamp `device-helper` (`build/obj/device-helper/`): `<DH>`, `<HC>`,
    `shared/devices`, `shared/runtime_layout`, `shared/transport` and the
    `devices` codec, linked with libc++ and the musl sandbox archive.
  - Stamp `process-helper` (`build/obj/process-helper/`): `<PH>`, `<HC>`,
    `shared/runtime_layout`, `shared/transport` and the `processes` codec,
    linked with libc++.
  - `display` links the `devices`, `processes` and `worker` codecs, and
    `display-core` links the first two (`DISPLAY_CODECS`), as its `sys/`
    tests do (`CXX_ALSO_display-sys`); the gate's `program-core-include`
    rule lets the core include `protocol/devices.h` and
    `protocol/processes.h`, as `program-protocol` does.
  - Each object follows its `.d`, so an edit to one helper, or to one
    shared unit, recompiles only its users.
  - Test kinds (`seat-*` go):
    - `helper-common-core`, `helper-common-sys`;
    - `device-helper-core`, `device-helper-sys`, `device-helper-folder` (the
      folder test, which the audit runs) and `device-helper-sandboxed` (in
      `CXX_UNSANITIZED_KINDS`, linked with `-z now` and
      `sandbox-native/libsandbox.a`);
    - `process-helper-core`, `process-helper-sys` and
      `process-helper-process` (the audit's).
  - The sandbox archive, native and musl, gains `core/paths.c` and
    `sys/paths.c`, and its tests `core/test_paths` and `sys/test_paths`.
  - `update-fuzz-seeds` covers the two new codecs.

### Gates: `scripts/check`, `scripts/audit`, the imports checks

- **Job:** Q1 to Q3, Q5, [Boundary rules](#boundary-rules).
- **Interface:**
  - `check`: `helper sizes` replaces `seat helper size`. It counts each
    helper with `scripts/count-code-lines.sh` over `<its folder>/`, `<HC>/`
    and `shared/`, less `shared/transport.*` and `shared/sealed.*`, and
    fails with `the <device|process> helper is <n> lines of code, over
    2000`. It also has the include rules below and `# No guide` lines for
    the two schemas and the new corpora.
  - `check-helper-imports.sh <device|process> <nm> <program>` replaces
    `check-seat-imports.sh`, over `imports-lib.sh`, with one list per
    helper:
    - process: today's list less `ioctl`, `mkdirat`, `fchmod`,
      `fchmodat`, `fchown`, `fchownat` and `readlinkat`, plus `wmemchr`;
    - device: the same imports less every process call (`fork`, `_exit`,
      `setsid`, `setgroups`, `setresuid`, `setresgid`, `chdir`, `dup2`,
      `waitid`, `pipe2`, `kill`, `geteuid`, `getdents`, `sigtimedwait`, `wmemchr`),
      plus the sandbox archive's imports.
  - `audit`:
    - `helper imports` runs both checks.
    - `device folder tests` runs `device-helper-folder` as uid 0 in a
      container with `--cap-drop ALL --cap-add CHOWN`.
    - `process helper tests` is the old `seat process tests`, run over
      `process-helper-process`.
    - `fuzz` builds eight decoder harnesses
      (`fuzz_<iface>_from_<side>.cc`), `fuzz_open_path` over the `devices`
      decoder, and the KDL harness.
    - `TEST_SUBJECT` of `test_codecs` names the four generated sources.
  - `gcovr.cfg` gains filters for `src/commands/org.solibre.sandbox/core/paths.c`
    and `sys/paths.c`, beside the sandbox's other files (Q1), and leaves
    out what [Testing](#testing) names.

### Smoke test: `scripts/smoke-display.sh`, `scripts/smoke-windows.sh`

- **Job:** R34, Q4.
- **Interface:** the rest rule's wait covers the core and both helpers.
  `display identities`, `seat restarts` and `display falls back` change as
  [Smoke test](spec.md#smoke-test) says. `step_device_helper_killed` and
  `step_process_helper_killed` run between `windows return` and `window
  close`. The device row compares the `event*` targets of
  `/virtual/processes/<pid>/fd/*` for the core and the new device helper,
  through the serial shell **(S6)**.

### Documents

- **Job:** R31 to R33: gui.md, the five specs' `Now:` lines and change log
  rows, and the README, each in the commit of the part it describes.

## Boundary types

- **Core to each helper:** one packet of its own interface over
  `SOCK_SEQPACKET`, decoded at once by the receiver's generated decoder
  (R27). The peer's uid comes from `SO_PEERCRED`. The core's only view of
  the helper process is a pidfd from `SO_PEERPIDFD`, used for nothing but
  `JudgeEnd`.
- **Helper core to helper edge:** decoded messages in, and messages to
  encode out, as `Reaction`s. Device descriptors are borrowed from
  `DeviceTable` until take-back.
- **Kernel to the process helper:** `/virtual/processes` status text and
  pidfds, read in `sys/process_ops` alone. `Processes` sees pids, statuses
  and errnos.
- **Model to process client:** `ProcessPurpose`, the generated request
  structs, and `Claim` (two pid lists).
- **Init to the helpers:** a service start; ends by `SIGCHLD`.

## Flows

- **Device helper start** (R1, R2, R5, R6, R35): service start →
  `KeepOnly({Power::kChown})` → folders → bind `seat/devices` →
  `no_new_privs` → empty sets → sandbox folders → dumpable 0, path rules
  and seccomp list → listen → serve.
- **Process helper start** (R7, R8, R14): service start →
  `KeepOnly({Power::kSetUid, Power::kSetGid})` → wait for `seat/` →
  programs → bind `seat/processes` → `no_new_privs` → listen → serve.
- **Core start** (R15, R16, R19, R21), within 10 seconds of one
  `started_at` that both links share: connect to the
  device socket → connect to the process socket → `claim` with empty lists
  (the helper sweeps, then replies `ok`; an end first is a try not made) →
  empty `workers/`, bind the app socket → screen through the device helper
  → `Survive()` → libinput → loop.
- **Worker start** (R12): `start-worker` → `Start` forks, and the child
  waits on its gate → `ok` sent → `Delivered(true)` → `Release` → the child
  runs `display-worker`.
- **Device helper crash** (R4, R17, R18): `SIGKILL` → the core sees the
  hang-up and drains → `kEnded` → the pidfd turns readable → `kCrashed` →
  input keeps its unrevoked descriptors → init restarts the helper, which
  leaves the folders as they are and rebinds → a try connects → `Reopen`:
  suspend closes the old descriptors, resume opens each through the new
  helper.
- **Process helper crash** (R10, R11, R17, R19): `SIGKILL` → its children
  go to init → the core drains, judges a crash, and `ProcessQueue::Lost()`
  holds the unanswered requests → reconnect → `claim` with
  `HeldProcesses()` →
  the new helper claims the live pids and sends `ended gone` for the rest
  → `Claimed()` sends the held requests in order.
- **Stop** (R4, R13, R16): `SIGTERM` → `stopping`, shutdown → take-back or
  sweep → socket removed, exit 0. The core reads `stopping` and the end,
  prints `lost the … helper` and exits 1. Init restarts both.
- **Display restarts** (R22 to R25): a helper's end touches nothing else.
  The core waits to start until both helpers run, and its later starts are
  preceded by R52's sweep.

## State and concurrency

Every program is single-threaded, with one loop; no locks.

- **Device helper:** `DeviceSession` owns `Connection`'s handles.
  `DeviceTable` owns each descriptor until its take-back or the process's
  end.
- **Process helper:** `ProcessSession` owns `Processes` (this connection's
  started and claimed pids). `ProcessTable` owns the pidfds, the waiting
  gates and the program descriptors. A gate is written or closed exactly
  once, by `Delivered`.
- **Core:** each client owns its `HelperConnection`, which owns the
  `HelperLink` (socket and pidfd), the `HelperState` and the `Timer`; an
  ended socket or a judged pidfd stays open until `display.cc` has
  unwatched it. Each client
  owns its one pending `HelperChange`. `ProcessQueue` owns every unanswered
  process request and its descriptors. `DeviceClient` owns libinput's
  descriptor-to-handle map, keyed with the generation. The model owns the
  claim lists, which `display.cc` passes to each `Claim`. Once the loop
  runs it blocks only in a try's `hello` (100 ms) and a device reply
  (250 ms); before it, the start blocks within R15's 10 seconds. Each bound
  is per try: a helper that accepts and never sends its `hello` stalls the
  loop about 100 ms in every 200 until R17's 5 seconds end. One that
  doesn't accept stalls only the first try, since its full queue (backlog
  1) fails the later connects at once.
- **Init:** `struct display` has three `display_proc`s.

## Errors

- **Helpers:** request errors are errno replies. A rejected packet or a
  failed send ends the connection (`Reaction::end`). Setup failures are the
  [Messages](spec.md#messages) lines through `HelperLines`, and exit 1.
  Only `main.cc` and `Serve`'s log print. A call off the device helper's
  list is a `SIGSYS` kill, which the core sees as a crash.
- **Core:** `HelperChange` reaches `display.cc` only through each
  client's `TakeChange()`, and `display.cc` is the one place that turns it
  into a line and an exit status. `HelperLink` and `HelperConnection` give
  errnos.
- **Sandbox:** `sandbox_restrict_paths` returns negative errnos (R36); the
  device helper prints them as its `<what failed>` line.
- **Init:** negative errnos, as now; R23's lines through `console_say`,
  and R22's signal line through `console_log` to the kernel log alone.

## Dependencies

- None new. The device helper links the musl sandbox archive that
  scene-workers built for the worker. The kernel's Landlock, enabled in
  `config/kernel.config`, is a build option, not a source change.
- **Guides:** none beyond the brief's. KDL has no guide, so the schemas are
  on the `# No guide` lines (Q5).

## Testing

- **Gate (native, under ASan and UBSan, and again for coverage):**
  - `helper-common-*`: `test_serve` (one connection, a second refused, the
    wrong uid refused, `Delivered` after each send, `Stopping` before
    `Ended` on `SIGTERM`, `kFailed` and no `Ended` on a fatal `poll`,
    `kFatal` with the lines printed on a fatal `Reaction`), `test_socket` (a
    folder at the path, a stale socket, mode 0660 under the umask),
    `test_signals`, `test_lines`.
  - `device-helper-core`: `test_policy`, `test_connection` and
    `test_device_session` (hello, `stopping` first, take-back on `Finish`,
    a refused open with `made_later` giving a fatal `Step` with R35's line
    and no reply).
  - `device-helper-sys`:
    - `test_lookup`;
    - `test_sandbox_folders`, over temporary folders: `FolderMadeLater`
      none for a folder kept since the start, and the folder's path for one
      missing at the start, one removed, and one removed and made again;
    - `test_device_service`, over socket pairs with a fake `DeviceOps`,
      including a fatal exit that takes nothing back;
    - `test_allow_list` (no meeting with `kForbidden`, and `ioctl`'s rule);
    - `test_privileges`, which needs `SETPCAP`.
  - `device-helper-folder` (audit, uid 0 with only `CAP_CHOWN`): every
    folder of the table, new, existing and right (left unchanged, its
    `ctime` too), and existing with another owner, group and mode; links
    and files in the way; `seat/devices` `root:<group>` 0660 after a bind.
  - `device-helper-sandboxed` (unsanitized, Q1's exception): a forked
    child enters the real `EnterSandbox` and runs `Serve` with the real
    `DeviceTable` over the lookup test's fake tree: hello, open, close, a
    second connection, `SIGTERM` with `stopping` and the socket removed.
    Then `kill`, `fchown` and an `ioctl` with another request each die with
    `SIGSYS`. The tree also holds `processes/sys/kernel/core_pattern` and
    `devices/vda`, regular files the child writes before `EnterSandbox`;
    after it, writing the first, opening the second read-write and reading
    a file beneath the tree's `kernel` stand-in each fail with `EACCES`,
    while the lookup still resolves through it, and a node added to
    `input/` after it opens. An `input/` removed and made again after it
    makes the next `open` beneath it end `Serve` with `kFatal` and R35's
    line, taking nothing back (R35).
  - Sandbox: `core/test_paths` (each bad list, the masks for ABIs 5 and
    later, a file's rule and a folder's) and `sys/test_paths` (in a child:
    `EACCES` outside the rules, access within them, removal only in a
    folder with the right, each bad list changing nothing, and the handled
    set holding every bit the kernel accepts) (R36).
  - `process-helper-core`: `test_processes` (claims: both empty, a pid
    twice, `gone` for a dead pid, the limit with claims, `Sweep`) and
    `test_process_session` (claim first and once, the gate after the
    reply, no sweep at an end before the claim, a sweep after an invalid
    claim). The process helper has no sandbox, so it has no case like the
    device helper's; `helper-common`'s `test_serve` shows `Serve` ending at
    `SIGTERM` after `stopping`, and its `main.cc` has the socket's removal
    and the exit status 0.
  - `process-helper-process` (audit, a non-root uid with only `CAP_SETUID`
    and `CAP_SETGID`): today's `seat-process` cases, plus a claim of a
    process the test didn't start as the helper (its `gone` on the
    pidfd), `Signal` to it, and a gate that `Abandon` closes, so no program
    runs.
  - `display-core`: `test_helper_state` (undecided ends, the 10 s and
    5 s budgets), `test_process_queue` (R19's order across two losses)
    and `display_model`'s claims and `gone`, before and after a window.
  - `display-sys`: `test_helper_connection`, against forked fake helpers:
    a `SIGKILL` judged a crash, a helper that closes and runs on judged a
    stop after 1 s without blocking the caller, `stopping` judged a stop at
    once, a `hello` not in 100 ms a failed try, the 5 s and 10 s budgets,
    a link started late with a shared `started_at` given up 10 s after
    it, a failed try leaving nothing open, a full listen queue a failed try at
    once. `test_device_client` (generations,
    `ENODEV`, an end found inside `OpenRestricted` given by the next
    `TakeChange()`, the socket open until `SocketUnwatched()` and the
    pidfd open after it, a reply not in
    250 ms, a helper that sends `stopping` and exits with an `open` unread
    judged a stop) and `test_process_client` (claim then held requests, a
    helper that answers one request and exits with a second unread
    resending only the second, a claim reply other than `ok` and a decoder
    rejection as `kProtocolError`, an end before the start's claim reply
    tried again, a claim reply not in by 10 s after `started_at` given up
    with `ETIMEDOUT`, a failed send's change).
  - Init: `core/test_display` and `steps/test_display` (R22 to R25),
    including the signal line for each of the three and no line for an
    exit.
  - Bats: `check_helper_imports.bats`, `check_lines.bats` for the renamed
    rules, `smoke_test.bats` and `smoke_windows.bats` for the new rows,
    `make_noop_build.bats`, `edition_image.bats` and
    `component_rebuilds.bats` (R29).
- **Left out of the floor (Q1):** both helpers' `main.cc`,
  `<DH>/sys/sandbox.cc` (`<DH>/sys/sandbox_folders.cc` stays in),
  `<DH>/sys/device_ops.cc` and `<HC>/sys/capabilities.cc` (each needs root,
  a device or a real sandbox), `<PH>/sys/process_ops.cc`'s child sides, and,
  as before, `<C>/display.cc`, `<C>/devices/` and `sandbox-check.c`, whose
  R37 case needs the booted system's paths.
- **To prove in the spike**, the task's three risks first:
  - **S1, the device helper's powers.** In QEMU, as uid 0 with all five
    sets empty, `no_new_privs` and `Seccomp: 2`: it opens `card0` and is
    master as the first opener, and opens every `event*`. At `SIGTERM`,
    `EVIOCREVOKE` and the opener's `DROP_MASTER` succeed (display-core Q1's
    unreached outcome). The `ioctl` rule matches both requests as musl
    passes them.
  - **S2:** after the device helper's `SIGKILL`, the core keeps master and
    fbcon draws nothing, until the core exits.
  - **S3, the folder with `CAP_CHOWN` alone.** The order gives every folder
    its owner, group and mode, setgid bits kept across `chown`, new and
    repaired. `fchmodat` with no flag works without `/proc`. Both sockets
    come out `root:display` 0660.
  - **S4, init and reconnects.** `SO_PEERPIDFD` on the connecting side under
    musl (or the fallback). A full listen queue failing a non-blocking
    connect at once with `EAGAIN`. The 1 s judgement in both directions.
    Reconnecting after each helper's `SIGKILL` within the smoke rows'
    times. `libinput_suspend` and `libinput_resume` reopening every device
    through the new helper, keys held at the kill released, and a device
    added in the gap.
  - **S5:** every call `kAllowList` holds is one the sandboxed test or QEMU
    saw (`newfstatat` or `statx`, `poll` or `ppoll`).
  - **S6:** the serial shell reads a non-dumpable device helper's `fd`
    links.
  - **S7, Q3's counts,** against [Line estimates](#line-estimates).
  - **S8:** Q4 with the two new rows.
  - **S9:** `pidfd_open` of an orphan that init reaps, its end seen on the
    pidfd, and `signal` to it through the effective uid.
  - **S10, the path rules.** The `CONFIG_LSM` line the merged config writes
    with `landlock` in it, and Landlock's ABI on Linux 7.3.3. In QEMU,
    under R35's rules, with no rule for `/virtual/kernel`, the device
    helper opens `card0` and every `event*`, a keyboard added after its
    start through `input/`, resolves each through `/virtual/kernel`, and
    removes its socket at `SIGTERM`: the lookup, `keyboard hotplug` and
    both kill rows pass. `<linux/landlock.h>` in the musl and glibc builds,
    with the values the sandbox defines where it's older, and the 7.3.3
    header's last `LANDLOCK_ACCESS_FS_*`, which the probe's handled set on
    7.3.3 ends at. Landlock and its three calls in the
    audit's container (Docker Desktop's kernel and its default seccomp
    profile), for `sys/test_paths` and the sandboxed test; if it's
    missing, the user is asked how those tests run.
  - **S11, the core's waits.** A `SOCK_SEQPACKET` read after a peer's
    reset with packets queued: `ECONNRESET` first, then the packets. The
    undecided end, judged in the loop with frames and input carrying on.
    The 100 ms `hello` and 250 ms reply bounds, and the start's 10 s
    with a claim's sweep in it.

### Line estimates

Q3's count per unit, header and source together, by
`count-code-lines.sh`'s rule. "Today" is the seat helper's file it comes
from (2,094 in all). `shared/` is 186 in both (`devices` 74,
`runtime_layout` 66, `unique_fd` 31, `interface` 15).

| Unit | From | Today | Estimate | What changes |
| --- | --- | --- | --- | --- |
| `<HC>/core/lines` | `messages` (52) | | 45 | the common lines and `Prefixed` |
| `<HC>/sys/serve` | `server` | 188 | 220 | `Service` and `Reaction`, `Delivered`, watched descriptors; reaping and sessions leave |
| `<HC>/sys/socket` | `listener` | 49 | 65 | `ClearSocket` joins, `fchown` goes |
| `<HC>/sys/signals` | `stop` | 46 | 45 | a list of signals |
| `<HC>/sys/capabilities` | `privileges` | 58 | 65 | `KeepOnly`'s span form |
| `<HC>/sys/files`, `path_join` | moved | 98 | 88 | less `OpenProgram` |
| **`<HC>`** | | 491 | **528** | |
| `<DH>/core/policy`, `connection` | moved | 288 | 288 | |
| `<DH>/core/device_session` | `seat_session` (137) | | 110 | device half, `Stopping` |
| `<DH>/core/messages` | | | 30 | |
| `<DH>/sys/lookup`, `device_ops` | moved | 242 | 240 | the destructor only closes |
| `<DH>/sys/runtime_folder` | changed | 225 | 160 | less `EmptyFolder` (63) and `ClearSocket` (22), plus the `O_PATH` order (20) |
| `<DH>/sys/service` | new | | 85 | |
| `<DH>/sys/allow_list.h`, `sandbox` | new, as the worker's (104) | | 125 | |
| `<DH>/main.cc` | `main.cc` (118) | | 100 | |
| **Device helper** | own 1,138 | | **1,852** | with `<HC>` and `shared/` |
| `<PH>/core/processes` | changed | 112 | 165 | `Claim`, gates, `Gone` |
| `<PH>/core/process_session` | `seat_session` (137) | | 140 | claim first and once, `Delivered` |
| `<PH>/core/messages` | | | 25 | |
| `<PH>/sys/process_ops` | changed | 421 | 490 | claims and pidfds, gates kept to `Delivered`, `Gone`, `PidFds` |
| `<PH>/sys/seat_wait` | new | | 45 | |
| `<PH>/sys/service` | new | | 110 | `SIGCHLD` reaping and pidfds, from `server` |
| `<PH>/sys/dir_names` | moved | 60 | 60 | |
| `<PH>/sys/programs` | `files`, `main.cc` | | 40 | `OpenProgram`, `OpenPrograms` |
| `<PH>/main.cc` | `main.cc` (118) | | 85 | |
| **Process helper** | own 1,160 | | **1,874** | with `<HC>` and `shared/` |

The user set Q3's 2,000 on these estimates. Spike-1 counted 1,771 for
the device helper and 1,880 for the process helper. Spike-2 counted 1,822
and 1,880, a margin of 178 and 120 lines: the path rules cost 51 lines
against the 35 estimated. Spike-1 counted `<HC>/sys/serve` at 173,
`<PH>/core/process_session` at 165, `<PH>/sys/programs` at 57 and
`<PH>/main.cc` at 107, and no other unit alone, so the rest of the column
stays an estimate. The changes neither spike built move spike-2's totals
by about this much, a change to `<HC>/` or `shared/` counting in both. The
sandbox archive's `paths` is counted in neither.

| Change | Device | Process |
| --- | --- | --- |
| `Step` and `CarryStep` in `<HC>` in place of each helper's copies | −30 | −30 |
| `Power` and `WatchStop`; the process helper's own `SIGCHLD` | −5 | +5 |
| `SeatFolderEntry` in `shared/`, in place of `<PH>/main.cc`'s scan | +5 | −5 |
| No `/virtual/kernel` rule; `FolderMadeLater` and `Reaction::fatal` (R35) | +15 | +2 |
| `Sweep`, and no sweep before a claim | | +10 |
| `ServeEnd`; R35's outcome through `DeviceOps` and `DeviceSession`; `sandbox_folders` its own unit | +10 | +5 |
| **Total after spike-2** | **about 1,817** | **about 1,867** |

Both stay within 2,000, with about 183 and 133 lines of margin.

## Traceability

| Id | Components |
| --- | --- |
| R1 | Init (`steps/display.c`) |
| R2 | Device helper (`runtime_folder`, `main.cc`), Shared facts (`runtime_layout`), Helper common (`capabilities`, `socket`, `lines`) |
| R3 | Device helper (`device_session`, `connection`, `service`), Helper common (`serve`) |
| R4 | Device helper (`device_session`, `device_ops`, `main.cc`), Helper common (`serve`) |
| R5 | Device helper (`main.cc`, `sandbox`), Helper common (`capabilities`), Gates (`check-helper-imports.sh`, `edition_image.bats`) |
| R6 | Device helper (`allow_list`, `sandbox`), Build (sandbox archive) |
| R35 | Device helper (`sandbox`, `sandbox_folders`, `device_ops`, `connection`, `device_session`, `messages`, `main.cc`), Helper common (`step.h`, `carry.h`, `serve`), Sandbox (`paths`) |
| R36 | Sandbox (`sandbox.h`, `core/paths`, `sys/paths`, `config/kernel.config`), Build (sandbox archive) |
| R37 | Sandbox (`sandbox-check.c`), Smoke test |
| R7 | Init (`steps/display.c`) |
| R8 | Process helper (`seat_wait`, `main.cc`), Helper common (`socket`, `lines`), Shared facts (`runtime_layout`) |
| R9 | Process helper (`processes`, `process_session`, `process_ops`, `service`), Helper common (`serve`) |
| R10 | Process helper (`processes`, `process_session`, `process_ops`) |
| R11 | Process helper (`processes`, `process_ops`, `service`) |
| R12 | Process helper (`process_ops`, `process_session`), Helper common (`serve` `Delivered`) |
| R13 | Process helper (`process_session`, `main.cc`), Helper common (`serve`) |
| R14 | Process helper (`main.cc`, `process_ops`), Helper common (`capabilities`), Gates (`check-helper-imports.sh`, `edition_image.bats`) |
| R15 | Display core (`helper_state`, `helper_link`, `helper_read`, `helper_connection`, `device_client`, `process_client`, `messages`, `display.cc`) |
| R16 | Display core (`helper_state`, `helper_read`, `helper_connection`, `device_client`, `process_client`, `display.cc`) |
| R17 | Display core (`helper_state`, `helper_connection`, `timer`, `display.cc`) |
| R18 | Display core (`device_client`, `devices/input`, `display.cc`) |
| R19 | Display core (`process_queue`, `process_client`, `helper_read`, `display_model`) |
| R20 | Display core (`display_model`) |
| R21 | Display core (`process_client`, `display.cc`, `locations`) |
| R22 | Init (`core/display.c`, `steps/display.c`, `steps/console-shells.c`, `sys/process.c`, `sys/console.c`) |
| R23 | Init (`steps/display.c`) |
| R24 | Init (`core/display.c`) |
| R25 | Init (`core/display.c`) |
| R26 | Schemas |
| R27 | Build (codecs per program), Device helper (`service`), Process helper (`service`), Display core (`device_client`, `process_client`) |
| R28 | Build, Gates (`edition_image.bats`) |
| R29 | Build, Gates (`make_noop_build.bats`, `component_rebuilds.bats`, no-change build) |
| R30 | Testing, Gates (`device folder tests`, `process helper tests`) |
| R31 | Documents |
| R32 | Documents |
| R33 | Documents |
| R34 | Smoke test |
| Q1 | Gates (gcovr, Mull, sanitizers), Build (`device-helper-sandboxed`), Testing |
| Q2 | Gates (`fuzz`, corpora), Build (`update-fuzz-seeds`) |
| Q3 | Gates (`helper sizes`), Helper common |
| Q4 | Smoke test |
| Q5 | Gates (linters, `# No guide`) |

## Boundary rules

Each is checked in `scripts/check` by `check-lines.sh` unless it says
otherwise. The rules of display-core and scene-workers stand, with
`seat-*` renamed as below.

- **Helper cores are pure** (`helper-core-include`, from
  `seat-core-include`, over `<DH>/core/`, `<PH>/core/` and `<HC>/core/`):
  standard headers, `"shared/…"`, `"helper-common/core/…"`, the helper's
  own `"core/…"` and its `protocol/` header. `sys-include` covers all
  three.
- **Each helper stays in its folder** (`device-helper-escape` and
  `process-helper-escape`, from `seat-escape`): a quoted include names only
  its own `core/` or `sys/`, `helper-common/`, `shared/` or its
  `protocol/` header. `helper-common-escape`: a quoted include under
  `<HC>/` names only `helper-common/` or `shared/`, never a bare
  `"core/…"` or `"sys/…"`.
- **Neither helper sees the other:** no file under `<DH>/` names
  `process-helper/`, and none under `<PH>/` names `device-helper/`.
- **Each program speaks only its interfaces** (`program-protocol`): `<DH>/`
  names only `protocol/devices.h`, `<PH>/` only `protocol/processes.h`,
  `<C>/` never `protocol/app.h`, `<W>/` neither helper's, and the test
  client only `protocol/app.h`. The Makefile links each program with only
  those codecs.
- **Only the worker's and the device helper's edges see the sandbox:**
  `<sandbox.h>` appears only in `<W>/sys/sandbox.cc`,
  `<W>/sys/allow_list.h`, `<DH>/sys/sandbox.cc` and `<DH>/sys/allow_list.h`.
- **System headers only in edges:** `cxx-system-include` covers both
  helpers' `main.cc`.
- **Each helper imports only what its job needs** (audit):
  `check-helper-imports.sh`. The process helper has no `ioctl`, and the
  device helper nothing that starts, signals or traces a process or
  changes its ids.
- **Each helper links only libc and libc++** (audit): `edition_image.bats`,
  from `NEEDED`. The sandbox archive is static.
- **Only `pid1.c` and `sweep.c` signal in init:** `pid1-only`, unchanged.
- **Each helper stays small** (Q3): `helper sizes`.
- **No path literal:** the opengrep rule covers the new C++.

## Change log

| Date | Components | Change | Why |
| --- | --- | --- | --- |
| 2026-11-19 | Display core `helper_link`, `display.cc` | `HelperLink` has `TryConnect` (one try, with the handshake), and the 5-second schedule is `HelperState` with a `Timer` per link, driven by `display.cc`, in place of `Connect(path, RetryPolicy, Waits *, Handshake)`; the start-up connect is a blocking loop over `TryConnect` | spike: one try is the unit that the start-up connect and the reconnect after a crash share |
| 2026-11-19 | Build | One `helper_program` macro builds both helpers; the sandbox archive is a prerequisite of the device helper alone | spike: the two blocks differ in four values |
| 2026-11-19 | Smoke test | `device helper killed` compares the event devices by their `/event<n>` paths, and the click references in the frame of `Two` alone | spike: `anon_inode:[eventpoll]` also matches `event`, and `--region` also needs the rest of the screen to match |
| 2026-11-19 | Helper common `capabilities` | `KeepOnly` skips a capability already out of the bounding set | spike: a second `KeepOnly({})` holds no `CAP_SETPCAP`, so `PR_CAPBSET_DROP` would fail with `EPERM` |
| 2026-11-19 | Approach, Sandbox, Device helper `sandbox`, `main.cc`, Build, Flows, Testing (S10), Line estimates, Traceability | The sandbox archive gains `sandbox_restrict_paths` over Landlock, and the device helper enters R35's rules before its seccomp list; the kernel config enables Landlock | spike-1 security-reviewer 1; the user's decision |
| 2026-11-19 | Approach, Display core `helper_read`, both clients, Flows, Testing (S11) | Every path that finds an end drains the socket, `ECONNRESET` included, before the end is judged | spike-1 bug-reviewer 1 |
| 2026-11-19 | Approach, Display core `helper_state`, `helper_connection`, `device_client`, `display.cc`, State | An end is judged in the loop by watching the pidfd against a 1-second timer; the loop blocks only for a try's `hello` (100 ms) and a device reply (250 ms); the start allows 10 seconds | spike-1 performance-reviewer 1, 2 and 3, bug-reviewer 3, spec-reviewer 4 |
| 2026-11-19 | Display core `helper_link`, `helper_connection`, `helper_read`, both clients, `display.cc`, State | One `HelperConnection<Iface>` per client owns the link, the state and the timer; the clients expose no link or state, and share `Greet` and `ReadFrom`; `display.cc` maps outcomes with `HelperKind` | spike-1 architecture-reviewer 1 and 4; supersedes the first row's `TryConnect` driven by `display.cc` |
| 2026-11-19 | Display core `process_client`, `display.cc` | `display.cc` passes each `Claim` to the process client, with no claim callback; `StartAtStart` retries an end before the first claim's reply; the port's calls return `void`, and `StartApp` checks its title before queueing | spike-1 architecture-reviewer 3 and 11, resource-leak-reviewer 2, spec-reviewer 13, 16 |
| 2026-11-19 | Helper common `capabilities`, `signals`, `step.h`, `carry.h`; both `main.cc`; Process helper `service` | `KeepOnly` takes `Power` values and `WatchStop` watches `SIGTERM` alone, so `main.cc` names no system constant; `Step` and `CarryStep` replace each helper's copies; the process helper watches its own `SIGCHLD` | spike-1 architecture-reviewer 2 and 4 |
| 2026-11-19 | Process helper `processes`, `process_session`, `service`, Approach | `Sweep(ProcessOps &)` is the sweep both paths call; a connection's end sweeps only once its claim arrived; a quiet sweep takes one round | spike-1 architecture-reviewer 9, bug-reviewer 2, performance-reviewer 3 |
| 2026-11-19 | Shared facts `runtime_layout`, Process helper `seat_wait` | `SeatFolderEntry(ids)` gives `seat/`'s row | spike-1 architecture-reviewer 10 |
| 2026-11-19 | Display core `display_model` | `gone` is judged by whether the worker has held a window | spike-1 spec-reviewer 15, bug-reviewer 6 |
| 2026-11-19 | Approach (allow-list) | `unlink` joins the x86-64 list | spike-1 spec-reviewer 16: musl uses it |
| 2026-11-19 | Boundary rules | `helper-core-include` allows the helper's own `"core/…"` | spike-1 architecture-reviewer 8 |
| 2026-11-19 | Line estimates | The spike's counts, margins and the cost of spike-1's changes | spike-1 architecture-reviewer 6 |
| 2026-11-19 | Init `core/display.c`, `steps/display.c`, Testing | `display_ended` gives the signal of an end by a signal, and the step writes R22's line to the kernel log | spike-1 security-reviewer 2; the user's decision |
| 2026-11-19 | Sandbox, Init `steps/display.c` | `sys/paths.c` defines Landlock's structs, constants and call numbers itself and asks `statx` for a folder; `RESOLVE_UNIX` is handled from ABI 9; the kernel config's `CONFIG_LSM` line is the merged default; init's signal line needs a new `console_log` and `process_reap_signal` in `sys/` and a `display_find` in core, the step-import allowlist unchanged; supersedes the row before's `display_ended` giving the signal | spike-2: S10 and the signal line built |
| 2026-11-19 | Approach, Device helper `sandbox`, Testing (S10) | No rule for `/virtual/kernel`: `SandboxFolders` holds `dri/`, `input/` and `seat/`; the sandboxed test reads beneath the kernel stand-in and gets `EACCES`; S10 shows the lookup, hotplug and both kill rows still pass | spike-2 security-reviewer 1; the main agent's decision |
| 2026-11-19 | Approach, Sandbox `sys/paths.c`, Testing (S10) | The handled set is the ABI table's widened by probing `landlock_create_ruleset` one bit at a time, so a right newer than the table is denied; S10 records the 7.3.3 header's last right | spike-2 security-reviewer 2: the table stopped at ABI 9 on an ABI 11 kernel |
| 2026-11-19 | Approach, Helper common `serve`, Device helper `sandbox`, `service`, Testing, Line estimates, Traceability | `FolderMadeLater` and a fatal `Reaction` end the device helper when an `open`'s `EACCES` comes from a `dri/` or `input/` made after its start | spike-2 bug-reviewer 3 |
| 2026-11-19 | Display core `helper_link`, State, Testing (S4) | `TryConnect` connects with `SOCK_NONBLOCK`, so a full listen queue is a failed try; the State section says each wait's bound is per try and what a silent helper costs | spike-2 bug-reviewer 2, performance-reviewer 1 |
| 2026-11-19 | Line estimates | Spike-2's counts, 1,822 and 1,880, and the projection from them | spike-2 spec-reviewer 5 |
| 2026-11-19 | Sandbox `sandbox-check.c`, Traceability | R37's seventh case, which makes no file | spike-2 spec-reviewer 1; the user's decision |
| 2026-11-19 | Gates (`gcovr.cfg`), Testing | `gcovr.cfg` filters the sandbox's `core/paths.c` and `sys/paths.c`; `sandbox-check.c` stays out of the floor | spec-5 spec-reviewer 1: spec Q1's floor now covers R36 |
| 2026-11-19 | Display core `helper_state`, `helper_connection`, `process_client`, `display.cc`, Flows, Testing, Traceability | `display.cc` reads one `started_at` and passes it to `ConnectAtStart` and `StartAtStart`, whose tries and wait for the claim's reply all run to 10 seconds after it | design-3 architecture-reviewer 1: each link's own start gave the core up to about 20 seconds |
| 2026-11-19 | Approach, Helper common `step.h`, `carry.h`, Device helper `connection`, `device_session`, `messages`, `device_ops`, `service`, Testing, Traceability | The port's open gives `OpenRefused` with `made_later`, which `DeviceTable` sets through `FolderMadeLater`; `DeviceSession` makes a fatal `Step` with `MadeAfterStartMessage`, and `CarryStep` copies `fatal`; `DeviceService` holds no rule | design-3 architecture-reviewer 2 |
| 2026-11-19 | Device helper `sandbox_folders`, `sandbox`, Testing | `OpenSandboxFolders` and `FolderMadeLater` move to `sys/sandbox_folders`, under the floor, tested over temporary folders | design-3 architecture-reviewer 3 |
| 2026-11-19 | Helper common `serve`, both `main.cc`, Testing | `Serve` returns `ServeEnd`, `kFailed` with an errno or `kFatal`, in place of `ESTALE` as a sentinel | design-3 architecture-reviewer 4 |
| 2026-11-19 | Display core `helper_link`, `helper_connection`, both clients, `display.cc`, State, Testing | `HelperLink` has `CloseSocket()`, `ClosePidFd()` and `Close()`; `SocketUnwatched()` and `PidFdUnwatched()` close what `display.cc` has unwatched; each client's pass-throughs and its `kConnected` work are listed | design-3 architecture-reviewer 5 |
| 2026-11-19 | Traceability, Errors, Change log | R22's row names `steps/display.c`, `sys/process.c` and `sys/console.c`; Errors names `console_log`; spike-2's init row marks what it supersedes | design-3 architecture-reviewer 6 |
| 2026-11-19 | Line estimates | The cost of design-3's changes, about 1,817 and 1,867 | design-3 architecture-reviewer 2, 3 and 4 |
| 2026-11-20 | Display core `helper_connection`, `helper_read`, `process_client`, `shared/transport`, Process helper `processes`, Build, Boundary rules | Built as: `Ended`, `OnPidFd` and `OnTimer` take no `now` (the connection reads an injected `Clock`); `HelperConnectionBase` holds what names no interface and `HelperConnection<Iface>` the reads; `ConnectAtStart` takes an optional `confirm` that counts as part of the try, which `StartAtStart` fills with the empty claim and its reply; a refused `hello` or claim is `EPROTO` and a `kProtocolError` change; `Handle(Claim)` sweeps itself and a pid listed twice is `invalid`; `Receive` takes `flags`; `display-core` links the devices and processes codecs. Unattended decision: the option not chosen was the design's `now` argument on each call | batch 3 build: one source of time; the confirmation lets one deadline cover the retries and the wait |
| 2026-11-20 | Device helper `sandbox_folders` | `OpenSandboxFolders` takes the devices folder as a third argument. Unattended decision: the option not chosen was to keep two arguments and loosen the boundary rule that keeps `sys/` from including `<solibre/paths.h>` or writing a path literal | batch 2 build: `sys/` may not name a path, so `main.cc` passes `SOLIBRE_PATH_VIRTUAL_DEVICES` |
| 2026-11-21 | Testing | The device helper's sandboxed test gains the served case the design promised (a connection that greets, opens and closes a node, a second connection, then `SIGTERM`: `stopping`, the socket removed in `seat/` by a `RemoveFile` after `Serve`, exit 0 with no `SIGSYS`), a case that the helper is not dumpable once sandboxed (a child that is dumpable against one that entered: whether the parent can open its `environ`), and a failure and not a skip when the kernel has no Landlock. Unattended decision: the process helper has no fork test of the same stop; the option not chosen was a forked `Serve` over the real `ProcessTable`, whose removal and exit would be one more copy of `main.cc`'s two lines; `test_serve` and `test_files` show each part and the smoke's `seat restarts` shows the helper ending | rebuild-1 spec-reviewer 4, test-reviewer 1 and 2 |
| 2026-11-21 | Line estimates, Helper common `step`, `carry`, `serve`, Device helper `main`, `runtime_folder`, Process helper `main`, `process_session` | Built as: `Step::Ends()` and `Step::Sends()` and `Reaction::Ends()` are the named ends the sessions and services share; `CarryStep` takes the encoder as a callable, in place of a codec struct; each `main` is split into the steps of its order (`MakeFolderAndBind` for the device helper, `OpenPrograms` and `Ending` for the process helper), `Maker` gains `Settle` and `ProcessSession` `Answer`, so that no function is over 10 branches; `BindHelperSocket` holds the umask with the transport's `UmaskScope`, and `ConnectTo` takes `non_blocking` in place of `helper_link`'s own copy. Unattended decision: the shared `Finish`, the bind failure's line and the mode test the cleanliness-reviewer and architecture-reviewer proposed for `helper-common` are not made: each adds as many lines to both helpers as it takes from them, and the helpers are at 1,999 and 1,997 of 2,000 | rebuild-1 cleanliness-reviewer, rebuild-1-full cleanliness-reviewer, architecture-reviewer 5 |
| 2026-11-21 | Display core `pending_change`, `process_client`, `device_client`, `helper_connection`, `display.cc`, `timer` | `pending_change` is named a component: it keeps the first change a client found (a stop, a crash's start or a protocol error), reports an end to its `HelperConnectionBase` once, and knows whether `stopping` came, after which any message is a protocol error (`kAfterStopping`); `Note` keeps the first problem of a read. `ProcessClient::Read` is split into `OnMessage`, `OnReply` and `OnEnded`; `ended gone` with a value is a protocol error; a `stopping` where the start's claim reply is awaited gives `ECONNRESET`, a try not made. `HelperConnectionBase` has `MsUntilNextTry`; `RunDisplay` calls `ConnectHelpers`; `DisplayModel::OnEnded` uses `AsReported`, `ForgetApp` and `EndApp`; `Timer::Disarm` is removed, being used by nothing | rebuild-1 architecture-reviewer 3, bug-reviewer 1 to 3, cleanliness-reviewer (both), spec-reviewer 6 |
| 2026-11-21 | Display core `process_client`, `device_client`, `helper_connection`, `display.cc`, Init `display`, Sandbox `paths` | Not made, with the reason: `StartAtStart`'s own deadline and `Clock` (architecture-reviewer 1) and `Serve`'s `kMaxPacket` (2) and `RunDisplay`'s clock (4) each touch the construction of both clients and every fake of the tests for a duplicated constant, not a fault; `ProcessQueue::Waiting` is read by eight assertions of R19's order. Unattended decision: the options not chosen were the three constructor changes. `sandbox_paths_args_ok` is the one check `sandbox_restrict_paths` and `sandbox_paths_check` share, and the predicates of the sandbox and init take and give `bool` | rebuild-1 architecture-reviewer, cleanliness-reviewer, style-reviewer |
| 2026-11-21 | Boundary rules | The process helper's list gains `wmemchr`, which libc++'s `std::find` over `int32_t` pids calls in `process_ops.cc`; the device list still lacks it. Unattended decision: the option not chosen was a loop in place of `std::find`, one more way to write the same search | audit: `_process-helper-imports` found `wmemchr` |
| 2026-11-21 | Display core `helper_connection`, `device_client`, `process_client`, `shared/transport`, Device helper `main`, Testing, Gates | Built as: `HelperConnection<Iface>::CreateClient` makes a client around a new connection with the client's own `new` (its constructor is private), in place of the copy in each client's `Create`; `transport.cc`'s `BindAt` and `ConnectTo` share `OpenAndApply`. The clone check (`jscpd`, which fails on any clone) found 64 clones on this branch and none on master (`jscpd` run on the master tree offline: 0 clones, so none is master's). The `.jscpd.json` `ignore` list, with each file's reason under `_ignored_because`, keeps the clones that follow from the design: each sandboxed binary's own allow-list and sandbox setup (device helper and display worker), the two helpers' `main.cc` and `sys/service.cc`, whose shared code would count in both helpers' budgets (1,999 and 1,997 of 2,000, since `check-lines` counts `helper-common` in each), and the tests that repeat their set-up or match another binary's; two bats cases carry `jscpd:ignore-start` markers. R35's last sentence (the device helper prints display-core's `<what failed>` line and exits 1 when `EnterSandbox` fails) is shown by `main.cc`'s `Fail("sandbox", ...)` alone: the call fails only on a kernel without Landlock, which `check_kconfig` rules out, and `main.cc` has no line to spare for a seam. Unattended decision: the options not chosen were sharing the test fixtures of the core's client tests and the helpers' test set-up (some 35 clones), and a failing `EnterSandbox` case | rebuild-2 cleanliness-reviewer, test-reviewer, spec-reviewer 1 |
| 2026-11-21 | Testing (Q1) | `test_serve` gains a read error that ends the connection (a peer that closes with the helper's packet unread), `test_helper_connection` checks the timer re-armed by an early `OnTimer` for what is left of the second and of the 100 ms, and `test_paths` gains a two-rule list with an entry past its count, a file as the second rule, descriptor 0 as the ruleset, and a kernel whose Landlock call fails with `ENOSYS` or `EPERM` (a seccomp filter in the child); `nothing_changed` compares `no_new_privs` with its value at the start, since the audit's read-only container sets it before the test runs. Two `sandbox/sys/paths.c` mutants of `abi < 0` (ground (d)) are listed in `equivalent-mutants.txt`; five others survive at 82.1% of 28 (the probe of bits past the table, which this kernel accepts none of, and a descriptor 0 in `kernel_takes`). Mull at this head: `test_serve` 100.0% of 9, `test_helper_connection` 100.0% of 12 | audit on 949868f: `test_serve` 77.7%, `test_helper_connection` 71.4%, and `test_paths`'s warm-up failed |
| 2026-11-21 | Display core `helper_connection`, `device_client`, `process_client`, Device helper `sandbox_folders`, `runtime_folder`, Testing, Gates | `HelperConnection<Iface>::CreateClient` is dropped: each client's `Create` is `Connection::Create(path, clock).transform(...)` with the client's own `new`, as the standard library gives it. `OpenFolderAt` is named in `sandbox_folders`' bullet, as the one folder open `runtime_folder` also uses. The earlier row's `.jscpd.json` ignore list is undone: `.jscpd.json` is master's again, and the clones it kept are removed. The tests share their set-up in headers: the core's client tests in `display-core/sys/helper_scenes.h` (the helper bodies that greet and then do one thing, the fake clock, the reads of what waits), the helpers' service tests in `service_packets.h`, the capability tests in `capability_status.h`, both allow-list tests in `allow_list_checks.h`, and a `WaitForChild` in `child_process.h`; `helper_client.h`, a copy of `socket_client.h`, goes. What stays is marked with `jscpd:ignore-start` and `jscpd:ignore-end` around only the cloned lines, each with its reason: the helpers' `main.cc` and `sys/service.cc` (the `check-lines` budgets count `helper-common` in both helpers, 1,999 and 1,997 of 2,000), and the device helper's `sys/allow_list.h` and `sys/sandbox.cc` against the worker's (each binary keeps its own list, and only its own sandbox file may include the sandbox header). Unattended decision: the options not chosen were sharing those four pairs over the budget or beyond the include rule, and whole-file ignores, which process-identities' design rejects. `test_paths`' two-rule cases share `restrict_two_and_close`, and its descriptor-0 case moves the rule's descriptor above 0 first, so it holds with standard input closed; `test_helper_connection`'s early-timer check for the retry phase is its own case | rebuild-3 project-docs-reviewer 1, cleanliness-reviewer 1 to 5, spec-reviewer 1, architecture-reviewer 1 and 2, test-reviewer 2 and 3, resource-leak-reviewer 1 |
| 2026-12-13 | Components, Init: `src/commands/org.solibre.init/`, Sandbox: `src/commands/org.solibre.sandbox/` and the kernel config, Gates: `scripts/check`, `scripts/audit`, the imports checks | Paths moved by source-layout. | source-layout R14. |
| 2026-12-21 | Sandbox, path rights | `core/paths.c` maps `SANDBOX_PATH_CONNECT` and gains `sandbox_paths_grant`, which `sys/paths.c` uses to mask each rule by the handled set. | pinned-folders R51. |
