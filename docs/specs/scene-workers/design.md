# Design: scene-workers

## Kind of software

Kinds and conventions as in `docs/specs/display-core/design.md` (stamps,
digests, flags files, `<bundle>-<layer>` test kinds, `check-lines.sh` rules,
the audit's Mull, fuzz and edge lint), which this design extends:

- **OS components** (the OS components guide): the seat helper, the display
  core and the scene worker are system services, each a pure core with thin
  edges and one single-threaded event loop; the helper is still the small
  privileged half of the privilege split, and the worker the sandboxed one.
  The test client is a small program of the same shape. Init's display
  supervision extends its C core, steps and sys edges.
- **A code generator** (`tools/protogen/`, Python), scaled to a small tool:
  pure parse, check and render functions, with the file I/O in `__main__`.
- **Build tooling, test tooling and gates:** the generated sources, the new
  programs and archives, the smoke rows, the fuzz harnesses and checks.

## Approach

Every message is defined in `<D>/protocol/*.kdl`. The build runs
`tools.protogen` on each into `build/obj/protogen/protocol/`, giving one
self-contained header and source per interface: plain message structs, one
`std::variant` per sending side, a decoder per receiving side and an encoder
per message. A shared transport (`shared/transport`) moves packets and
descriptors over `SOCK_SEQPACKET`, and `shared/sealed` makes and maps sealed
memfds for the programs other than the helper. The helper, core,
worker and test client all speak through these; the helper's hand-written
decoder goes.

When an app connects, the core makes a socket pair and asks the helper
(`start-worker`) to start `display-worker` with the app connection as fd 3 and
the pair's other end as fd 4; the core keeps a copy of the app connection,
never polled, for a restart. The helper forks, becomes the identity, and
`execveat`s a program descriptor it opened at start. The worker agrees
versions, takes the theme and fonts, binds its reconnect socket, drops into
its seccomp allow-list, then serves its app: a pending and a committed scene
tree per window, drawn with the same `DrawList` and `CpuRenderer` as the core
into two sealed memfd buffers per window, damage only. The core's pure
`DisplayModel` validates each decoded worker message by
[Limits](spec.md#limits), keeps windows, routes input, composites buffers
under themed decorations, and runs the syncs and the watchdog on the clock
the composition gives it.

Decisions, each with what wasn't chosen:

- **The helper's bounding set is empty; its permitted and effective sets
  hold `CAP_SETUID` and `CAP_SETGID`.** A started process must have no
  capability in any set, and only `CAP_SETPCAP` can drop a bounding
  capability, so a child of a helper whose bounding set still held the two
  could never clear them. Dropping a capability from the bounding set leaves
  it permitted, as R15 says. Not chosen: keeping `CAP_SETPCAP` as well.
- **The helper signals as the target's uid, through pidfds.** For `signal`
  it holds a pidfd for each process it started (`pidfd_open` right after
  `fork`, before any reap, so the pid can't be reused), sets only its
  effective uid to the target's, calls `pidfd_send_signal`, and sets it back.
  Its real and saved uids stay 0, so no process of that identity can signal
  it, and the effective set is restored from the permitted one. Not chosen:
  `CAP_KILL` (the user's decision); `kill` by pid, which races pid reuse.
- **Ending an identity's processes reads `/virtual/processes`, after a
  `kill(-1)`.** Each round starts with a short-lived child for each identity:
  it calls `setresuid(sweeper, uid, sweeper)`, the `display-sweeper` uid
  as real and saved id and that identity's as the effective one, which also
  leaves it no capability, and then `kill(-1, SIGKILL)`, and the sweeper
  waits for it, about 1 second (1,000 waits of 1 ms) and in a way that sees a stop; a child that
  is stopped or late is sent `SIGKILL` (init: `kill` on its own unreaped
  child, with `CAP_KILL`; the helper: `SignalAs` on a pidfd it opened right
  after the `fork`, as the sweeper) and reaped, and the round is counted as
  not clear, so the count round never ends the sweep. A process of the
  identity can't signal the child (it is not its real or saved uid, which are
  the sweeper's, and no process runs as the sweeper but such children), so
  it can't stop it. The init child and the helper child share the sweeper's
  real uid, so each one's `kill(-1, SIGKILL)` can end the other: the other's
  parent sees a child ended by a signal and counts the round as not clear, and
  the next round makes a new child. Neither can hang, since only `SIGKILL` is
  ever sent between them. The kernel delivers that signal to
  every process except pid 1 and the sender, with the process list locked,
  and a `fork` that races a fatal signal is aborted, so a process that forks
  and ends its parent in a loop cannot change pid faster than it. What it may
  signal is the kernel's rule: a target whose real or saved uid equals the
  sender's real or effective one, so the processes of that uid, those of
  the sweeper (only these children) and no others (the helper's real and saved uids are 0, and only its effective uid
  changes in `Signal`, which the rule does not read). The groups need no
  change, as only uids count. The count then lists the pids whose
  `status` gives that real uid, opens a pidfd for each, reads the `status`
  again and checks the pidfd is still alive (so the second read was that
  process), then signals it as above. The `State:` line is not
  read: a leader that exited while its threads run shows `Z`, and only the
  pidfd, which is readable once the whole thread group has ended, says a
  process is gone. Init's sweep (R52, R53) judges the same way. It
  repeats every 50 ms, reaping the helper's own children, until none remains
  or 5 seconds pass by `steady_clock` (`CLOCK_MONOTONIC`) from its start, not
  by a count of rounds, which a late child makes long. Not chosen: the `kill(-1)` alone, since `kill(-1, 0)`
  succeeds while any other process exists, so it can't tell when none
  remains; `RLIMIT_NPROC`, which a loop that never holds more than two
  processes passes.
- **`fork`, then `pidfd_open`.** Not chosen: `clone3` with `CLONE_PIDFD`
  through `syscall`, which musl doesn't know about, so the child would run in
  a libc whose state is wrong.
- **The codecs are generated in full, with no hand-written wire runtime.**
  Every check of untrusted bytes then comes from one generator, is fuzzed in
  one place, and stays outside Q4. Not chosen: a reader and writer in
  `shared/`, which would count against Q4 and split the reviewed code in two.
- **The cores take the generated message types.** They are plain values
  that the decoder has already checked. Not chosen: hand-written mirror types
  in each core, which would write each schema out a second time.
- **The drawing code both programs use moves out of `display-core/`:**
  `<D>/drawing/` (the pure types: geometry, colour, roles, theme, glyphs,
  draw list, damage, one text line) and `<D>/render/` and `<D>/text/`, built
  once into `libdisplay-graphics.a`. The core's `"render/…"` and `"text/…"`
  includes stay as they are. Not chosen: `shared/`, which Q4 counts; the
  worker compiling `display-core/`'s folders, whose `core/` and `sys/` clash
  with its own.
- **The core holds a window's pixels through a port it owns.** A `PixelLease`
  keeps a mapping alive, so the pure model owns each buffer's lifetime and the
  edge does the `mmap`. Not chosen: the edge keeping buffers by id beside the
  model, which would give each buffer two owners.
- **The worker draws pixels into the buffers the core composites** (gui.md's
  "pixels now"). Not chosen: sending draw lists to the core.
- **Two buffers per window**, each with its own damage since it was last
  drawn, as the core's screen buffers have. With both held, the worker waits
  for a `release` and holds back its syncs (R30). Not chosen: three buffers.
- **The seat client becomes asynchronous, with each request tagged.** The
  model sends each request with a `SeatPurpose` saying what it is for, and
  gets each `reply` back with that purpose. A pure `SeatQueue` that
  `SeatClient` owns matches replies to requests in send order. libinput's
  `open_restricted` and `close_restricted` still wait for their own reply,
  queued with no purpose, and keep the replies and `ended`s that come before
  it for the loop, which takes them after every input dispatch as after a
  read of the helper socket. Not chosen: a second connection to the helper, which
  display-core R3 refuses; the model keeping its own queue of requests
  beside the client's, which would give their order two owners.
- **Init's leftover sweep is a state of the display supervisor**, a round of
  `SIGKILL`s every 100 ms until none remains or 5 s pass, so init's loop never
  blocks. Not chosen: a 5-second wait inside one step, which would stall the
  shells.
- **A wire format** (the codecs' contract, so it is given here): each packet is
  a `u8` message id, then each field in schema order. Integers are
  little-endian at their width, `bool` is one byte (0 or 1), an `enum` is one
  byte, a `string` is a `u16` byte count then its bytes, and a `list` is a `u16`
  count then each struct's fields. A `memfd` is a `u32` byte count (its `min`
  to its `max`). An `fd` takes no bytes. Descriptors come in field order. There is
  no padding.

## Components

`<D>` is `src/services/org.solibre.display`; `<C>`, `<S>`, `<W>` and `<T>` are its
`display-core/`, `seat-helper/`, `display-worker/` and `test-client/`. All C++
is in `solibre::display`, the generated codecs in
`solibre::display::protocol::<interface>`. Each program compiles with `-I` of
its own folder, of `<D>` and of `build/obj/protogen`, so a file names its own
layers as `"core/…"` and `"sys/…"`, and the rest as `"shared/…"`,
`"drawing/…"`, `"render/…"`, `"text/…"` and `"protocol/<interface>.h"`.

### Schemas: `<D>/protocol/`

- **Job:** R1. `seat.kdl`, `worker.kdl` and `app.kdl`, version 1, with the
  [Interfaces and messages](spec.md#interfaces-and-messages) tables written
  out as `message` nodes, and their ranges and `max`es as properties.

### Generator: `tools/protogen/`

- **Job:** R2, R3, and the generated side of R4, R5 and R7.
- **Depends on:** `tools.kdlnodes` and the standard library.
- **Interface:**
  - `model.py`: frozen dataclasses `Interface` (name, version, max size,
    sides, enums, structs, messages, with `hello` added), `Message` (name,
    id, sender, fields), `Field` (name, `FieldType`, min, max). `FieldType` is
    one of the integer types, `bool`, an enum, a string, a list, an fd or a
    memfd.
  - `schema.py`: `check(nodes: Sequence[RawNode]) -> Interface`, which raises
    `SchemaError(where, problem)` for the first rule of
    [Schema files](spec.md#schema-files) that a node breaks, working through
    the nodes in order.
  - `layout.py`: `largest_size(message)` and `descriptor_count(message)`,
    which `schema.py` checks against the `max-size` and 4 limits.
  - `render.py`: `render_header(interface) -> str` and
    `render_source(interface) -> str`, both deterministic.
  - `__main__.py`: `main(argv) -> int` handles R3's usage, read and parse
    errors. It renders both files before writing either, and writes each
    through `<name>.new` and a rename, only when its bytes differ (R2),
    writing both `.new` files before renaming either.

### Generated codecs: `build/obj/protogen/protocol/<interface>.{h,cc}`

- **Job:** R4, R5's agreement, R7; never committed or edited.
- **Depends on:** the standard library, `shared/unique_fd.h` and
  `shared/transport.h`'s types.
  Now: pinned-folders design: the generated header includes
  `kit/codec_types.h` in place of `shared/transport.h`, and names its
  codec `solibre::<namespace>::protocol::<interface>`.
- **Interface,** per interface:
  - `kMinVersion`, `kMaxVersion`, `kMaxSize`; an `enum class` per enum; a
    struct per struct and per message. In a decoded message an `fd` field
    is a `UniqueFd` and a `memfd` field a `Memfd {UniqueFd fd; std::uint32_t
    bytes;}`. A message with descriptors also gets an outgoing struct,
    `<Message>Out`, whose fields borrow them (`int`, `BorrowedMemfd {int fd;
    std::uint32_t bytes;}`), and `Borrow(const <Message> &)` gives one from a
    decoded message, so a sender never wraps a descriptor it keeps.
  - `using From<Side> = std::variant<Hello, …>` for each side, holding what
    that side may send.
  - `Decode<Side>(Incoming &&) -> std::expected<From<Side>, DecodeError>`,
    one per sending side, applies every rejection of R4 in a fixed order,
    and the descriptors it owns are closed on rejection. `PeekId(bytes) ->
    std::optional<MessageId>` serves R23's skipping.
  - `Encode(const M &) -> std::expected<Outgoing, EncodeError>`, one overload
    per message, which borrows the descriptors and refuses what R4 would
    reject (R7).
  - `Agree(const Hello &) -> std::optional<std::uint16_t>`, the highest
    version both sides speak (R5).

### Shared transport: `<D>/shared/transport.{h,cc}`

- **Job:** R6's mechanics; outside Q4's count.
  Now: pinned-folders design: `Incoming`, `Outgoing`, `DecodeError` and
  `EncodeError` are the service kit's `kit/codec_types.h`, re-exported here
  with `using` declarations.
- **Depends on:** `unique_fd.h`. The `.cc` also uses libc and the kernel's
  headers; the header includes only standard headers.
- **Interface:**
  - `Incoming {std::vector<std::byte> bytes; std::vector<UniqueFd> fds; bool
    truncated; bool other_control;}`, `Outgoing {bytes; std::vector<int>
    fds;}`, `DecodeError {std::string problem;}` and `EncodeError`.
  - `Receive(int fd, std::size_t max_size) -> std::expected<std::optional<Incoming>,
    int>`, where an empty optional means the peer has gone. It uses
    `MSG_CMSG_CLOEXEC`, reads room for 5 descriptors, and sets `truncated`
    from `MSG_TRUNC` or `MSG_CTRUNC`.
  - `Send(int fd, const Outgoing &) -> std::expected<void, int>`, sent with
    `MSG_DONTWAIT | MSG_NOSIGNAL`. `EAGAIN` reaches the caller, which drops
    the message (core, worker to its app), waits (worker to the core) or
    ends the connection (helper).
  - The sockets the sides make, so that no side writes them again, with no
    system type in the header: `BindAt(path, non_blocking)` (a close-on-exec
    socket bound at a path that holds nothing; `ENAMETOOLONG` when the path
    does not fit), `ConnectTo(path)`, `ListenAt(path, umask, backlog)` (a
    non-blocking socket that replaces what is at the path, bound under the
    umask given, which is restored), and `AcceptPeer(listener) ->
    std::expected<std::optional<Peer>, int>` with `Peer {UniqueFd fd;
    std::uint32_t uid; std::int32_t pid;}` from `SO_PEERCRED`, where nothing
    waiting, an interrupted call and an aborted connection are an empty
    optional. The core's app socket and the worker's reconnect socket are
    `ListenAt` with a umask of 0117 and a backlog of 16 and of 1; the helper's
    socket is `BindAt` and the ownership it gives, and `AcceptPeer`; the test
    client connects with `ConnectTo`.

### Shared sealed memory: `<D>/shared/sealed.{h,cc}`

- **Job:** R6's sealed buffers and R28's write seal; outside Q4's count.
  Linked by the core, the worker and the test client, never the helper.
- **Depends on:** as the transport.
- **Interface:** `Mapping` (an RAII `mmap`, empty once moved from),
  `MakeSealed(bytes) -> std::expected<SealedBuffer {UniqueFd, Mapping}, int>`
  (`memfd_create` with `MFD_ALLOW_SEALING | MFD_CLOEXEC`, `ftruncate`, then
  the shrink, grow and seal seals), `SealText(std::string_view) ->
  std::expected<UniqueFd, int>` (written with `write`, unmapped, then the
  shrink, grow, write and seal seals), `MapSealed(int fd, bytes, Access,
  Seals required) -> std::expected<Mapping, std::string>` (R6: the seals
  include `F_SEAL_SHRINK` and `required`, the size is at least `bytes`, and
  it maps exactly `bytes`), and `MapFile(int fd)` for fonts.

### Shared seat facts: `<D>/shared/`

- **Job:** R14's names. `protocol.{h,cc}` is removed (R8, Q2).
- **Interface:** `runtime_layout` gains the [Runtime folder](spec.md#runtime-folder)
  rows for `apps/` and `workers/`, given all three identities' ids. It also
  names `apps/socket`, `workers/` and `core/windows`, and notes which entries
  the helper makes and which the core and worker bind.

### Drawing: `<D>/drawing/`

- **Job:** the pure drawing types both programs share; R25's and R59's
  theme rules.
- **Depends on:** the standard library and `<kdl.h>`.
- **Interface:** moved from `<C>/core/`, unchanged except as said here:
  `geometry`, `colour`, `glyphs`, `draw_list`, `damage`, `roles` and `theme`.
  - `roles` gains the colour and font roles of
    [Decorations](spec.md#decorations).
  - `theme`'s `LoadTheme` adds R59's two rules. `Theme::fonts` keeps its
    sorted names, so a `FontId` (the index of a token there) names a token
    in both programs. `FontFiles(const Theme &) -> std::vector<FontRef>`
    gives the distinct font files in R28's order, the one order the core
    sends the `font`s in and the worker pairs them by.
  - `draw_list` gains `DrawImage {PixelView source; PixelRect dest; clip}`,
    where `PixelView` is a `std::span<const std::uint32_t>` with width, height
    and stride. It draws nearest neighbour, as a row copy when the sizes match.
  - `glyphs`' `TextShaper` shapes by `FontId`.
  - `text_line.h`: `DrawTextLine(DrawList &, const GlyphRun &, box, Align,
    Colour, clip)`, the one-line rule of [Scene nodes](spec.md#scene-nodes)
    and display-core R19, used by the card, the title and text nodes.

### Renderer and text: `<D>/render/`, `<D>/text/`

- **Job:** as in display-core, for both programs; `DrawImage` (R26, R36).
- **Interface:** `CpuRenderer` gains `DrawImage`, with the Q3 rules
  display-core gives. `Fonts::Load(const Theme &, scale, FontSource &) ->
  std::expected<Fonts, FontError>` opens a FreeType memory face for each
  file of `FontFiles` up front (at most 8, R59), so a font FreeType can't
  load is met there, before any frame; only the sized faces are made lazily,
  from faces already open. It reads the files' bytes from a `FontSource`
  port, by their index in `FontFiles`: the core maps the font files it
  opened, and the worker maps the descriptors it was sent. The core prints
  a `FontError` and exits 1 as display-core R17 says; the worker treats it
  as a protocol error of the core's `font`, printing `display-worker: core:
  <problem>` and exiting 1.

### Seat helper: `<S>/`

- **Job:** R8 to R15; Q4.
- **Depends on:** as in display-core, plus `protocol/seat.h` and
  `shared/transport.h`.
- **Interface:**
  - `core/processes.h`: `ProcessOps`, a port that is an `Interface`:
    - `IsConnectedSeqpacket(int fd) -> bool`;
    - `Start(Program, std::span<const int> fds, std::string_view argument) ->
      std::expected<pid_t, int>`, where `Program` is `kWorker` or `kTestClient`;
    - `Signal(pid_t, int sig) -> std::expected<void, int>`;
    - `EndDisplayProcesses() -> bool`, true when some remain.
  - `core/processes.h` also has `class Processes`, for one connection's
    processes. `Handle(const StartWorker &)`, `Handle(const StartApp &)` and
    `Handle(const Signal &)` give a `seat::Reply`, applying R9's checks,
    R9's and R10's limit of 16 and R11's rules, and closing both descriptors
    on every error. `Ended(pid, how) -> std::optional<seat::Ended>` reports
    only pids this connection started (R12).
  - `core/connection.h`: `Connection::Handle` takes `seat::Open` and
    `seat::Close`.
  - `core/seat_session.h`: `SeatSession`, one connection's protocol and
    ordering, owning its `Connection` and `Processes`. It takes each decoded
    `seat::FromCore` (`hello` first, the version agreed through `Agree`,
    R5), each reaped end, and the connection's end or `SIGTERM`. It gives
    the messages to send (the replies, `opened`, R12's `ended`s), whether
    the connection ends (display-core R6), and the ordered actions of R13:
    end the display processes, then take back every device, with the lines
    to print.
  - `sys/process_ops`: `ProcessTable`, the `ProcessOps` implementation. It
    takes the two program descriptors (`O_PATH | O_CLOEXEC`, opened by
    `main.cc` at start) and the identities' ids, and keeps a pidfd for each
    child.
    - `Start` forks. Between `fork` and `execveat(…, AT_EMPTY_PATH)` the child
      makes only async-signal-safe calls, in this order: `setsid`, an empty
      signal mask, moving the given descriptors clear of 3 and 4 and then onto
      them, `umask(022)`, `chdir("/")`, `setgroups(0)`, `setresgid`,
      `setresuid` and `PR_SET_NO_NEW_PRIVS`, with an empty environment. It
      `_exit`s 127 on a failure, which the reaper reports.
    - Before `setsid` the child closes its copy of a close-on-exec pipe's
      write end, then reads one byte from the read end. The parent closes
      the read end once `fork` returns, and writes the byte once
      `pidfd_open` has given the child's pidfd; if that fails, the parent
      closes the write end unwritten, so the child reads end-of-file and
      `_exit`s before it runs anything, and `Start` gives the errno. No
      started process is ever left without a pidfd. `ProcessTable` takes
      its `pidfd_open` call as a seam, so a test can make it fail.
    - `Signal` and the sweep work as [Approach](#approach) says.
    - `Reap()` drains `waitid(WNOHANG)` after the `signalfd` reports
      `SIGCHLD`. It reports `ended` only for a child in the table, and reaps
      any other unreported, such as a gated child whose `Start` gave the
      errno, so the core never hears of a pid it had no `ok` for (R12).
  - `sys/stop`: the `signalfd` takes `SIGCHLD` too.
  - `sys/privileges`: `DropPrivileges` drops every capability from the
    bounding set, clears the ambient set, and keeps `CAP_SETUID` and
    `CAP_SETGID` permitted and effective.
  - `sys/server`: the `poll`, receive, decode, send and `accept` loop. It
    gives `SeatSession` what happens and carries out what it gives,
    accepting again only once its R13 actions are done.
  - `main.cc`: also opens the two programs, at the start, before it drops its
    privileges.

### Display core: `<C>/core/` (pure)

- **Job:** the core's rules of R16 to R20 and R34 to R47.
- **Depends on:** the standard library, `<kdl.h>`, `drawing/`,
  `protocol/seat.h`, `protocol/worker.h` and `shared/unique_fd.h`.
- **Interface:**
  - `pixels.h`: the port the model holds pixels through: `PixelLease`
    (keeps a mapping alive and gives its `PixelView`) and `PixelMapper`
    (`Map(Memfd &&, PixelSize) -> std::expected<std::unique_ptr<PixelLease>,
    std::string>`). `windows.h` and `display_model.h` both include it.
  - `windows.h`: `WindowStack` holds `Window`s, each keyed by its
    `(AppId, window id)`, so a window outlives the worker that made it
    (app, id, title, content box, state, shown `PixelLease`). It does `Place` ([Placement](spec.md#placement)),
    `Raise`, `Focus`, `MoveBy` (keeping at least 32 units of the title bar on
    screen), `Remove`, `At(point) -> Hit` (`{window, part}`, where the part is
    the content box, the close square, the title bar or the border), and
    `BottomToTop()`.
  - `decorations.h`: `FrameGeometry(content box)` (the boxes of
    [Decorations](spec.md#decorations)) and `DrawDecorations(DrawList &,
    const Window &, focused, hovered, const ResolvedTheme &, TextShaper &,
    scale)`.
  - `apps.h`: `AppTable` holds an `AppState` for each app connection, keyed
    by the model's `AppId`, for as long as the core keeps that connection:
    R23's session number (the workers started for it so far), R47's crash
    times, its current `WorkerId`, and the window ids awaiting re-creation
    with their 5-second deadline. The model holds only the `AppId`;
    `WorkerChannels` alone holds the connection's descriptor.
  - `workers.h`: `WorkerTable` holds a `WorkerState` for each live worker,
    keyed by the model's `WorkerId`: its `AppId`, its pid once the helper
    replies, and the windows it has sent. `WorkerState` has:
    - `Check(const worker::FromWorker &) -> std::optional<std::string>`, the
      [Limits](spec.md#limits) rows and R24's `window` and `window-gone` rules;
    - a buffer table (ids, sizes, held or released, each mapped buffer's
      lease, and the lease pending for each window, R37);
    - `SyncClock` for R44 and R45: `AfterSend(now) -> std::optional<serial>`,
      `Synced(serial, now)` and `Deadline()`.
  - `router.h`: `InputRouter` decides where each `InputEvent` goes (R38 to
    R40): to the card, to a worker as a `worker::Pointer`, `Key`, `Focus` or
    `Close`, or to a move or a close click. It keeps no pointer of its own:
    it takes the position `Session` gives, and tracks the grab (a window's,
    or the card's after a press over no window, R38), the content box the
    pointer is in, and the close button's hover.
  - `seat_queue.h`: `SeatPurpose`, what a seat request is for (`std::variant`
    of starting a worker by `WorkerId`, starting the test client by its
    startup entry, and signalling a worker by `WorkerId`), and `SeatQueue`,
    the FIFO of the requests sent: `Sent(std::optional<SeatPurpose>)`, empty
    for libinput's `open` and `close`, and `Answered() ->
    std::optional<SeatPurpose>` for each `reply` or `opened`.
  - `startup.h`: `ReadStartupFile(std::optional<std::string_view>) ->
    std::expected<std::vector<std::string>, std::string>`, and
    `StartupQueue` (R20's next start: after the last first window, or 5 s).
  - `window_record.h`: `WindowRecord::Text(const WindowStack &)`, and when to
    write it (R43), as `FrameStats` decides its writes; its next write joins
    the model's `NextDeadline`.
  - `display_model.h`: `DisplayModel`, which owns the `Session` and is made
    from the theme, a `TextShaper &`, a `PixelMapper &` and a
    `CoreOutput &`. That port has `Send(WorkerId, message)` (a message with no
    descriptor), `SendTheme(WorkerId, ThemeVariant)` (the `theme`, in the variant the card is in, and every `font`),
    `Request(SeatPurpose, const seat::Signal &)`, `StartWorker(AppId,
    WorkerId) -> std::expected<void, int>` (which sends `start-worker` with
    the purpose of starting that worker, over the app's adopted copy, and
    gives the errno when it can't make the channel or the request, which the
    model handles as R18's error reply), `CloseApp(AppId)`, `CloseChannel(WorkerId)` (R19: the model closes a worker's channel when the worker is removed), `Print(line)`,
    `WriteRecord(text) -> bool` (R43) and `Reason(errno)`. It implements
    `FrameSource`. Its handlers are:
    - `OnAppConnection(pid) -> std::optional<AppId>` (R17's limit of 16,
      which the model alone counts, and the new `AppId`, with the peer's
      pid for R47's line; empty when the limit is reached, and the edge then
      closes the connection unread; the uid check is the edge's). It starts
      no worker: the edge gives `WorkerChannels` the connection under that
      `AppId`, then calls `OnAppAdopted(AppId)`, which calls `StartWorker`,
      so no descriptor is staged between them;
    - `OnSeatReply(SeatPurpose, const seat::Reply &)` (R18's error, R20's
      next start, a worker's pid) and `OnEnded(const seat::Ended &)` (R47);
    - `OnWorker(WorkerId, worker::FromWorker, now)` (R34, R35, R37, R41);
    - `OnChannelClosed(WorkerId)`;
    - `OnInput(InputEvent, now)`;
    - `OnTime(now)` (R41, R45, R47's 5 s, R20, R43's write);
    - `NextDeadline()`, the earliest of the syncs', the watchdog's, the
      re-creation deadlines', the startup queue's and the record's, empty
      when nothing is pending (R44, display-core R29);
    - `BuildFrame(buffer)`, the only way to `Session::BuildFrame`, which
      sends the `release`s the frame allows (R37).
  - `frame_pump.h`: `FramePump` is built over a `FrameSource &` (the
    `WantsFrame`, `BuildFrame`, `FrameShown`, `OnTime` and `NextDeadline`
    that `DisplayModel` implements) and the `FrameStats`, instead of a
    `Session &`. `AfterTimer(now)` gives the time to the source first, and
    then gives the next draw as `AfterInput(now)` does, so damage that
    `OnTime` makes (R41, R42, R45, R47) is drawn without another event.
    `PumpStep::timer` is the one next timer, the earlier of the source's
    `NextDeadline` and the stats' write, so the composition only arms it;
    every step carries it, and `AfterWrite(now)` is the step after the frame
    times were written.
  - `session.h`: `Session` keeps the card, the pointer (R15, as now), the
    cursor and the damage. Every motion goes to `Session::MovePointer`
    (one overload for each kind of motion), which applies R15, moves the
    cursor and gives the position; the model gives that position to the
    router, and tells `Session` through `SetCardUnderPointer` whether the
    card is under the pointer, for its button's hover. `DamageUnits` adds a
    rectangle in logical units, rounded out to device pixels and cut to the
    screen, for the rows below. `Session::Handle` takes
    only the button and key events the router gives the card, and reports
    whether the variant changed; the model then sends `variant` to every
    worker and damages every window's decorations. `BuildFrame` takes the
    `WindowStack` and the window whose close button is hovered, and draws the
    card, then each window's `DrawImage` (its `window.background` fill until
    it has a frame) and its decorations from bottom to top, then the cursor
    (R36).
    [Damage](spec.md#damage)'s rows are added through `Session::Damage`.
  - `messages.h`: the core's new lines of [Messages](spec.md#messages).

### Display core: `<C>/sys/` and composition

- **Job:** R16 to R19's descriptors, R35's batching, R43's file.
- **Interface:**
  - `app_socket`: `BindAppSocket(path)`, which removes the old entry and
    binds under `umask(0117)`, so the setgid folder gives group `app` and the
    mode is 0660, giving a listener that is close-on-exec and never waits.
    `AcceptApp(listener, app_uid) -> std::expected<std::optional<
    AppConnection {fd, uid, pid}>, int>` reads the peer's uid and pid from
    `SO_PEERCRED`, and closes a connection from any other uid unread (R17),
    as `AcceptCore` does for the core's own socket.
  - `worker_channels`: `WorkerChannels` is the edge of every worker. It
    implements `CoreOutput` whole and `PixelMapper` over `MapSealed`. It owns
    each app connection (`Adopt`) and each worker's channel, makes the socket
    pair for `StartWorker` (its own end non-blocking and watched by the loop,
    the other end and a `F_DUPFD_CLOEXEC` copy of the app connection given to
    the `HelperRequests` port, the seat client's side of `start-worker`; each
    failure is the errno that becomes R18's error reply, and leaves nothing
    open), and, at each readiness, takes at most 64 packets (R35), decoding
    each and giving it to a `WorkerEvents` (which `DisplayModel` implements:
    `OnWorker`, `OnProtocolError` for a packet the decoder refuses, and
    `OnChannelClosed`). A channel that ends or is refused is closed
    and unwatched at once (R19), so the loop never serves it again.
    A message that can't be encoded or sent at once is dropped (R6). It keeps
    a `ThemeParcel` (`MakeThemeParcel`: the theme's text from `SealText`, the
    scale and the font descriptors, in `FontFiles` order) for `SendTheme`, and
    `RuntimePlaces` for the reconnect sockets and `core/windows`.
  - `seat_client`: the asynchronous client of [Approach](#approach), over
    `protocol/seat.h` and its `SeatQueue`. It implements `HelperRequests`
    (`StartWorker(purpose, app, channel)`, `Signal(purpose, signal)` and
    `StartApp(purpose, title)`, each sending one request without waiting
    and noting its purpose, with the errno of a send that failed) and gives
    the loop each `reply` with the purpose `SeatQueue` matched to it, and each
    `ended`, as events it takes with `TakeEvents()` for `OnSeatReply` and
    `OnEnded`, after reading the socket (`OnReadable` takes every message
    that waits) and after every input dispatch. libinput's `Open` and `Close`
    wait for their own reply (queued with no purpose) and keep the events
    that arrive before it. A reply when no request waits, an `opened` for a
    request of the loop's, or a second `hello` loses the helper. `Connect`
    treats a connection that ends before the helper's `hello` as a refused
    one, within display-core R9's retry (R16); a first message that isn't a
    `hello`, or no common version, is R5's protocol error and ends it at
    once.
  - `loop`: `Unwatch(fd)`, which a handler may call for its own descriptor; the timer is armed at `PumpStep::timer` alone.
  - `locations`: the startup file, `apps/`, `workers/` and `core/windows`.
  - `settings`: `RoundedScale(scale)` and `ScaleUnits(rounded)` (the scale
    in 256ths for `theme`); `files`: `EmptyFolder(dirfd)`; `font_files`:
    `FontFileSet`, which opens each file of `FontFiles(theme)` once, maps it
    and gives the same descriptors to `MakeThemeParcel`; `display.cc` lends
    the mappings to the text layer as a `FontSource` (the layer rule keeps
    `sys/` from including the text layer), in place of its copy of each file.
  - `display.cc`: start-up as before, with the scale rounded to 1/256 once
    for the session, the model and `theme`, and the fonts from `FontFileSet`.
    Then, at the helper's `hello`, it empties `workers/`, binds the app
    socket and reads the startup file (R16, R20): the model starts the test
    clients from it at its next `OnTime`, through `CoreOutput`'s
    `StartTestClient`, and an error reply prints `cannot start the test
    client`. `DisplayModel` is the loop's `FrameSource` and takes input,
    each connection `AcceptApp` gives (one a readiness), the helper's events
    (`SeatClient::TakeEvents`, after each read of the helper's socket and
    after every input dispatch) and the timer; `WorkerChannels` is its
    `CoreOutput` and `PixelMapper`.

### Scene worker: `<W>/`

- **Job:** R21 to R33.
- **Depends on:** `core/` on the standard library, `<kdl.h>`, `drawing/`,
  `protocol/worker.h`, `protocol/app.h` and `shared/unique_fd.h`; `sys/` on
  them, `render/`, `text/`, `shared/transport.h`, libc, the kernel headers and
  `<sandbox.h>`; `main.cc` on `<solibre/paths.h>` and `<solibre/identities.h>`.
- **Interface:**
  - `core/scene_tree.h`: `SceneTrees`, one tree per window with a pending
    copy and a committed copy. `Apply(const app::FromApp &, const
    SurfacePixels & = {}) -> std::expected<void, std::string>` enforces
    [Tree rules](spec.md#tree-rules) and the counts of
    [Limits](spec.md#limits), checking `create-window` against 8192 device
    pixels at the scale `SetScale` gave ([Definitions](spec.md#definitions)).
    A `set-surface`'s pixels come with it as `SurfacePixels`, which `Worker`
    copied out of the app's memfd through `WorkerOutput::MapPixels` after
    `MapSealed`'s checks, so the pure layer never maps a descriptor.
    `Commit() -> CommitResult` gives the windows created and destroyed, and
    each node changed, with its old and new boxes, in logical units: a change
    that moves or re-clips a node gives every node below it too.
  - `core/app_session.h`: `AppSession` keeps R23's state, telling the loop
    whether to skip a packet by its `PeekId`, and checks the version.
  - `core/core_session.h`: `CoreSession`, made over `Worker`'s
    `WorkerOutput &`, the handshake of every core channel, the first and each reconnect: `hello` and version agreement
    (R5), `start` on the first channel alone (R23, R33), then `theme` and
    exactly `fonts` `font`s (R28). It maps `theme`'s memfd through
    `WorkerOutput::MapText` and parses the text with `LoadTheme`, reporting
    a map or parse failure as a protocol error of the core's `theme`. It
    reports a protocol error, or the parsed theme with its font descriptors
    once the last `font` arrives.
  - `core/tokens.h`: `ResolveColour`, `ResolveRadius` and `ResolveFont`
    against a `Theme` and `Variant` ([Tokens](spec.md#tokens), R25).
  - `core/scene_draw.h`: `DrawWindow(DrawList &, const Tree &, const Theme
    &, Variant, TextShaper &, scale)`, which fills `window.background` and then
    draws the nodes in order, with each `box`'s clip. `NodeBounds` gives a
    node's device pixels, `DeviceBounds` those of a box in logical units,
    `BufferSize` the window's buffer, and `ChangeDamage(const ChangedWindow &,
    scale) -> Region` the damage of a commit: each changed node's old and new
    box.
  - `core/regions.h`: `RegionTracker` turns pointer events into region
    events (R29). A `pointer` event's `x` and `y` are points, 1/256 of a
    logical unit (`kPointsPerUnit` in `drawing/geometry.h`): the router
    sends the floor of the position times 256 and the tracker compares
    them with the nodes' boxes in points.
  - `core/window_buffers.h`: two buffer slots per window, each held or
    released, each with a `DamageTracker`. `Pick()` gives a released slot.
  - `core/worker.h`: `Worker`, the coordinator, over a `WorkerOutput` port.
    That port has `ToCore` and `ToApp` (the messages less `buffer`), `Shaper()` (the
    `TextShaper` of the fonts `UseTheme` opened), `MapText(Memfd &&) ->
    std::expected<std::string, std::string>` (R6's checks through
    `MapSealed`, then the bytes copied out), `MapPixels(Memfd &&, width,
    height, stride) -> std::expected<SurfacePixels, std::string>` (the same
    checks, then the rows copied out with no padding), `UseTheme(const Theme &,
    scale, font
    descriptors) -> std::expected<void, std::string>` (the edge's
    `Fonts::Load`), `MakeBuffer(PixelSize) -> std::expected<BufferId, int>`,
    which only makes the buffer, `SendBuffer(BufferId, window)`, which sends
    `buffer` with its memfd on the current core channel, `DropBuffer(BufferId)`,
    which closes its memfd and mapping, `Draw(BufferId, const DrawList &,
    const Region &)` and `Exit(status)`. `Worker` thus decides every
    `buffer` send and its order: after its window's `window`, and before the
    `frame` that names it. It drops a window's buffers when the window goes
    and on R33's rescale, and sends `buffer` again for each it holds after a
    reconnect. It owns a `CoreSession` for each core channel. Its handlers
    are `OnCore(worker::FromCore)` and `OnApp(app::FromApp)`, `OnAppGone()`,
    `OnChannelLost()`, `OnReconnected()` and `Ready()`, true once the first
    channel's theme is in use. It answers each sync once nothing it must
    draw is waiting for a buffer (R30), and does R31's and R33's state.
  - `sys/allow_list.h`: `kAllowList`, a `std::span<const sandbox_rule>` of
    the calls the worker makes once sandboxed; `kArgRules`, a
    `std::span<const sandbox_arg_rule>` whose one rule lets `fcntl` run only
    with `F_GET_SEALS` and `F_ADD_SEALS` (R21); and `kForbidden`, R21's
    classes as `SYS_*` numbers, so a test can check that the first and last
    don't meet.
  - `sys/sandbox`: `EnterSandbox()`: `PR_SET_DUMPABLE` 0, then
    `sandbox_enter_args` with `kAllowList` and `kArgRules`.
  - `sys/reconnect`: `BindReconnect(folder, pid)` unlinks any stale entry,
    then binds under `umask(0117)` (R33). `AcceptCore(display uid)` takes a
    connection only from a peer whose uid is `display`'s.
  - `sys/buffers`: makes each buffer's memfd, mapping and `PixelTarget` with
    `MakeSealed`, encodes its `buffer` only when `SendBuffer` asks and sends
    it through `sys/core_channel`, and closes it on `DropBuffer`;
    `sys/fonts` is a `FontSource` over the sent descriptors, by their index
    in `FontFiles`.
  - `sys/core_channel`: `CoreChannel`, the one sender to the core, which
    `ToCore` and `SendBuffer` both use. It holds the current core channel
    (fd 4, or the accepted reconnect). A send that gives `EAGAIN` waits, with
    `ppoll` on that channel alone, until it is sent (R6). If the channel ends
    before or during a send, `CoreChannel` marks itself lost and returns,
    and drops every later send until the loop gives it the next channel.
    `Lost()` is its one loss state: true from then until the next channel,
    and a lost channel is not `Valid()`. It never calls `Worker`.
  - `sys/loop`: a small `epoll` loop over fd 3, the core channel, the
    reconnect listener and an accepted connection. It has no timer: the
    worker has no deadline of its own. After each `Worker` handler returns,
    it checks `Lost()`. If the channel was lost, it hands `Worker` no more
    of that channel's packets, removes the channel's watch, then has
    `CoreChannel` close it (`TakeLost`), and calls `OnChannelLost()` once,
    so no handler is re-entered from its own port. The loop alone adds and
    removes watches.
  - `sys/output`: `Output`, the `WorkerOutput` over `CoreChannel`, `Buffers`
    and `DescriptorFonts`: it encodes the messages it is given and sends them
    (to the core through `CoreChannel`, to the app without waiting, R6), maps
    the core's text and the app's surface pixels through `MapSealed` and
    copies them out, opens the theme's fonts with `Fonts::Load` and draws a
    buffer's list with `CpuRenderer`. It decides no protocol rule.
  - `sys/driver`: `Driver`, the loop's `LoopHandler`: it decodes each core
    and app packet, skips the app's packets that `Worker` doesn't decode yet
    (R23), gives `Worker` the messages, prints a protocol error as
    `display-worker: core: <problem>` (status 1) or `display-worker: app:
    <problem>` (status 2), stops the loop when `Output` holds an exit status,
    takes a connection on the reconnect listener only from `display`'s uid,
    and feeds the first channel's packets to `Worker` until its theme is in
    use (`Start`).
  - `main.cc`: R21's order: it builds the parts above, has `Driver::Start` feed
    the first channel's packets to `Worker` until `Ready()`, then binds the reconnect socket, enters the
    sandbox and runs the loop; it writes no protocol rule of its own. On an
    error it prints the [Messages](spec.md#messages) line and exits.

### Test client: `<T>/`

- **Job:** R49, R50.
- **Interface:** `core/client.h`: `TitleOf(arguments)` gives the one title or
  nothing for any other count of arguments, an empty title and one over 64
  bytes (R49's usage line, status 2); `Client(title, swatch_fd)`; `Window()`
  gives the messages of [Test client window](spec.md#test-client-window) in
  one transaction, ending with `commit`, as `ClientMessage`s (the app
  interface's messages from the app, with `set-surface` as its `Out` form
  borrowing `swatch_fd`, the descriptor `main.cc` made); and
  `Handle(app::FromWorker)` gives a `ClientStep`: the next transaction (R50),
  or the exit status with the problem to print; the first message it hears
  must be `hello` with a common version (the `heard_` flag), and anything else
  ends it with a problem. `SwatchPixels()` gives the pixels `main.cc` writes
  into the swatch's sealed buffer. `sys/serve`'s `Serve(fd, Client &)` is the
  loop that waits on the one socket, decodes each packet, hands it to `Handle`
  and sends what it gives. `main.cc` only wires: it asks `TitleOf`, connects,
  makes the swatch's sealed buffer and calls `Serve`. Its system calls are
  `sys/connection` (`ConnectTo`, `SendPacket`, `NextMessage`, which wait with
  `poll` where the socket isn't ready) and `sys/console` (`PrintLine`,
  `FailureText`), since the gate allows a system header only in `sys/`. It
  links only the C++ runtime.

### Sandbox for musl: `src/commands/org.solibre.sandbox`

- **Job:** R56. A second archive, `build/obj/sandbox-musl/libsandbox.a`, is
  built from the same sources with the toolchain. The init's build is
  unchanged.
- **Argument rules:** `sandbox.h` gains `struct sandbox_arg_rule {int
  syscall; unsigned arg; size_t count; const unsigned long *values;}` and
  `sandbox_enter_args(rules, count, arg_rules, arg_count)`; `sandbox_enter`
  is that call with no argument rules, so the init's use is unchanged. An
  argument rule's call must also have an allowing rule; the filter
  compares both 32-bit halves of the argument with each value and kills the
  call on no match. `sandbox.h` defines `SANDBOX_MAX_ARG_RULES` 8 and
  `SANDBOX_MAX_ARG_VALUES` 16; `sandbox_filter_build` grows to fit them,
  and R12's checks gain R56's cases.

### Init: `src/commands/org.solibre.init/`

- **Job:** R51 to R54.
- **Interface:**
  - `core/display.c`: `display_next` gives `DISPLAY_END_LEFTOVERS`, with the
    identities to end, before a later start of the core (R52), before a later
    start of the helper, and before `RELEASE_TTY1` (R53). Then
    `display_leftovers(d, all, remaining, now_ms)` records each round, and
    gives `WAIT` 100 ms until none remains or 5 s pass, then whether to print
    R54's line; a round whose scope is wider than the one before (`all`)
    starts the 5 seconds again.
  - `sys/sweep.c`: `sweep_end_uids(const uid_t *, n) -> int`: one
    `kill(-1, SIGKILL)` child for each uid (`sweep_kill_all`, which gives
    whether every child ended by itself within 1 second; one that was
    stopped, late or killed is killed and reaped), then `sweep_end_uids_in`,
    which gives the number still alive after one round of `SIGKILL` over
    `/virtual/processes`, with the pidfd recheck of
    [Approach](#approach); the result is that number, and one more when a
    child was not done. `sweep_kill_all_with` and `sweep_end_uids_with` take
    what the child does, so a test can make it stop or wait. It is the only
    signaller besides `pid1.c`.
  - `steps/display.c`: runs the rounds and prints R54's line.

### Bundle files

- **Job:** R57, R59.
- `themes/solibre.kdl` gains the decoration roles and their tokens.
  `startup.kdl` holds `test-client "Solibre"`. `manifest.kdl` stays the
  placeholder comment it is: its format is designed later, so it names no
  program.

### Build: the Makefile, `scripts/mkdisk.sh`

- **Job:** R2's build, R55 to R58.
- **Interface:**
  - `protogen`: a stamp per schema, `build/obj/protogen/<iface>.stamp`, on the
    schema and `tools/protogen/*.py`. It runs the generator, which leaves
    unchanged outputs alone. The outputs depend on the stamp with an empty
    recipe, so only objects whose `.d` names a header that changed are
    recompiled (R58). Every object of the four programs and their tests
    takes the generated headers as order-only prerequisites, so a clean
    parallel build never compiles before them.
  - `graphics`: `libdisplay-graphics.a` from `drawing/`, `render/` and
    `text/`, linked by `display` and `display-worker`.
  - Stamps `display-worker` (`build/obj/display-worker/`: `<W>`,
    `shared/transport.cc`, `shared/sealed.cc` and the `worker` and `app`
    codecs, linked with the graphics, KDL and musl sandbox archives,
    FreeType, HarfBuzz and libc++) and `test-client` (`<T>`, the two shared
    units, the `app` codec, libc++). `seat-helper` gains the `seat` codec
    and `shared/transport.cc` alone, and `display` gains the `seat` and
    `worker` codecs and the two shared units. `INIT_CPPFLAGS` and the helper gain
    the two command names.
  - Test kinds: `display-drawing`, `display-render` and `display-text` (moved);
    `display-protocol` (the codecs, `shared/transport` and `shared/sealed`); `seat-process`
    (`seat-helper/sys` with real processes, which the audit runs); `worker-core`,
    `worker-sys` and `worker-render`; and `test-client-core`.
  - `update-references` also runs `worker-render/test_worker_render`;
    `update-fuzz-seeds` runs `display-protocol/test_codecs` with
    `WRITE_SEEDS=<folder>` into the committed corpora.
  - `STAGE_EDITION` adds the two programs (R55). `mkdisk.sh`'s main-partition
    map adds `startup.kdl`, and `DISK_INPUTS` adds its source (R57).

### Smoke test: `scripts/smoke-test.sh`, `scripts/smoke-display.sh`

- **Job:** R66, Q3, Q5.
- **Interface:** the first display step also writes the startup file and
  restarts the display, so both windows open. `window_box <title>
  <part>` reads `core/windows` through the serial shell and adds the parts
  of [Test client window](spec.md#test-client-window) and
  [Decorations](spec.md#decorations). Each row of [Smoke test](spec.md#smoke-test)
  is a step function in table order. `frame time` gains the clicks on the top
  window's button. `worker killed` reads the crash line from the kernel
  log through the serial shell, as display-core's `seat restarts` reads
  its line, and checks the entry's timestamp against the uptime read at the
  kill. A step that ends the core or the helper first waits until both
  have run 11 seconds, comparing clock ticks (`uptime * 100 - start >= 1100`)
  by their start times in `/virtual/processes`. The window helpers are
  `smoke::windows`, `smoke::wfield` and `smoke::wpoint` (the part's point,
  where the design said `window_box`) in `scripts/smoke-windows.sh`.

### Gates and tests

- **Job:** [Testing](#testing), [Boundary rules](#boundary-rules), Q1, Q2,
  Q4, Q6.
- **Interface:**
  - `scripts/check`: the new include rules; `seat helper size` at 2,300, over
    `<S>/` and `shared/`, leaving out `shared/transport.{h,cc}` and
    `shared/sealed.{h,cc}` (Q4); the
    pytest, ruff and mypy gates over `tools/protogen/`; and `# No guide` lines
    for `protocol/*.kdl`, `startup.kdl` and the new corpora.
  - `scripts/check-seat-imports.sh`: the allowlist gains exactly `fork`,
    `_exit`, `setsid`, `setgroups`, `setresuid`, `setresgid`, `umask`,
    `chdir`, `dup2`, `fcntl`, `waitid`, `read`, `getdents`, `pipe2`,
    `getpeername` (R9's connected-socket check), `geteuid` (the effective uid
    `Signal` restores), `sigtimedwait` (the gate's pending `SIGPIPE`) and
    `kill` (the sweep's `kill(-1, SIGKILL)` child, R13). No
    memfd or `mmap` call enters, as the helper doesn't link
    `shared/sealed`. `execveat`,
    `pidfd_open` and `pidfd_send_signal` go through `syscall`, which the
    process tests pin. `ptrace` and `exec*` stay forbidden, and `kill` is
    allowed for that one call only: the process tests pin that it is
    `kill(-1, SIGKILL)` after the child's `setresuid`.
  - `scripts/audit`: `fuzz` builds the six harnesses
    `src/services/org.solibre.display/tests/fuzz/fuzz_<iface>_from_<side>.cc` and runs
    each for 60 s from `fuzz/corpus/<harness>/`. Each is a few lines over
    `fuzz_codec.h`, a template that decodes the input with the descriptor
    count its first byte gives, re-encodes what it accepts and compares the
    bytes, and checks that a rejection closed its descriptors (Q2). The audit
    also runs the `seat-process` kind, and Mull and the edge lint cover the new
    C++. The programs that test no source of their own name (the codecs' and the
    shared transport's and sealed memory's) name their subject in the
    Makefile's `TEST_SUBJECT_<program>`: `display-protocol/test_transport` and
    `test_sealed` mutate `shared/transport.cc` and `shared/sealed.cc`,
    `test_codecs` the generated `seat.cc`, `worker.cc` and `app.cc`, and
    `test_generated` the test schema's `all_types.cc`, all under
    `build/obj/protogen/protocol/`; a subject of several sources is joined by
    commas, and `mull_score.py` scores their mutants together. `gcovr.cfg`
    filters the same folder in, so the generated codecs count toward the
    80% branch floor.

### Documents

- **Job:** R60 to R62, R57's filesystem-hierarchy rows and R56's
  process-identities rows, each edited in
  the commit of the part it describes, with change log rows as the spec
  says.

## Boundary types

- **Any side to any side:** one packet in the wire format, with descriptors
  by `SCM_RIGHTS`. It is decoded into generated message structs at once, in
  the receiving program's edge. The peer's uid always comes from
  `SO_PEERCRED`, never from a message.
- **Worker messages into the core's model:** `worker::FromWorker` values. A
  `buffer`'s `Memfd` goes, once `WorkerState::Check` passes it, to
  `PixelMapper`, which gives a `PixelLease` holding a `PixelView`. A
  `DrawImage` borrows that view, and the lease outlives the frame that
  reads it.
- **The core's model to the edge:** `CoreOutput` calls. `WorkerId` and
  `AppId` are the model's own; the pid is only a field, as the helper reports
  it.
- **App messages into the worker:** `app::FromApp`, then `SceneTrees`' own
  node type. Property strings are resolved at drawing time (R25).
- **The worker to its buffers:** `DrawList` and `Region` into a
  `PixelTarget` over the buffer's mapping.
- **The kernel to the helper:** `/virtual/processes` text, read in
  `sys/process_ops` alone; `Processes` sees only pids, statuses and errnos.
- **The schema to the generator:** `RawNode`s into `Interface`, in
  `schema.py`.

## Flows

- **Handoff** (R16 to R18, R9, R21, R23): an app connects, and `Accept`
  checks the uid. `OnAppConnection` checks the count and adds the app to
  `AppTable` under a new `AppId`; when it gives no `AppId`, the edge closes
  the connection unread. The edge adopts the connection under that `AppId`
  and calls `OnAppAdopted`, which calls `StartWorker(app, worker)`. The edge
  makes a socket pair and asks the helper for `start-worker` with the app
  connection and one end, then closes that end. `Processes` checks both
  descriptors, and `ProcessTable::Start` forks and `execveat`s
  `display-worker` with them as fd 3 and fd 4, and the helper replies `ok`
  with the pid, which `OnSeatReply` gives that worker. The core sends
  `hello`, `start`, `theme` and `font`s, which the worker's `CoreSession`
  takes; when the handshake is done the worker sends the app `hello` and
  `session 0` (it reads nothing from the app before its sandbox, which R21
  allows), binds `workers/<pid>` and enters its sandbox. The app answers `hello` and `join 0`, then sends its
  scene, which may have been waiting in the socket since before the worker
  started.
- **Commit to screen** (R24 to R27, R34, R36, R37): `commit` →
  `SceneTrees::Commit` → `window` for new windows → `MakeBuffer` and
  `SendBuffer` for each → `DrawWindow` → render into the slot `Pick()` gives, clipped to
  its damage → `frame`. The core checks it and adds the damage. The
  buffer's lease, mapped at its `buffer` ([Boundary types](#boundary-types)),
  stays in its worker's buffer table, which marks it pending for its window
  and releases any earlier pending one then. The next `BuildFrame`, or the
  `frame` itself when none of its damage is on screen, moves the pending
  lease into the window as its shown lease. The window's previous lease goes
  back to its worker's table with `release` while that worker lives, and is
  dropped if it doesn't (R37).
- **Input** (R38 to R40, R29): the libinput event goes to
  `DisplayModel::OnInput`. A motion moves `Session`'s pointer first. Then
  `InputRouter`, given the position, sends the event to the
  card, to a worker (`pointer`, `key`, `focus` or `close`), or to a move. In
  the worker, `RegionTracker` turns it into a `region` for the app. The app
  commits, and the frame follows.
- **Theme switch** (R28): the card's button changes the variant, which
  `Session::Handle` reports. The model sends `variant` to every worker, which
  redraws every window in full, and redraws the decorations.
- **Watchdog** (R44 to R46): a send through `CoreOutput` makes `SyncClock`
  send `sync`. The opening messages (`hello`, `start`, then `SendTheme`'s)
  are one send for `SyncClock`, its sync after the last `font`; `focus` and
  every later message go through it too. `OnTime` at the deadline marks the
  windows unresponsive. At 3
  s more, the model requests `signal SIGKILL`; the channel closes, and the
  helper sends `ended`, which `OnEnded` turns into R47's crash.
- **Crash and restart** (R47, R23, R50): `ended` with a status other than 0
  gives the crash line, keeps the windows' leases, records the crash in the
  app's `AppState`, and in `OnEnded` itself starts a new worker with the
  same app connection and the `AppState`'s next session number; no restart
  time is kept. The app answers
  `session n` with `hello` and `join n`, and creates its window again. The
  model matches it by id within 5 s, keeping its place and stacking.
- **Close** (R40, R41, R31): a click on the close button sends `close`. The
  app removes the window and commits, and the worker sends `window-gone`. If
  the window is still there after 3 s, the model removes it and kills a
  worker left with none.
- **Core ends** (R13, R48): the helper sees its connection end.
  `SeatSession` ends every `display-worker` and `app` process, then takes
  the devices back (R13's order), before its next `accept`. A new core starts the apps again.
- **Display restarts** (R52 to R54): init's loop gets `END_LEFTOVERS`, runs a
  round of `sweep_end_uids`, and waits, then starts the process.
- **Generation** (R2, R3, R58): the schema's stamp runs `protogen`, which
  writes only the outputs that changed, so only their includers recompile.

## State and concurrency

Every program is single-threaded, with one event loop. There are no locks.

- **Helper:** `SeatSession` owns one connection's `Connection` and
  `Processes`. `Processes` owns that connection's started pids and counts.
  `ProcessTable` owns the pidfds and the program descriptors, and closes a
  pidfd when it reaps the child. The descriptors a request carries are owned
  by its decoded message until they reach the child, and the helper closes its
  copies after the fork. Every descriptor the helper holds is close-on-exec,
  so a child gets only fds 0 to 4.
- **Core:** `DisplayModel` owns `WindowStack`, `AppTable`, `WorkerTable`,
  `InputRouter`, `StartupQueue` and `Session`; `FramePump` holds it as its
  `FrameSource`. An `AppState` lives as long as the core's copy of its app
  connection, a `WorkerState` as long as one worker. Each window owns the `PixelLease` it shows,
  and a worker's buffer table owns the rest of its leases. A lease is dropped
  when its buffer is released and replaced, or when its window goes, so a
  window keeps the last frame of a worker that has died. A window's shown
  lease records the `WorkerId` and buffer id it came from, and the window
  keeps no other buffer state. Replacing it sends `release` only when that
  worker is still live, and a crash just drops the dead worker's table, so
  a new worker's buffer ids never meet an old one's. `WorkerChannels`
  owns the channels, the copies of the app connections, the theme memfd and
  the font descriptors. `SeatClient` owns the helper socket and its
  `SeatQueue`.
- **Worker:** `Worker` owns `SceneTrees`, `AppSession`, the current
  `CoreSession`, `RegionTracker` and the `WindowBuffers` states. `sys/buffers` owns each buffer's memfd and
  mapping from `MakeBuffer` to `DropBuffer`, `sys/fonts` the font mappings,
  `CoreChannel` the current core channel, and the loop the other sockets.
  `Fonts`' faces live as long as the theme that made them. A reconnect
  replaces the theme, and the fonts with it.
- **Init:** the display supervisor gains its sweep fields (the identities,
  when the rounds started, when the next is due). It is still a plain struct
  in the loop's frame.

## Errors

- **Generator:** `SchemaError`, and the parser's `KdlInputError`, are caught
  in `main` alone. They print R3's line, and nothing is written.
- **Codecs:** `DecodeError` and `EncodeError` hold the problem text that the
  protocol error lines print. An encode error in our own code is a bug, so
  `assert`s catch it in tests. A program that meets one in use treats it as
  a protocol error of its own side's message, printing it and dropping the
  message.
- **Helper:** request errors are errno replies. A protocol error ends the
  connection (display-core R6), and the `ended` reports carry the children's
  statuses. Only `main.cc` and `server` print, the latter the lines
  `SeatSession` gives, R13's among them.
- **Core:** a worker's protocol error comes from `Check`, a decoder or
  `PixelMapper`. The model prints `worker <pid>: <problem>` through `Print`
  and requests `SIGKILL`. Edge failures on a worker's channel close it
  (R47). Only `display.cc` and `main.cc` turn start-up errors into exit
  statuses, as before.
- **Worker:** `Worker` gives `Exit(2)` with the `app:` line, or `Exit(1)`
  with the `core:` line. The edges give errnos, and `main.cc` prints
  `<what failed>: <strerror>` and exits 1. A call off the allow-list kills
  the process (`SIGSYS`), which the core sees as a crash.
- **Test client:** `test-client: <problem>` and exit 1, or exit 2 for usage.
- **Init:** negative errnos as now. R54's line goes through `console_say`.

## Dependencies

- None new. The worker uses FreeType, HarfBuzz, libc++, our KDL archive and
  the sandbox archive, built as gui-toolchain and process-identities build
  them; the fuzzing uses libFuzzer, ASan and UBSan, as display-core does.
- **Guides:** none beyond the brief's. KDL has no guide, so the schemas and
  startup file are on the scripts' `# No guide` lines (Q6).

## Testing

- **Gate (native, under ASan and UBSan, and again for coverage):**
  - Python, `tools/protogen/tests/`: every problem and rule of R3 (one case schema
    for each), the usage and read errors, that nothing is written on a
    failure, that outputs aren't rewritten unchanged, and the renderer's
    output for a schema with every field type (compiled by the C++ test
    below), with mutmut and the imports test.
  - `display-protocol`: `test_generated` covers every R4 rejection and R7
    refusal for each field type, over `src/services/org.solibre.display/tests/protocol/all-types.kdl`,
    generated by the build. `test_codecs` covers each interface's ranges, its
    descriptor counts and its round trips over real socket pairs, including
    truncated packets and stray control data, and that each `Out` struct
    encodes as its decoded message. `test_transport` covers `EAGAIN`, and
    `test_sealed` sealed and unsealed memfds, short memfds, `SealText`'s
    write seal and a `Mapping` moved from.
  - `seat-core`: `test_processes` checks R9 to R12 against a fake
    `ProcessOps`, including the limit of 16, `ESRCH` and `EINVAL`, closing
    both descriptors on every error, and that `ended` goes only to the
    connection that started the process. `test_seat_session` checks the
    `hello` exchange and version agreement, the dispatch, the `ended`s and
    R13's order, against fake ports.
  - `display-core`: one test each for `windows`, `decorations`, `router`,
    `apps`, `workers` (every Limits row, `SyncClock`), `seat_queue`
    (purposes matched in order around libinput's own requests), `startup`,
    `window_record`, `frame_pump` (the one next timer) and
    `display_model`, the last against a fake `CoreOutput`, a fake
    `PixelMapper` and a fake clock (R17's 17th connection refused, R34 to
    R47).
  - `display-sys`: `test_app_socket` (the test's uid as `app`, another uid
    refused), `test_worker_channels` (64 messages per
    turn, drops on `EAGAIN`) and `test_seat_client` (replies interleaved with
    `ended`).
  - `worker-core`: `test_scene_tree`, `test_app_session`,
    `test_core_session` (the handshake's protocol errors, a `theme` that
    fails to map or parse, R28's fonts count, no `start` on a reconnect), `test_tokens`, `test_regions`,
    `test_window_buffers` and `test_worker` (R30's order, R31, R33's rescale
    and resent `buffer`s, every buffer dropped when its window goes),
    against a fake `WorkerOutput`.
  - `worker-sys`: `test_allow_list` checks that `kAllowList` and `kForbidden`
    don't meet, that `ioctl` is absent, and that `kArgRules` keeps within
    R56's limits and each of its calls has an `err` 0 rule in `kAllowList`;
    `test_core_channel` checks, over a socket pair, that a send to a full
    channel waits until the peer reads, and that a peer closing during the
    wait marks the channel lost and drops the later sends, with the loop
    calling `OnChannelLost()` once, after the handler that sent has
    returned, handing `Worker` none of the lost channel's queued packets,
    and removing its watch before it is closed; `test_reconnect` covers the peer
    check and stale entries, and `test_sandboxed` (kind `worker-sandboxed`, the
    same layers, built without the sanitizers and linked with `-z now`) is the
    spike's sandboxed session, which also checks that `fcntl` with
    `F_SETOWN`, `F_SETSIG` or `F_SETFL` dies with `SIGSYS`.
  - The sandbox's own tests gain the argument rules: a listed value runs,
    any other is killed, and each bad list R12 refuses.
  - `worker-render` and `display-render`: the [Reference cases](spec.md#reference-cases),
    and R27's damage frames, which must match full redraws.
  - `test-client-core`, init's `core/test_display` and `steps/test_display`
    with their fakes (R52 to R54), and the bats cases for the new
    `check-lines.sh` rules, the imports, `smoke_test.bats`,
    `make_noop_build.bats` and `edition_image.bats`.
- **Audit:** `seat-process` runs in its container as a non-root uid holding
  only `CAP_SETUID` and `CAP_SETGID`, set as ambient capabilities by the
  audit's launcher. It starts real children and checks each one's `status`,
  descriptors, session, umask, folder and environment. It also covers
  signalling through pidfds and ending the identities' processes, R13
  included, and a `pidfd_open` forced to fail through `ProcessTable`'s
  seam: `Start` gives the errno, and the child exits without running the
  program, leaving no process. The audit also runs `fuzz` (Q2), `component_rebuilds.bats`
  (R58), Mull, the edge lint and the smoke test.
- **Left out of the floor (Q1):** these need root, a real sandbox or QEMU,
  so the smoke rows prove them: `<S>/sys/process_ops.cc`'s child side
  between `fork` and `execveat`, and `EndEveryProcessWith`'s child (`RunSweepChild`) between
  `fork` and `_exit`; `<W>/main.cc` and `<W>/sys/sandbox.cc`;
  `<T>/main.cc`; and `<C>/display.cc`, as before.
- **To prove in the spike** (the three risks first):
  1. **The socket handoff through the helper.** In QEMU, an app's messages
     sent before its worker exists reach that worker intact. The worker runs
     as 101 with no groups, `CapBnd` 0 (the empty bounding set) and only fds
     0 to 4 at its start. A worker killed in the middle of a stream hands
     over to a new one through the core's copy, and `session` skips what the
     old one left. The helper signals through pidfds and its effective uid
     without `CAP_KILL`. R13's sweep over `/virtual/processes` ends every
     process of the two identities and nothing else.
  2. **Seccomp under `display-worker`, still drawing into sealed buffers.**
     `test_sandboxed` forks a worker as a non-root uid, enters `kAllowList`
     and runs a scripted session. The session makes new memfds after the
     sandbox (R33's rescale), loads a reconnect's fonts and draws text with
     lazily sized FreeType faces,
     sends frames with `SCM_RIGHTS`, accepts on its reconnect socket and
     redraws on `variant`, with no `SIGSYS`. The smoke row `worker
     identities` shows `Seccomp: 2`. Every call `kAllowList` holds is one
     the spike saw the worker make.
  3. **The generated decoders under the fuzzer.** The six harnesses link
     the generated sources from `build/obj/protogen` against the native
     libc++, as display-core's `fuzz` does. They reach every message from
     the seeds, and run 60 s each without a leak, a descriptor left open or
     a timeout. The spike records their execution rates, and checks that
     the round-trip oracle finds no message the decoder accepts and the
     encoder refuses.
  - Also: Q4's count (about 1,950 expected: 1,599, less about 140 for
    `protocol.*`, plus about 500 for the process side); whether Mull and
    gcovr reach their floors over the generated codecs; Q3 with the
    windows composited; Q5 with the 13 new steps; the watchdog's times
    against the smoke rows; and the audit launcher's ambient capabilities.

## Traceability

| Id | Components |
| --- | --- |
| R1 | Schemas |
| R2 | Generator, Build (`protogen`) |
| R3 | Generator |
| R4 | Generator, Generated codecs, Gates and tests (`fuzz`) |
| R5 | Generated codecs (`Agree`), Seat helper (`seat_session`), Display core (`seat_client`, `worker_channels`), Scene worker (`core_session`, `app_session`), Test client |
| R6 | Shared transport, Shared sealed memory, Display core (`worker_channels`), Seat helper (`server`), Scene worker (`core_session` `MapText`, `sys/`, `core_channel`) |
| R7 | Generator, Generated codecs |
| R8 | Seat helper (`seat_session`, `server`, `connection`), Shared seat facts (`protocol` removed) |
| R9 | Seat helper (`processes`, `process_ops`) |
| R10 | Seat helper (`processes`, `process_ops`) |
| R11 | Seat helper (`processes`, `process_ops`) |
| R12 | Seat helper (`processes`, `seat_session`, `process_ops`, `stop`) |
| R13 | Seat helper (`seat_session`, `process_ops`, `server`) |
| R14 | Shared seat facts (`runtime_layout`), Seat helper (`runtime_folder`) |
| R15 | Seat helper (`privileges`, `main.cc`, `process_ops`), Gates and tests (`check-seat-imports.sh`) |
| R16 | Display core (`display.cc`, `app_socket`, `locations`) |
| R17 | Display core (`app_socket`, `display_model`, `apps`) |
| R18 | Display core (`display_model`, `seat_queue`, `seat_client`, `worker_channels`) |
| R19 | Display core (`worker_channels`, `workers`, `windows`) |
| R20 | Display core (`startup`, `seat_queue`, `display_model`, `display.cc`) |
| R21 | Scene worker (`main.cc`, `core_session`, `sandbox`, `allow_list`), Sandbox for musl |
| R22 | Scene worker (`main.cc`, `sys/`) |
| R23 | Scene worker (`app_session`, `core_session`, `worker`), Display core (`apps`), Test client |
| R24 | Scene worker (`scene_tree`, `worker`) |
| R25 | Scene worker (`tokens`), Drawing (`theme`) |
| R26 | Scene worker (`scene_draw`, `window_buffers`, `worker`, `buffers`), Drawing, Renderer and text |
| R27 | Scene worker (`scene_tree`, `scene_draw`, `window_buffers`), Gates and tests (`worker-render`) |
| R28 | Display core (`display_model`, `session`, `worker_channels`), Shared sealed memory (`SealText`), Scene worker (`core_session`, `worker`, `fonts`), Drawing (`theme` `FontFiles`), Renderer and text |
| R29 | Scene worker (`regions`) |
| R30 | Scene worker (`worker`) |
| R31 | Scene worker (`worker`) |
| R32 | Scene worker (`scene_tree`, `app_session`) |
| R33 | Scene worker (`reconnect`, `core_session`, `worker`, `buffers`, `core_channel`, `loop`) |
| R34 | Display core (`windows`, `display_model`) |
| R35 | Display core (`workers`, `worker_channels`) |
| R36 | Display core (`session`, `decorations`), Drawing (`draw_list`), Renderer and text |
| R37 | Display core (`display_model`, `workers`, `windows`) |
| R38 | Display core (`router`, `session`, `windows`) |
| R39 | Display core (`router`, `display_model`) |
| R40 | Display core (`router`, `windows`) |
| R41 | Display core (`display_model`) |
| R42 | Display core (`decorations`, `windows`) |
| R43 | Display core (`window_record`, `frame_pump`, `locations`) |
| R44 | Display core (`workers` `SyncClock`, `display_model`, `frame_pump`, `loop`) |
| R45 | Display core (`workers`, `display_model`) |
| R46 | Display core (`worker_channels`, `display_model`) |
| R47 | Display core (`display_model`, `apps`, `workers`, `windows`, `worker_channels`) |
| R48 | Seat helper (`seat_session`, `server`), Display core (`startup`) |
| R49 | Test client |
| R50 | Test client |
| R51 | Init |
| R52 | Init (`core/display.c`, `sys/sweep.c`) |
| R53 | Init (`core/display.c`, `sys/sweep.c`) |
| R54 | Init (`core/display.c`, `steps/display.c`) |
| R55 | Build, Gates and tests (`edition_image.bats`) |
| R56 | Sandbox for musl (argument rules), Build, Documents |
| R57 | Bundle files, Build (`mkdisk.sh`), Documents |
| R58 | Build (`protogen`, stamps), Gates and tests |
| R59 | Drawing (`theme`, `roles`), Bundle files |
| R60 | Documents |
| R61 | Documents |
| R62 | Documents |
| R63 | Bundle files, Display core, Scene worker, Test client |
| R64 | Gates and tests, Testing |
| R65 | Gates and tests (`worker-render`, `display-render`), Build (`update-references`) |
| R66 | Smoke test |
| Q1 | Gates and tests (gcovr, Mull, sanitizers), Testing |
| Q2 | Gates and tests (`fuzz`, corpora), Build (`update-fuzz-seeds`) |
| Q3 | Smoke test, Renderer and text (`DrawImage`), Display core (`session`) |
| Q4 | Gates and tests (`seat helper size`), Seat helper, Shared transport, Shared sealed memory |
| Q5 | Smoke test |
| Q6 | Gates and tests |

## Boundary rules

Each is checked in `scripts/check` by `check-lines.sh`, unless it says
otherwise. display-core's rules stand, and they now apply to the moved
folders under their new paths.

- **Pure layers include only standard headers and their own:**
  `cxx-core-include` covers `<D>/drawing/` and `shared/`. It leaves out
  `unique_fd.h`, `transport.cc` and `sealed.cc`, and `transport.h` and
  `sealed.h` must include only standard headers and `unique_fd.h`.
- **Program cores** (new rule `program-core-include`, over `<C>/core/`,
  `<W>/core/` and `<T>/core/`): an angle include must be a bare standard name
  or `<kdl.h>`, and a quoted include must have no folder or be `drawing/…`,
  `protocol/<interface>.h` or `shared/unique_fd.h`. `seat-core-include` also
  allows `protocol/seat.h`.
- **Each program speaks only its interfaces** (new rule `program-protocol`,
  over each program's whole folder): `<S>/` names only `protocol/seat.h`,
  `<C>/` never `protocol/app.h`, `<W>/` never `protocol/seat.h`, and `<T>/`
  only `protocol/app.h`. The Makefile links each program with only those
  codecs.
- **Generated codecs are pure:** the generator's test checks that the
  rendered includes are only standard headers and those two shared headers.
- **The renderer sees only drawing:** `render-pure-include` over `<D>/render/`
  allows quoted `drawing/` alone. `text-include` and `render-layer-include`
  keep `drawing/` and `<C>/core/` from including `render/` or `text/`.
- **Each program stays in its folder** (`seat-escape`, `display-escape`, and
  the new `worker-escape` and `client-escape`): a quoted include may name only
  that program's `core/` or `sys/`, or `shared/`, `protocol/` and, except
  for the helper and the test client, `drawing/`, `render/` and `text/`.
- **Only the worker's edges see the sandbox:** `<sandbox.h>` appears only
  in `<W>/sys/sandbox.cc` and `<W>/sys/allow_list.*`.
- **System and library headers only in edges:** `cxx-system-include` adds
  `<W>/main.cc` and `<T>/main.cc`.
- **The helper imports only what its job needs** (audit):
  `check-seat-imports.sh`, with the allowlist given above.
- **The helper and the test client link only libc and libc++** (audit):
  `edition_image.bats`, from `NEEDED`.
- **Only `pid1.c` and `sweep.c` signal in init:** `pid1-only` also matches
  `pidfd_send_signal`; it covers the edges' files, and `sweep.c` is not one.
- **The helper stays small** (Q4): `seat helper size`.
- **No path literal:** the opengrep rule covers the new C++.

## Change log

| Date | Components | Change | Why |
| --- | --- | --- | --- |
| 2026-11-15 | Components (Scene worker, Seat helper, Drawing) | The spike merges `CoreSession`, `AppSession` and `RegionTracker` into `Worker`, `SeatSession` into `sys/server`, and compiles `drawing/`, `render/` and `text/` into each program instead of `libdisplay-graphics.a`; `Fonts::Load` takes a `FontBytes` overload for the worker, and `KeyPress` gains `keysym`. | The spike's shortest path. History only: the design never took these, the rebuild follows the design's split, and the departures are the rebuild plan's lessons (spike-1 architecture-reviewer 1). |
| 2026-11-15 | Generator, Build | Both `.new` files are written before either is renamed; objects take the generated headers as order-only prerequisites. | spike-1 bug-reviewer 19 and 7. |
| 2026-11-15 | Generated codecs, Testing (`test_codecs`) | Messages with descriptors get `Out` structs that borrow them, and `Borrow`; `Encode` takes those. | spike-1 architecture-reviewer 3: senders wrapped descriptors they kept in `UniqueFd` and released them by hand. |
| 2026-11-15 | Approach, Shared transport, Shared sealed memory, Display core (`worker_channels` `SealText`), Scene worker (`MapText`'s write seal), Build, Gates and tests, Boundary rules, Testing | Sealed memory moves to `shared/sealed`, which the helper doesn't link; it gains `SealText` and `MapSealed`'s required seals. | spike-1 architecture-reviewer 4 (the helper's imports grew memfd and `mmap` calls), security-reviewer 2 (R28's write seal). |
| 2026-11-15 | Approach (wire format), Sandbox for musl | A memfd's byte count runs from its `min`; the sandbox's argument rule limits are named. | The spec's R4 and R56; spec-5 spec-reviewer 1 and 5. |
| 2026-11-15 | Change log | Rows for the codecs' `Out` and sealed memory name the components they missed; the spike departures row is marked as history. | design-3 architecture-reviewer 6. |
| 2026-11-15 | Seat helper (`process_ops`), Gates and tests | The child waits on a pipe until its pidfd exists; the imports gain `pipe2`. | spike-1 security-reviewer 3, resource-leak-reviewer 2: a failed `pidfd_open` left an untracked worker. |
| 2026-11-15 | Gates and tests (`check-seat-imports.sh`) | The allowlist also names `getpeername`, `geteuid` and `sigtimedwait`, which R9, R11 and the pipe gate call and the first list left out. | found building the imports check against the built helper (2.6). |
| 2026-11-15 | Seat helper (`process_ops`), Testing (audit `seat-process`) | The child closes the pipe's write end before it reads, the parent the read end after `fork`; `pidfd_open` is a seam, and the audit forces it to fail. | design-3 architecture-reviewer 4: a child holding the write end never saw end-of-file. |
| 2026-11-15 | Seat helper (`process_ops` `Reap`) | `Reap()` reports `ended` only for a child in the table and reaps any other unreported. | spike-2 architecture-reviewer 2: the pipe gate relies on this rule, which the design didn't state. |
| 2026-11-16 | Sandbox for musl, Scene worker (`allow_list`), Testing, Documents | The sandbox gains argument rules, and `fcntl` runs only with `F_GET_SEALS` and `F_ADD_SEALS`. | spike-1 security-reviewer 1: `F_SETOWN` with `O_ASYNC` let a worker signal other workers. |
| 2026-11-16 | Scene worker (`allow_list`, `sandbox`), Testing (`test_allow_list`) | `kArgRules` holds the `fcntl` argument rule, and `EnterSandbox` calls `sandbox_enter_args`; the test checks each rule's call has an `err` 0 rule. | design-3 architecture-reviewer 3: `kAllowList` couldn't carry the argument rule. |
| 2026-11-16 | Scene worker (`scene_tree`, `WorkerOutput`) | `Apply` takes a `set-surface`'s pixels as `SurfacePixels`, which `Worker` copies out of the memfd through a new `WorkerOutput::MapPixels(Memfd &&, width, height, stride) -> std::expected<SurfacePixels, std::string>`; the pure tree maps nothing. | Building 3.4: `Apply(const app::FromApp &)` alone gave the pure layer no way to read the app's memfd. |
| 2026-11-16 | Test client (`core/client.h`) | `Client` takes the swatch's descriptor, `Window()` gives the window's messages, and `Handle` gives a `ClientStep`; the messages are `ClientMessage`s, which carry `set-surface` in its borrowed form. | Building 3.6: the pure client must emit `set-surface` without owning a descriptor, and `Client(title)` alone had nowhere to get the descriptor from. |
| 2026-11-16 | Scene worker (`scene_draw`) | `scene_draw.h` also gives `DeviceBounds`, `BufferSize` and `ChangeDamage`, which turn a commit's old and new boxes into the damage `Worker` draws. | Building 3.7: the damage conversion belongs with the drawing it must match (R27), not in `Worker`. |
| 2026-11-16 | Scene worker (`worker_output.h`, `worker.h`) | `WorkerOutput` also has `Shaper()`, which gives `Worker` the shaper of the fonts the edge opened; `ToCore` takes every message less `buffer`; a failed `MakeBuffer` is printed by the edge and then `Worker` calls `Exit(1)`; a `release` of a buffer the core doesn't hold is ignored. | Building 3.8: `DrawWindow` needs a shaper and the port had none; R33 and R6 say nothing of a bad `release`. |
| 2026-11-16 | Build (test kinds), Gates and tests | The `worker-sys` tests link `build/obj/sandbox-native/libsandbox.a`, the sandbox's sources built with the build image's own compiler, and the gate's C++ lint and analysis read `<sandbox.h>` from `src/commands/org.solibre.sandbox`. `EnterSandbox` carries a `cppcheck-suppress` for `unusedFunction`, as `main.cc` is the edge that calls it. | Building 4.1: the target's archive can't link into a native test, and every test of a kind links the whole layer, `sys/sandbox.cc` included. |
| 2026-11-15 | Scene worker (`sys/loop`) | A send to the core waits for the channel with `ppoll`. | The spec's R6; spike-1 spec-reviewer 36. |
| 2026-11-15 | Scene worker (`sys/core_channel`, `sys/buffers`, `sys/loop`), State and concurrency, Testing (`test_core_channel`), Traceability (R6, R33) | `CoreChannel` is the one sender to the core, for `ToCore` and `SendBuffer`; it waits with `ppoll`, marks a channel that ends as lost and drops later sends, and the loop calls `OnChannelLost()` once the handler has returned. | design-3 architecture-reviewer 1: the wait would have re-entered `Worker` from its own port, and the two senders could split R6's rule. |
| 2026-11-15 | Scene worker (`sys/core_channel`, `sys/loop`), Testing (`test_core_channel`) | `Lost()` is `CoreChannel`'s one loss state and a lost channel isn't `Valid()`; the loop stops reading a lost channel and removes its watch before `TakeLost` closes it, and alone adds and removes watches. | spike-2 architecture-reviewer 1: `Valid()` stayed true while lost, and the watch went only as a side effect of the close. |
| 2026-11-16 | Scene worker (`sys/loop`, `sys/core_channel`) | `Loop` gives each event to a `LoopHandler` (a core packet, an app packet, the app's end, the channel's loss, a connection on the reconnect listener, and the reconnect) so the worker's driver, not the loop, decodes and calls `Worker`; `MakeEpoll()` makes the descriptor before the sandbox; the loop keeps a connection from the listener only while the channel is lost (R33) and closes any other at once; `TakeLost()` closes a lost channel once and `Lost()` stays true until the next `Use`. | Building 4.2: the loop must be testable without a `Worker`, and R33 admits a connection only while there is no channel.
| 2026-11-16 | Scene worker (`sys/reconnect`, `sys/fonts`) | `BindReconnect` takes the workers' folder as a path, not a directory descriptor (R22: the worker holds no descriptor of a folder), and the listener is non-blocking; `DescriptorFonts` keeps the descriptors it maps. | Building 4.3. |
| 2026-11-16 | Scene worker (`sys/output`, `sys/driver`), Testing (`worker-sys`) | `Output` implements `WorkerOutput` and `Driver` implements `LoopHandler`, so `main.cc` only composes them; their tests (`test_output`, `test_driver`) run the real parts over socket pairs, and the `worker-sys` kind also links the text and render layers. | Building 4.4: the design gave `main.cc` the composition but named no owner of the `WorkerOutput` port or of the decoding and printing. |
| 2026-11-15 | State and concurrency | A window's shown lease records its worker and buffer id; `release` goes only to a live worker. | spike-1 bug-reviewer 1: after a crash the old and new workers' buffer ids collided. |
| 2026-11-15 | Flows (Commit to screen), Display core (`windows`, `workers`), Traceability (R37) | A `frame`'s lease stays in its worker's buffer table, pending for its window, until `BuildFrame` or an off-screen `frame` moves it into the window as its shown lease; the previous one goes back to its worker's table with `release`, or is dropped. | design-3 architecture-reviewer 2: the flow put the pending lease in the window, giving it two owners. |
| 2026-11-16 | Test client (`sys/connection`, `sys/console`), Scene worker (`sys/process`), Testing | The test client's and the worker's `main.cc` get their system calls from `sys/`: `ConnectTo`, `SendPacket` and `NextMessage`, and `PrintLine` and `FailureText` for the client; `ProcessId`, `PrintLine` and `FailureText` for the worker. The `test-client-sys` kind tests the client's. | Building 4.4 and 4.5: the gate's `c++ system headers only in sys` rule applies to `main.cc`. |
| 2026-11-16 | Build (test kinds), Testing (`worker-sandboxed`) | `test_sandboxed` has a test kind of its own, `worker-sandboxed`: the `worker-sys` layers, built without the sanitizers (the Makefile's `CXX_UNSANITIZED_KINDS`) and linked with `-z now`, so no symbol is resolved after the sandbox. It forks a child that drops to `nobody` when the test runs as root, enters the real `EnterSandbox` and runs the real `Driver` and `Loop`. | Building 4.4: the sanitizers' runtimes make calls the allow-list lacks, and one global flag set built every kind with them. |
| 2026-11-15 | Approach, Display core (`seat_client`, `router`) | `Connect` retries a connection that ends before `hello`; the loop takes queued seat events after input; a card press grabs. | spike-1 spec-reviewer 22, bug-reviewer 9 and 16. |
| 2026-11-16 | Display core (`router`, `input_events`) | `InputRouter::Route(event, position, stack)` returns `ToCard`, `ToWorker` (a window's key and a `Pointer`, `Key`, `Focus` or `Close`) and `Redraw` (a window's frame, in logical units, when a press raised or focused it, a drag moved it or the close button's hover changed); it raises, focuses and moves on the `WindowStack` itself, and `Forget` drops a removed window. `KeyPress` and `KeyRelease` carry the keysym, which replaces `KeyPress::backspace`, and `PointerButton` carries a `Button` (left, right, middle or other), so the libinput edge hands the router what R38 to R40 need. | Building 4.8: the design named the router's decisions, not the shape it returns, and the input events could not carry the keysym on a release or a right or middle button. |
| 2026-11-15 | Flows (Commit to screen, Watchdog) | R37's frames off screen and replaced frames; the opening messages take one sync. | The spec's R37 and Definitions changes; spike-1 spec-reviewer 12 and 30, bug-reviewer 6. |
| 2026-11-16 | Display core (`workers`, `apps`) | `WorkerState` owns its `SyncClock` and gives `Ignores` (a `buffer` or `frame` for a window the core removed, R41) beside `Check`, `OnWindow`, `OnWindowGone`, `RemoveWindow`, `OnBuffer`, `OnFrame` (which gives the earlier pending buffer to release), `TakePending` and `Returned`; `WorkerTable` gives each worker its `WorkerId`. `AppTable` holds the 16-app limit (R17), `NextSession`, `RecordCrash` (the last four times only), and the awaited windows with their 5 s deadlines. | Building 4.9: the design named the tables' contents, not the calls the model makes on them. |
| 2026-11-16 | Display core (`seat_queue`, `startup`) | `SeatPurpose` is a variant of `StartsWorker`, `StartsTestClient` (a startup entry's index) and `SignalsWorker`; `SeatQueue::Waiting()` tells an answer with no request waiting from one for a request sent with no purpose. `StartupQueue::Next(now)` gives the next entry's index and title when its turn has come, `FirstWindowShown()` ends the wait for the one started last, and `NextDeadline()` is the time its 5 seconds end. | Building 5.1: the design named the calls, not their shapes. |
| 2026-11-16 | Display core (`window_record`) | `WindowRecord::Text(stack, pid_of, scale)` is static and takes the worker pids from a `PidOf` function (0 for a worker with none); `Changed()`, `Attempted(now, written)` and `NextWrite(now)` decide the writes as `FrameStats` does, so a change while a write waits never pushes it back. | Building 5.2: the stack holds a `WorkerId`, not a pid, and the model owns the pids. |
| 2026-11-16 | Display core (`frame_pump`, `session`) | `FrameSource` is `WantsFrame`, `BuildFrame(buffer)`, `FrameShown`, `OnTime(now)` and `NextDeadline()`. Every `FramePump` step carries the one next timer, `AfterInput` takes the time, `AfterTimer` gives the time to the source and then the next draw, and `AfterWrite(now)` follows a write of the frame times. `Session` has `MovePointer` for each motion, `SetCardUnderPointer`, `DamageUnits`, a `Handle` that says whether the variant changed, and a `BuildFrame` over the `WindowStack`. | Building 5.3: the design named the calls, not their shapes; `AfterTimer` gives the next draw (spike-1 bug-reviewer 2: damage from `OnTime` waited for another event) and the timer comes from the source (spike-1 architecture-reviewer 1). |
| 2026-11-16 | Display core (`OnAppConnection`, `OnAppAdopted`, `StartWorker`, `app_socket`, `worker_channels`), Flows (Handoff) | The model reserves the `AppId` (keeping the peer's pid), the edge adopts the connection under it, then the model starts the worker; `StartWorker` reports a failure as an errno; `Accept` gives the peer's pid. | spike-1 architecture-reviewer 7 (a staged descriptor), bug-reviewer 13 and resource-leak-reviewer 7 (R18's failures), spec-reviewer 28 (R47's pid). |
| 2026-11-16 | Display core (`display_model`) | `CoreOutput` sends only messages without a descriptor through `Send`, asks the helper to signal through `Request(SeatPurpose, seat::Signal)`, writes the window record through `WriteRecord` and words an errno through `Reason`; it has no `RecordChanged`, as the model decides the record's writes. The model checks a worker's first message and its `hello` with the generated `Agree`, so the core links the worker codec. A worker killed for a protocol error is marked, and its end is R47's crash (5.6). | Building 5.4: the design named the calls, not their shapes. |
| 2026-11-16 | Display core (`worker_channels`, `app_socket`, `loop`, `display_model`) | `AcceptApp(listener, app_uid)` makes the uid check (R17) and gives the peer's pid; `BindAppSocket` takes the path. `WorkerChannels` implements all of `CoreOutput`, takes the helper through a `HelperRequests` port and the model through `WorkerEvents`, and closes a channel that ends or is refused. `SendTheme` takes the variant (a worker started after a switch must get the variant the card is in), the model closes a removed worker's channel through `CloseChannel` (R19) and takes a refused packet through `OnProtocolError`, and `Unwatch` is built here, not with the composition. | The edge's tests (5.7). |
| 2026-11-16 | Display core (`seat_client`) | `SeatClient` implements `HelperRequests` (`StartWorker`, `Signal` and `StartApp`), keeps each answer as an event with its purpose and each `ended` for `TakeEvents`, and `OnReadable` takes every waiting message. A first message that isn't `hello`, or no common version, ends `Connect` at once with `EPROTO`; only a connection that ends before `hello` is tried again. | spike-2 spec-reviewer 6 (a protocol error is not a retry), and building 5.8. |
| 2026-11-16 | Display core (`display.cc`, `settings`, `files`, `font_files`, `display_model`, `messages`) | The composition is built: `RoundedScale` and `ScaleUnits`, `EmptyFolder`, `FontFileSet` (the core's fonts mapped from the descriptors the workers are given, replacing the text layer's file copy), the model's `SetStartup` and `CoreOutput::StartTestClient`, and the `cannot start the test client` line. | Building 6.1. |
| 2026-11-17 | Display core (`display_model`, `router`) | `OnInput` gives the router and the `WindowStack` the pointer in logical units (the session's pointer is in device pixels, divided by the scale), so a press at a scale other than 1 finds its window. | Running 6.1 in QEMU at the shipped scale of 2: the unit tests ran at scale 1. |
| 2026-11-16 | Display core (`display_model`, `router`) | `OnInput` applies a motion to the `Session` first, tells it whether the card is under the pointer, then hands the router's events on: a `ToCard` key or button goes to `Session::Handle` (a motion was applied already), a `ToWorker` `Close` goes to `CloseWindow` so its 3 seconds are kept, and a `Redraw` is damage. `InputRouter::CloseHovered()` gives the hover `BuildFrame` draws. The model marks the window record by comparing its text with the last marked, so a hover marks nothing. The watchdog marks a worker's windows at its sync's deadline and kills it 3 seconds after that deadline; a `synced` makes the windows responsive again unless the app is gone. | Building 5.5: the design named the handlers, not their order or the record's trigger. |
| 2026-11-15 | Flows (Crash and restart) | The core starts the new worker 3 s after the crash (`AppState` holds the time), as the spec's R47 now says. | As the spec's change log. |
| 2026-11-15 | Flows (Crash and restart) | The 3 s delay is reverted: `OnEnded` starts the new worker at once, and `AppState` keeps no restart time. | The user's answer after the spike, as the spec's change log; spike-1 architecture-reviewer 5, bug-reviewer 8. |
| 2026-11-16 | Display core (`display_model`, `windows`) | `OnEnded` finds the worker by its pid and removes its reconnect socket through `CoreOutput::RemoveReconnectSocket`; a quiet end erases the app, an exit of 0 not caused by the core removes the app's windows and closes its copy, any other end is the crash. `OnChannelClosed` kills a worker without a line (its end is then a crash). A crash marks every window of the app unresponsive and awaited, and a window the new worker creates again takes the worker, title and size and keeps its place, stacking and focus; its first `frame` ends the mark unless the worker is stuck or its app gone. `Window::shown_worker` says whose buffer `shown` is, so `release` and the buffer table are touched only by the worker that owns the buffer. | Building 5.6: R47 and the spike-1 bug-reviewer 1 lesson (the old and new workers' buffer ids collided). |
| 2026-11-17 | Worker core (`regions`), display core (`router`) | `pointer`'s `x` and `y` are points as the spec says: the router sends `floor(position * 256)` from the content box, and `RegionTracker` compares points with boxes in points; `kPointsPerUnit` is in `drawing/geometry.h`. | The core sent whole logical units and the worker read them so, which lost the fraction at fractional scales and did not match R38 and the interface table; found running 6.1. |
| 2026-11-17 | Bundle files (`manifest.kdl`) | `manifest.kdl` names no program: it stays the one-line placeholder comment until its format is designed. | Building 6.1: the file is a placeholder, so the design's claim that it names the two programs had nothing to hang on. |
| 2026-11-17 | Smoke test | `worker killed` reads the kernel log; steps that end the core or helper wait 11 s in clock ticks; the helpers live in `scripts/smoke-windows.sh` and name a part's point, not its box. | The spec's Smoke test changes; spike-1 spec-reviewer 2 and 35; building 6.3. |
| 2026-11-17 | Gates and tests | Mull and gcovr reach the generated codecs: the codecs' tests name them as their Mull subject (`TEST_SUBJECT_<program>`, several sources joined by commas, which `mull_score.py` and the audit's `includePaths` take), `test_transport` and `test_sealed` get `shared/transport.cc` and `sealed.cc`, and `gcovr.cfg` filters `build/obj/protogen/protocol/` in. The spike's open risk about the floors over the codecs is closed. | Building 6.7: the plan's open item (spiker; spike-1 spec-reviewer 8). |
| 2026-11-17 | Shared transport, seat helper, display core (`app_socket`), worker (`reconnect`), test client (`connection`) | The sockets' mechanics move into the shared transport: `BindAt`, `ConnectTo`, `ListenAt`, `Peer` and `AcceptPeer`, which the four programs had each written; the helper's `Accept` and the client's `ConnectTo` go. Q4's count falls by what the helper's `listener.cc` held. | Building 6.7: the audit's duplication check (jscpd) found the four copies. |
| 2026-11-18 | Seat helper (`process_ops`), init (`pid1`) | Both sweeps decide that a process has ended from its pidfd, not from `State: Z`; `ReadStatus` and `read_uid` read the real uid alone, and init's sweep moves from `pid1.c` to `sweep.c` (`sweep_end_uids`, and `sweep_end_uids_in`, which sweeps another processes folder so a native test can run it, and whose Mull subject is its own file). | Rebuild review 1: a leader that exits while its threads run shows `Z` and was skipped, so a process of `app` or `display` outlived R13, R52 and R53. |
| 2026-11-18 | Display core (`DisplayModel`, `WorkerState`, `WindowRecord`, router) | The model's `Process` records go into `WorkerState` (pid, `hello` agreed, app gone, unresponsive, the kill asked), found through `WorkerTable`, as this design says; `WindowRecord::PidOf` takes the window; the router asks for the close button's square on a hover and for a title bar on a focus change; a removed window's held buffers are released. | Rebuild review 1 architecture-reviewer 1, bug-reviewer, spec-reviewer; the spec changes of this date. |
| 2026-11-18 | Flows (handoff) | The worker sends the app `hello` and `session 0` inside the core handshake, before it binds and enters its sandbox. | Rebuild review 1 spec-reviewer: the flow said otherwise from the code. |
| 2026-11-18 | Generator, Testing (fuzz) | The generator's C++ name rules (`camel`, `snake`, the keywords) move to `names.py`, and the schema check claims each name as its C++ spelling beside the names the generated code declares; `Agree` gives the lower of the two highest versions; the helper's path check has a seventh fuzz harness. | Rebuild review 1 bug-reviewer, security-reviewer (protocol): a schema could pass every check and generate code that did not compile, and the check of `open` paths was no longer fuzzed. |
| 2026-11-18 | Init (`core/display.c`, `sys/sweep.c`) | `display_leftovers` takes `all` (a round of wider scope starts the 5 seconds again) and the sweep lives in `sys/sweep.c`, with the R52 and R53 rows. | Rebuild review 2 architecture-reviewer 2: the design's interface and traceability rows named `sys/pid1.c` and no `all`. |
| 2026-11-18 | Seat helper (`process_ops`), Init (`sys/sweep.c`), Gates and tests (`check-seat-imports.sh`) | Each round of both sweeps starts with a child per identity that calls `setresuid` and `kill(-1, SIGKILL)`; the helper's imports gain `kill`. | The user's decision of 2026-11-18 on rebuild review 2 security-reviewer 1: a process that forks and ends its parent in a loop outlived the pidfd sweeps. |
| 2026-11-18 | Test client (`core/client.h`, `sys/serve`) | The test client's argument rule is `TitleOf`, its first-message rule is in `Client::Handle`, and its loop is `Serve` in `sys/serve`; `main.cc` only wires. | Rebuild review 2 architecture-reviewer 1: the design still described the layout before rebuild review 1's fixes. |
| 2026-11-18 | Display core (`display_model`, `workers`) | `Kill` gains `kCrashQuiet`: `EndWorker` marks a worker whose crash kill is under way with it, and `OnEnded` prints the crash's `WorkerEndedMessage` for it and starts no worker. | Rebuild review 3 bug-reviewer 3 (R47): R41's removal had silenced a crash's line. |
| 2026-11-18 | Seat helper (`process_ops`), Init (`sys/sweep.c`), Gates (`pid1-only`) | The kill-all children are `setresuid(sweeper, identity, sweeper)` with the new `display-sweeper` identity; the parents wait with a 1-second deadline that sees a stop, kill a stopped or late child, and count the round as not clear (`sweep_kill_all` and `sweep_end_uids` give `bool` and a count with one more; test seams `sweep_kill_all_with` and `sweep_end_uids_with`). `sys/sweep.c` is named beside `pid1.c` as a signaller. | The user's decision of 2026-11-18 on rebuild review 3 security-reviewer 1, bug-reviewer 1 and 2, and spec-reviewer 1. |
| 2026-11-18 | Seat helper (`process_ops`), Q1 | `EveryoneEnder` gives `bool`; `EndEveryProcessOf(uid)` calls `EndEveryProcessWith(uid, SweepChild)`, which opens a pidfd after the `fork`, waits 1 second for exit or stop, and kills a stopped or late child through `SignalAs` as the sweeper; `KillRound` counts a child not done as one found. Q1's left-out list names the child between `fork` and `_exit`. | The user's decision of 2026-11-18 on rebuild review 3, and spec-reviewer 3. |
| 2026-11-19 | Gates (`seat helper size`) | The limit is 2,300 lines. | The user's decision of 2026-11-19 on Q4. |
| 2026-11-19 | Seat helper (`process_ops`), Init (`sys/sweep.c`) | The kill-all child that cannot take its ids ends with status 1, and only an exit with status 0 is done; the wait is "about 1 second (1,000 waits of 1 ms)". The 2026-11-18 row's `EndEveryProcessOf(uid, child)` and Q1's `EndEveryProcessOf`'s child are `EndEveryProcessOf(uid)` and `EndEveryProcessWith`'s child. | Rebuild review 4 security-reviewer 1, spec-reviewer 1 and 2. |
| 2026-11-19 | Seat helper (`process_ops`) | `EndDisplayProcesses` ends its rounds at a `steady_clock` deadline 5 seconds after it starts, in place of a count of 100 rounds. | Rebuild review 4 bug-reviewer 1. |
| 2026-11-19 | Seat helper (`process_ops`) | `ProcessTable` takes the sweep's time (`kSweepTime`, 5 seconds, by default) as its last constructor argument, as it takes its pidfd opener and ender, so a test of the clock bound runs in under a second. | The audit's Mull warm-up of `test_process_ops` timed out after the clock-bound case took 6 seconds of a run that took 11. |
| 2026-12-13 | Components, Sandbox for musl: `src/commands/org.solibre.sandbox`, Init: `src/commands/org.solibre.init/`, Gates and tests, Testing, Change log | Paths moved by source-layout. | source-layout R14. |
| 2026-12-21 | Generated codecs, Shared transport | The codec types move to the service kit and the namespace is the schema's (pinned-folders R18) | pinned-folders build 1 |
