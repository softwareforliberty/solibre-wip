# Spec: scene-workers

## Summary

The display server gains its per-app scene workers, built to
`docs/architecture/gui.md` ("Layers", "Scene and theme model",
"Isolation, uids and crash survival", "Protocol", "Input and output",
"Language and code"). When an app connects to the core's app-facing
socket, the core has the seat helper start a scene worker as
`display-worker` and hands it the app's connection, so the app never
talks to the core. The worker sets up, drops into a seccomp sandbox, keeps
its app's retained scene tree with atomic commits, resolves theme tokens
against the theme the core sends, and draws the app's windows into shared
memory buffers. The core trusts no worker: it validates every message,
keeps its allocations bounded, composites the windows with damage
tracking, draws themed decorations with a close button, routes input, and
runs a watchdog that marks, kills and restarts a stuck worker while the
window keeps its last frame. Every message is defined in a KDL schema,
from which a generator emits the C++ encoders and decoders, the seat
helper's included. The seat helper gains its process side, and init ends
the display identities' leftover processes when it restarts the display.
A small test client proves the whole path. The users are `toolkit-demo`,
which builds the toolkit on the app interface, M2's crash survival, and
the developer through `make run` and `make smoke-test`.

## Scope

**In scope:**

- `src/services/org.solibre.display/`: the schema (R1), `display-worker`, the test
  client, the helper's process side, and the core's app socket,
  compositing, decorations, input routing and watchdog;
  `tools/protogen/`; the sandbox helper built for musl, with argument
  rules (R56); the init's
  ending of leftover processes (R52 to R54).
- The Makefile, `scripts/check`, `scripts/audit`, the smoke test, the tests
  and references under `tests/`, the README, the shipped theme and startup
  file, and the edits to display-core, filesystem-hierarchy and gui.md that
  R57, R60 and R61 name.

**Out of scope:**

- Layout, line breaking, bidi, font fallback, hover and pressed states,
  scrolling, animations, text editing, bindings, the clipboard, drag and
  drop, the toolkit and the demo app (`toolkit-demo`).
- Shapes and images as scene nodes (only boxes, text, surfaces and regions,
  [Scene nodes](#scene-nodes)); roles and labels are kept, not used.
- Resizing windows, minimising, snapping, tiling and more than one screen.
  Now: toolkit-demo R47 (a resizable window is resized from its edges and
  corners; minimising, snapping, tiling and more than one screen stay out).
- The not-responding timeout for apps (gui.md's open item): an app that
  doesn't answer is only seen when its window's close is forced (R41).
- M2: re-adopting workers after a core crash and reading the state record.
  This task builds only what M2 needs from M1 (R33, R43, R48).
- Loading another theme while running: the variant switch (R28) uses the
  theme loaded at start.
- Starting any app other than the test client (R10).

## Definitions

- **gui.md, process-identities, gui-toolchain, display-core,
  filesystem-hierarchy:** as in display-core; "display-core R8" is its R8.
- **Display bundle, helper, core, runtime folder, helper socket, message,
  logical unit, variant, frame, full frame, partial frame, offline match,
  screen match, display failure, service start:** as display-core defines
  them. **The card:** display-core's
  [scene](../display-core/spec.md#the-scene) less the cursor.
  Now: seat-helper-split R3, R9 (helper: the helper that serves the connection).
- **Worker:** the program `display-worker` in the display bundle, one
  process per app connection. **Test client:** the program `test-client`
  there (R49).
- **App connection:** a connection an app made to the app socket.
  **Core channel:** the connection between the core and one worker.
  **App socket:** `apps/socket` in the runtime folder. **Reconnect
  socket:** a worker's `workers/<pid>` there. Paths in the runtime folder are
  in [Runtime folder](#runtime-folder).
- **Started process:** a process the helper starts, which runs the given
  program with real, effective, saved and filesystem uid and gid of the
  given identity from `config/identities.kdl`, no supplementary groups, no
  capability in any set, `no_new_privs` set, in a session and process group
  of its own with no controlling terminal, an empty environment, working
  folder `/`, umask 022, no blocked or ignored signal, and only the
  descriptors its requirement names besides fds 0 to 2, which are the
  helper's (the kernel log).
  Now: seat-helper-split R9 (the helper is the process helper).
- **End the processes of an identity:** send `SIGKILL` to every process
  whose real uid is that identity's, and wait until none remains, at most 5
  seconds; if some remain then, print the line its requirement gives and
  carry on.
- **Interface:** one schema file's set of messages between two **sides**:
  `seat` (core and helper), `worker` (core and worker) and `app` (app and
  worker).
  Now: seat-helper-split R26 (the `seat` interface is `devices` and `processes`).
- **Protocol error:** a message the receiver's decoder rejects (R4), or a
  valid one that breaks a rule of [Limits](#limits) or a requirement.
  - **In the core, from a worker:** the core prints
    `display-core: worker <pid>: <problem>`, has the helper send the worker
    `SIGKILL`, and handles its end as a crash (R47).
  - **In a worker, from its app:** the worker prints
    `display-worker: app: <problem>` and exits 2; **from the core:**
    `display-worker: core: <problem>` and exits 1.
  - **In the helper:** display-core R6: the connection ends without a reply.
  - **In the test client:** it prints `test-client: <problem>` and exits 1.
  Now: seat-helper-split R3, R9 (In the helper: each helper).
- **Sealed buffer:** a memfd whose seals include `F_SEAL_SHRINK` and whose
  size is at least the bytes the message that carries it says it holds.
- **Window:** a window an app created through its worker. Its **content
  box** is its logical width and height at its position; its **frame** is
  the content box with the title bar above it and a 1-unit border round
  both ([Decorations](#decorations)).
- **Unresponsive:** the state of a window whose worker missed a deadline
  (R45) or crashed (R47), or whose app has gone (R31). The core draws it
  with the unresponsive mark ([Decorations](#decorations)).
- **Sync and deadline:** after the core sends a worker any message other
  than `sync` and `release` while no sync is outstanding to it, it sends
  `sync <n>`. The sync is outstanding until the worker answers
  `synced <n>`; its **deadline** is 1 second after it was sent. When
  `synced <n>` arrives and the core has sent such a message since
  `sync <n>`, it sends the next sync at once. A core channel's opening
  messages, from `hello` to the last `font` (R23, R28, R33), count as one:
  their sync follows the last `font`.
- **Scale and device pixels:** the scale is display-core R25's, rounded to
  the nearest 1/256; the core draws the card and the windows at it and
  sends it in `theme`. A length in device pixels is its logical units
  times the scale, rounded to the nearest pixel, halves up.

## Requirements

### Protocol schema and generator

- **R1:** `src/services/org.solibre.display/protocol/` holds `seat.kdl`,
  `worker.kdl` and `app.kdl`, one interface each, version 1, in the format
  [Schema files](#schema-files) gives, with the messages of
  [Interfaces and messages](#interfaces-and-messages).
  Now: seat-helper-split R26; toolkit-demo R8.
- **R2:** `python -m tools.protogen <schema> <output folder>` writes
  `<interface>.h` and `<interface>.cc` there (hyphens of the interface's
  name written as underscores), C++23 that compiles with
  gui-toolchain's flags, with an encoder and a decoder for every message,
  and replaces each file only when its bytes change. The build runs it into
  `build/obj` for each schema; the output is never committed or edited.
  Now: pinned-folders R18: the codec's `Incoming`, `Outgoing`,
  `DecodeError` and `EncodeError` come from the service kit's
  `kit/codec_types.h`, and the schema's optional `namespace` places the
  codec in `solibre::<namespace>::protocol::<interface>`.
- **R3:** A schema that breaks a rule of [Schema files](#schema-files)
  makes the generator print `<schema>: <where>: <problem>` to stderr, exit
  1 and leave its outputs as they were. A schema that can't be read, or
  isn't valid KDL, prints `<schema>: ` and the strerror or the parser's
  message, the same way. An output it can't write prints
  `<output folder>: <strerror>` and exits 1. Other arguments print
  `usage: python -m tools.protogen <schema> <output folder>` and exit 2.
- **R4:** A generated decoder turns any bytes, with the descriptors that
  came with them, into either one message the other side may send in the
  agreed version, or a rejection naming the problem. It rejects: an unknown
  message id, or one the receiving side sends; a length other than the
  one its fields' encoding gives; an integer or enum outside its field's range; a string that
  isn't UTF-8, holds a NUL or is longer than its `max`; a list longer than
  its `max`; a count of descriptors other than the message's `fd` and
  `memfd` fields; and a message that was truncated or carried control data
  other than descriptors. Every descriptor of a rejected message is closed.
- **R5:** Each side's first message is `hello`, giving the lowest and
  highest version of the interface it speaks. Both then use the highest
  version both speak. Any other first message, or no common version, is a
  protocol error for the receiver, with the problem `no common version` for
  the latter. R23 gives the `app` interface's handshake, which a restart
  repeats, and replaces this first-message rule for what a worker receives
  from its app.
- **R6:** Every connection is a `SOCK_SEQPACKET` Unix socket carrying one
  message per packet, with descriptors passed by `SCM_RIGHTS`. Bulk data
  (the theme's text, window buffers and surface pixels) travels as sealed
  buffers; a receiver that maps a memfd that isn't one treats it as a
  protocol error, and never maps one past the size it checked. The core and
  the helper never wait to send: a message the core can't send to a worker
  at once is dropped (R45 catches a worker that stops reading), and the
  helper ends a connection as display-core R3 says. A worker drops a message
  it can't send to its app at once, and waits until a message to the core
  is sent.
  Now: seat-helper-split R3, R9, R27; toolkit-demo R34, R42, R47, R48 (a
  worker's send to its app reports whether the connection took it, and a
  full connection keeps the newest `edited` of each field, `rows-wanted` of
  each list and `resized` of each window, and one due `ping`, which goes
  first; every other message is dropped as here); desktop R28, R34: a full
  connection also keeps the app's `picked`, `quit`, `settings` and `reopen`
  rather than dropping them: one each of `quit`, `settings` and `reopen`, and
  up to 32 `picked`, in order, a later `picked` or a second of the others
  being dropped.
  Now: spreadsheet R34: a full connection also keeps a grid's events in
  order, up to 4,096, a selection move or a pending text replacing the one
  just before it for the grid, and the newest `cells-set` or `cells-refused`
  of each grid.
  Now: toolkit-polish R44: a full connection also keeps the newest
  `area-caret` of each text area, replacing the one before it.
  Now: file-tracking R46: a full connection keeps the app's input to fields,
  areas and grids in order, up to 1,024 messages, a drag replacing the drag
  kept last of its node.
  Now: canvas-slider R3, R10: it also keeps the presses, drags and releases on
  sliders and pointer areas, in order with the rest: a pointer area's drags up
  to 1,024 of their own, the rest in the 1,024, and the release of a press sent
  or kept even past them.
  Now: steadier-speed-checks R19, R21: a full app connection keeps up to 16
  settle pings, in order, each sent after every message kept before it; the
  worker holds at most 16 settle pings, and a settle past that is covered by
  the newest (steadier-speed-checks R19).
  Now: controls-state-in-app-part-1 R1: a worker sends no `flipped`, `chosen`
  or `divided`; a full connection keeps a flip control's clicks and a
  divider's input, as it does a slider's.
- **R7:** A generated encoder refuses a value its field doesn't allow,
  giving an error instead of a message, so no side sends what R4 rejects.

### Seat helper

- **R8:** The helper's requests and replies are the `seat` interface's.
  display-core R3 to R7 hold for its connection, `open` and `close`, except
  that `start-worker` carries exactly two descriptors.
  Now: seat-helper-split R3, R9, R27.
- **R9:** For `start-worker`, whose descriptors are each a connected
  `AF_UNIX` `SOCK_SEQPACKET` socket, the helper starts the worker as
  `display-worker` (a started process), with the first descriptor, the app
  connection, as fd 3 and the second, the core channel, as fd 4, and
  replies `ok` with its pid. Other descriptors give `EINVAL`, 16 workers
  started and not yet ended on this connection give `EAGAIN`, and a start
  that fails gives its errno; in each case it closes both descriptors. A
  failure in the new process before it runs the program gives `ok`, then
  `ended` with exit status 127.
  Now: seat-helper-split R9 to R13.
- **R10:** For `start-app`, the helper starts the test client as `app` (a
  started process) with its one argument the request's title, and replies
  `ok` with its pid; 16 apps started and not yet ended give `EAGAIN`, a
  start that fails gives its errno, and a failure in the new process before
  it runs the program gives `ok`, then `ended` with exit status 127, as in
  R9. It starts no other program.
  Now: seat-helper-split R9 to R13; toolkit-demo R6 (`start-app` also starts
  the demo, by its `program`).
  Now: desktop R10, R12: `start-app` is `start-test-client`, whose `title` is
  1 to 64 bytes and which has no `program`; the helper starts an app of the
  core's finding through `start-bundle`, and the demo's fixed path goes.
- **R11:** For `signal`, naming a pid that this connection started and the
  helper hasn't yet reported ended, and `SIGTERM` or `SIGKILL`, the helper
  sends that signal to that process and replies `ok`. Another pid gives
  `ESRCH`, another signal `EINVAL`.
  Now: seat-helper-split R9 to R13.
- **R12:** When the helper reaps a process it started, it sends the
  connection one `ended` with the pid and how it ended (its exit status or
  its signal).
  Now: seat-helper-split R9 to R13.
- **R13:** When the connection ends, and on `SIGTERM`, the helper ends the
  processes of `display-worker` and `app`, every one and not only those it
  started, before it accepts another connection or exits, printing
  `seat-helper: display processes remain after 5 seconds` when some
  remain, the 5 seconds measured by the clock from the sweep's start and not
  counted in rounds, since a round can take longer than its pause;
  display-core R7's take-back follows. Before each round of its
  count over `/virtual/processes` it also sends `SIGKILL` to every process
  that either identity may signal, by a short-lived child for each identity:
  the child takes the `display-sweeper` identity's uid as its real and saved
  user id and the identity's as its effective one, which leaves it no
  capability, and calls `kill(-1, SIGKILL)`. The kernel sends that signal to
  every process of the system with the process list locked, so a process that
  forks and ends its parent in a loop, and so changes pid between the
  count's listing and its signal, cannot get past it: a fork that races a
  fatal signal fails. It covers exactly the processes whose real or saved
  user id is the identity's or the sweeper's (the kernel allows a signal
  from a sender whose real or effective user id equals the target's real or
  saved one, and the child, with no capability left, is allowed no other),
  and the sweeper's are only such children: no other process is signalled,
  as R15 says. The helper's own ids stay `0`, so it is not one. No process of
  either identity can signal the child, whose real and saved ids are the
  sweeper's, so none can stop it. The helper waits for the child for about 1 second
  (1,000 waits of 1 ms), in a way that sees a stop. A child that is stopped
  or late it kills through a pidfd it opened after the `fork`, signalling as
  the sweeper as R11 does as an identity, and reaps. A child that cannot
  take its ids ends with status 1. It counts such a child, one that is
  stopped or late, and one ended by a signal (init's own child, whose real
  user id is the sweeper's too, can end it), as one process remaining in that
  round, so the round is not the last and the next one makes a new child; a
  child is done only when it exits with status 0.
  Now: seat-helper-split R9 to R13; "display-core R7's take-back follows" is dropped, since the device helper takes back on its own (R3, R4).
  Now: desktop R11: it also ends the processes of `desktop`, with a short-lived
  child for each of the three identities.
- **R14:** Before it listens, the helper makes the runtime folder entries
  that [Runtime folder](#runtime-folder) gives it, as display-core R2 says,
  and removes everything inside `workers/`.
  Now: seat-helper-split the device helper, which no longer empties `workers/` (R2).
- **R15:** display-core R8 holds, with these changes: the helper starts
  only R9's and R10's processes and R13's short-lived signalling children,
  and signals only as R11 and R13 say, it
  also opens the two programs they run from the display bundle and reads
  `/virtual/processes` to find R13's processes, and after R14 its
  permitted and effective sets hold exactly `CAP_SETUID` and `CAP_SETGID`,
  its bounding, inheritable and ambient sets none.
  Now: seat-helper-split R14.
  Now: desktop R10, R11: the helper also starts what `start-bundle` and
  `start-desktop` name, opens the desktop's program besides those of the
  display bundle, and opens an app's entry as R10 says.

### App socket and handoff

- **R16:** display-core R9's retry also covers a connection to the helper
  that ends before the helper's `hello` arrives (a helper that is ending):
  the core closes it and connects again, within the same 5 seconds. At
  start, once the helper's `hello` arrives, the core removes
  every entry in `workers/` (the helper has ended the old workers, R13),
  replaces whatever is at the app socket's path with its own listening
  socket, with the owner and mode [Runtime folder](#runtime-folder) gives,
  and only then asks for any app (R20).
  Now: seat-helper-split R15 to R17, R21.
- **R17:** The core takes an app connection only from a peer whose uid is
  `app`'s, while it holds fewer than 16; it closes any other at once,
  unread. It never reads from or writes to an app connection.
  Now: desktop R7, R8, Limits: the core also makes the connection of each app
  it starts, which counts in the 16; it takes at most 8 connections from the
  socket, and the desktop's connection is outside the 16.
- **R18:** For each app connection it takes, the core makes a core channel
  and sends `start-worker` with the app connection and the channel's other
  end. An error reply, or a failure to make the channel or the request,
  prints `cannot start a worker`, removes the app's windows and closes the
  app connection. The core keeps its own copy of the app connection, only to
  give a restarted worker (R47), until R47 closes it.
  Now: seat-helper-split R9.
  Now: desktop R7, R11: a connection the core made for a found app or the
  desktop gets its worker the same way, the desktop's apart from the 16.
- **R19:** display-core R13 holds, except that the core also holds the app
  socket, app connections, core channels, and the descriptors workers send
  it, each within [Limits](#limits) and each closed when its window, buffer
  or worker is gone.
- **R20:** At start, after R16, the core starts the test client once for
  each node of [Startup file](#startup-file), in file order, through
  `start-app`, each once the previous one's first window is shown or 5
  seconds after it was started. A missing file starts none. An invalid one
  prints its message and starts none. An error reply prints
  `cannot start the test client`.
  Now: seat-helper-split R9; toolkit-demo R5 (the file's `app` node starts the
  demo the same way, and an error reply for it prints `cannot start the
  demo`).
  Now: desktop R32, R7, R13: the file's nodes are `desktop`, `test-client` and
  `app "<id>"`; the core starts `desktop` through `start-desktop`, a
  `test-client` through `start-test-client` and an `app` through its
  activation (desktop R17), which uses `start-bundle`; an error reply prints
  desktop R13's line.

### Scene worker

- **R21:** Before it reads anything from its app connection, the worker
  agrees a version with the core (R5), receives `start` and the theme
  (R23, R28), binds its reconnect socket (R33), makes itself non-dumpable
  (`PR_SET_DUMPABLE` 0), and enters its sandbox through
  `src/commands/org.solibre.sandbox`. Its allow-list holds no call that opens a
  path, creates a socket other than by accepting on its reconnect socket,
  creates a process or a thread, executes a program,
  connects, binds, traces, signals another process, or reads or writes
  another process's memory, and no `ioctl`; it allows `fcntl` only with
  `F_GET_SEALS` and `F_ADD_SEALS` (R56). Under it, any call off the list
  is killed by the sandbox (process-identities' definition).
- **R22:** A worker opens no file. Besides fds 0 to 2 it holds only its
  app connection, its core channel, its reconnect socket, connections on it
  until it closes them, the memfds it made or was sent, the font files the
  core sent (R28), and the descriptors of its own event loop.
- **R23:** On its first core channel, the core sends the worker `start`
  after `hello`, with `session` the number of workers it started before
  this one for the same app connection (R47), 0 for the first. The worker
  sends its app `hello`, then `session` with that number. The app answers
  each `session` with `hello`, agreeing the version afresh, then at once
  `join` with the same number. Until that `join`, the worker decodes only
  `hello` and `join` and skips every other app message undecoded, closing
  its descriptors; a `hello` or `join` the decoder rejects is a protocol
  error, and a `join` with another number is skipped. The version is the
  one the `hello` just before the matching `join` agrees; a matching
  `join` not just after a `hello` is a protocol error.
- **R24:** The worker keeps one scene tree per window, as
  [Scene nodes](#scene-nodes) says. `create-window`, `destroy-window`,
  `node-add`, the `set-` messages and `node-remove` change a pending copy;
  `commit` makes every pending change of every window visible at once. A
  window never shows a pending change, and a change that breaks a rule of
  [Tree rules](#tree-rules) is a protocol error before any of its
  transaction is shown. The worker sends the core `window` at the commit
  that creates a window and `window-gone` at the one that destroys it.
- **R25:** The worker resolves each colour, radius and font property as
  [Tokens](#tokens) says, against the theme and variant the core last sent.
  Now: toolkit-demo R60 (a role may also name a duration, and the worker
  resolves a font with the theme's `fallback` files).
- **R26:** The worker draws each window's committed tree through the
  renderer interface (display-core R26) into a sealed buffer it shares with
  the core, at the core's scale, opaque, filling the window with
  `window.background` before it draws node 0. After a commit or a variant
  it redraws only what changed, and sends `frame` with the damaged
  rectangles. It draws only into a buffer the core has never held
  or has released (`release`).
- **R27:** A frame the worker draws from damage is an offline match for a
  full redraw of the same tree.
  Now: toolkit-demo R11 (the worker lays each window out, flexbox and text
  included, and resolves it into a frame of device boxes, clips, colours and
  text; the damage is the difference between that frame and the one before,
  so each change of a tree, size, variant or theme damages what it changed).
- **R28:** The core sends each worker `theme`, carrying the theme file's
  text as a sealed buffer also sealed against writes (`F_SEAL_WRITE`; a
  worker treats one without it as a protocol error), the variant, the
  scale and the number of font files, then one `font` with a read-only descriptor of each distinct font
  file the theme's font tokens name, in the order they first name them,
  once after `hello` (and `start`), and `variant` on each switch
  (display-core R22). On `variant`, the worker
  redraws every window in the new variant, whether or not its app sends
  anything or still exists.
  Now: toolkit-demo R60 (the files of the theme's `fallback` nodes follow
  the tokens' files in `font`, and count in `fonts`).
  Now: system-settings R4, R8: `start` carries `theme`, true for a connection
  holding the theme right; `variant` is also sent after each `set-variant`
  of that connection, with `requested` for its own worker.
- **R29:** The worker turns the core's pointer events into region events
  for its app: a left press over a region, the region being the last in tree
  order that holds the point, gives `pressed`; its release gives `released`
  to the same region, then `clicked` when the pointer is over that region
  again. It passes `key`, `focus` and `close` to its app unchanged.
  Now: toolkit-demo R21 (a button sends the same events, and a disabled one
  none; each hit test reads the box as drawn, with its offsets and its
  ancestors' clips); desktop R73 (each `pointer` carries the time of its
  input event, and `clicked` a count of 1 to 255: one more than the last
  `clicked` when it was on the same node and its press came at most 500 ms of
  input time before this one's, else 1; a click by key is 1).
- **R30:** The worker answers each `sync` once it has sent the frames for
  every message before it.
- **R31:** When its app connection ends, the worker sends `app-gone`, keeps
  its windows and their trees, and still answers syncs, variants and
  closes; a `close` then removes the window at once (`window-gone`). With no
  window left and no app, it exits 0.
  Now: toolkit-demo R48, R49 (it sends no more `ping` and no `not-responding`,
  and every behaviour of the windows goes on).
- **R32:** The worker validates every app message by [Limits](#limits); a
  violation is a protocol error.
- **R33:** The worker binds its reconnect socket, removing any stale entry
  at its path first. It takes a connection there only from a peer whose uid
  is `display`'s while it has no core channel; that connection becomes its
  core channel, and starts with `hello` and the theme as at start, with no
  `start`. The worker then treats every buffer as released and, when the
  new theme's scale differs from the last, closes its buffers and makes
  new ones of each window's size at the new scale. It sends, for each
  window, `window`, a `buffer` for each buffer it then holds, and a full
  frame drawn at the new scale, then `app-gone` if its app has gone. It closes any other connection at once. When its core channel ends, it keeps running and waits on its
  reconnect socket.
  Now: canvas-slider R9: on a new core channel the worker also ends every
  press held by a pointer button, Space or Enter, since its release is lost,
  and a press so ended clicks nothing.

### Compositing, decorations and input

- **R34:** When a worker sends `window`, the core places the window
  ([Placement](#placement)), raises it, focuses it, and draws its frame,
  with its content box in `window.background` until its first `frame`.
  Now: desktop R35: a window of the desktop's (`bar`, `dock`, `menu`) is
  placed where the desktop gives, kept on screen, above the normal windows
  and with no frame, and isn't focused unless it is a `menu`; a normal
  window is placed below the desktop's.
- **R35:** The core validates every worker message by [Limits](#limits);
  a violation is a protocol error, which condemns the worker: one line is
  printed, the worker is killed and its channel closed, and nothing it sent
  after is read. It handles at most 64 messages from one
  worker before it serves its other descriptors, so a flooding worker
  doesn't stop the cursor or other windows.
- **R36:** Each frame draws the card, then each window bottom to top, then
  the cursor. A window's content box shows its last `frame`'s buffer, and
  its decorations are drawn as [Decorations](#decorations) says. display-core
  R27 to R30 hold with windows, the changes of [Damage](#damage) included.
  Now: system-settings R9: the frame draws `desktop.background`, opaque, in
  place of the card.
- **R37:** The core reads a buffer only between the `frame` that names it
  and the `release` it sends once the window shows a later `frame`'s buffer,
  and keeps no copy of its pixels. A window shows a `frame`'s
  buffer from the next frame the core draws, or at once when none of the
  `frame`'s damage is on screen. A window the core removes (R41) releases
  the buffers it held, and a `frame` for a removed window is answered by
  `release` of its buffer. A buffer whose `frame` a later one
  replaces before the window shows it is released when the later one
  arrives.
- **R38:** The pointer is over a window when it is in its frame, the
  topmost one. In the content box, the core sends that window's worker
  `pointer` events in points relative to the content box: `enter`,
  `motion` and `leave` with the button `none`, and `press` and `release`
  with the button. The core ignores buttons other than left, right and
  middle. From a press in the content box until the release of every
  button, the window that took the press gets every pointer event,
  wherever the pointer is; from a press over no window, the card does
  likewise. Over no window, the
  pointer drives the card as display-core R21 and R22 say.
  Now: toolkit-demo R20 (a control is `hover` while the pointer is over its
  box and no press that began on another node holds the pointer, so a window
  that took a press keeps the hover to the control pressed).
  Now: system-settings R10: there is no card; a press over no window
  focuses none, closes an open menu and otherwise changes nothing, and the
  pointer over no window is the arrow.
- **R39:** A press over a window raises and focuses it; a press over no
  window leaves no window focused. Key presses and releases go only to the
  focused window's worker, as `key` with the keysym and xkbcommon's text,
  and with no window focused they go to the card (display-core R23). A
  focus change sends `focus` to the workers it concerns.
  Now: desktop R26, R35: a press over a desktop window goes to its worker
  and raises and focuses nothing; while a `menu` window is shown, a press
  outside the desktop's windows or on the `dock` goes to no worker and the
  card, and the desktop is told.
  Now: system-settings R10: with no window focused, a key that desktop R29
  doesn't take goes to no worker.
  Now: toolkit-parts R12, R13: a press over a dialog raises it and its owner
  just below it, and over an owner raises its dialogs with it; a press over a
  panel window raises it within the panel layer, above every normal window.
- **R40:** A left press and release over a window's close button sends its
  worker `close`, each time, the 3 seconds of R41 running from the first; a left press over its title bar elsewhere, then motion,
  moves the window by the pointer's motion until the left release, keeping
  at least 32 logical units of the title bar on screen. Until that release,
  no worker gets pointer events.
  Now: desktop R40: no window's frame is placed, moved or resized above the
  bottom of the menu bar's band, the top 28 units.
- **R41:** A window still there 3 seconds after its `close` was sent is
  removed by the core. Whenever such a removal leaves a worker with no
  window the core holds, or the core holds no window of a worker that has
  sent `app-gone` (R31), the core has the helper send it `SIGKILL` and
  closes its copy of the app connection.
  Now: seat-helper-split R9; desktop R18: the kill applies only to an
  unidentified connection's worker, which a stopped app's connection joins
  once its app has stopped running; a found app's or the desktop's worker
  and connection stay.
- **R42:** The core draws a window's unresponsive mark from R45's missed
  deadline until the `synced`, from R47's crash until the new worker's
  first `frame` for it, and from `app-gone` (R31) until it is removed.
  Now: toolkit-demo R48 (a worker's `not-responding` gives its app's windows
  a mark of their own, from that message until `responding`: the `synced`
  does not end it, and `responding` does not end this one).
- **R43:** The core keeps `core/windows` as [Window record](#window-record)
  says.
  Now: desktop R26, R35: see Window record.

### Watchdog and restarts

- **R44:** The core sends syncs as [Definitions](#definitions) says, and
  arms no timer while no sync is outstanding, so display-core R29 holds.
  Now: toolkit-demo R46, R48 (the worker's `ping` to its app is its own, and
  its 5 seconds run in the worker, not the core, so the core still arms no
  timer for an idle app).
- **R45:** A worker that misses a deadline makes its windows unresponsive
  and prints `worker <pid> is not responding`. If the sync is still
  outstanding 3 seconds later, the core prints
  `worker <pid> missed its frame deadlines; restarting it`, has the helper
  send it `SIGKILL`, and handles its end as a crash (R47).
  Now: seat-helper-split R9.
- **R46:** Neither a stuck nor a crashed worker delays the core: the
  cursor, the card and every other window go on as before.
  Now: system-settings R9: there is no card; the background and every other
  window go on as before.
- **R47:** When a worker's core channel ends before the helper reports
  the worker ended, the core closes its end and has the helper send the
  worker `SIGKILL`, printing nothing. When the helper reports a worker
  ended, the core removes its reconnect socket. A worker R41 killed ends
  with no line and no new worker; a worker whose crash's kill (this
  requirement's channel end, R45's or a protocol error's) was already under
  way when R41 removed its last window still prints that crash's line, and
  starts no new worker. An exit with status 0 removes its
  windows and closes the core's copy of the app connection. Any other end,
  R45's and a protocol error's kills included, is a crash, which
  prints `worker <pid> ended: <how>`: its windows keep their last frames and
  become unresponsive, and the core at once starts a new worker (R18) with
  its copy of the app connection. A window the new worker's app doesn't
  create again with the same id within 5 seconds is removed; one it does
  keeps its place, stacking and focus. A fourth crash within 60 seconds of
  the first of three removes the windows, closes the copy and starts no
  worker, printing `worker for app <pid> keeps failing`, with the pid the
  app connection's peer credentials gave (R17).
  Now: seat-helper-split R20 adds `gone`.
  Now: toolkit-demo R47 (a window the new worker creates again keeps the
  size the core shows, whatever size the worker made it at, and the core
  sends the worker `resize` to it when they differ).
- **R48:** When the core ends, the helper ends every worker and app (R13);
  a new core starts the apps again (R20).
  Now: seat-helper-split R9.

### Test client

- **R49:** The test client takes one argument, its title (1 to 64 bytes);
  other arguments print `usage: test-client <title>` and exit 2. It
  connects to the app socket, agrees a version (R23), creates window 1
  with that title, adds [Test client window](#test-client-window)'s nodes
  and commits them in one transaction.
  Now: toolkit-demo R9 (the test client speaks version 2 of the interface,
  makes its window with `resizable` false and a root of `direction` `none`,
  and answers `ping`).
- **R50:** On `clicked` in its button region it adds 1 to its count and
  commits the new count text and the button's fill together; on a `key`
  press whose text is printable (display-core R23's rule) it appends the
  text, up to 32 code points, and on BackSpace removes the last code point,
  committing the field's text. On `close` it removes its window and exits
  0. It answers each `session` as R23 says, and on one other than 0 it
  creates its window again with its current count and text, in one
  transaction. When its connection ends, it exits 0.
  Now: toolkit-demo R9.

### Init

- **R51:** Init's display supervision holds as display-core R32 to R37 say,
  with R52 to R54 added.
- **R52:** Before each start of the core after its first in the boot, init
  ends the processes of `display`: in each round, `kill(-1, SIGKILL)` from a
  child that has taken `display`'s uid as its effective uid and the
  `display-sweeper` identity's as its real and saved ones, with R13's
  coverage and protection, then the count over `/virtual/processes`. Init
  waits for the child for about 1 second (1,000 waits of 1 ms), and one that
  is stopped, late, ended by a signal or exited with a status other than 0
  (its ids could not be taken) it kills if it is still there, reaps and
  counts as one process remaining in that round, so the round is not the
  last.
  Now: desktop R11: it ends `display`'s alone; `desktop`'s are ended by
  R53's sweeps.
- **R53:** Before each start of the helper after its first in the boot,
  and before it releases `tty1` after a display failure (display-core R35),
  init ends the processes of `display`, `display-worker` and `app`, in each
  round as R52 says, with a child for each of the three.
  Now: seat-helper-split R24.
  Now: desktop R11: the processes of `desktop` too, with a child for each of
  the four.
- **R54:** When R52's or R53's processes remain after 5 seconds, init prints
  `init: display processes remain after 5 seconds` and carries on.

### Build, edition and documents

- **R55:** The edition image gains exactly the entries in
  [Edition layout](#edition-layout); `display-worker` and `test-client`
  meet gui-toolchain R40. `tests/build/edition_image.bats` checks them.
  Now: mutation-scope R36.
- **R56:** `src/commands/org.solibre.sandbox` is also built for musl with the
  toolchain, as a static archive the worker links; the init's build of it
  is unchanged. It gains argument rules: a rule can allow a call only when
  one given argument equals one of the rule's values, and the call with any
  other value is killed by the sandbox. Entering takes at most 8 argument
  rules, each naming an argument from 0 to 5 and holding 1 to 16 values;
  as in R12, it returns `-EINVAL` and changes nothing for more than 8, an
  argument outside 0 to 5, no values or more than 16, two argument rules
  for one call, and an argument rule whose call has no rule with `err` 0.
  The rules compare the words of `seccomp_data.args` at their little-endian
  places, so the header stops a big-endian build with an error.
  process-identities' R10 and R12 say so, each with a change log row
  naming this spec's R56.
- **R57:** `build/solibre.img`'s main partition holds
  `/library/settings/machine/org.solibre.display/startup.kdl`, whose only
  node is `test-client "Solibre"`, a copy of
  `src/services/org.solibre.display/startup.kdl`, as display-core R57 holds
  `display.kdl`; filesystem-hierarchy's R18 and R20 list it, each with a
  change log row naming this spec's R57.
  Now: toolkit-demo R5 (the shipped startup file's only node is `app
  "org.solibre.demo"`).
- **R58:** A no-change build runs no step of the generator, the worker, the
  test client, the helper or the core. Editing a schema regenerates its
  outputs and recompiles only what includes them; editing the worker
  recompiles only it. `make_noop_build.bats`, `component_rebuilds.bats` and
  the audit's `no-change build` check cover them.
  Now: seat-helper-split R28, R29; mutation-scope R36.
- **R59:** display-core's [Theme file](../display-core/spec.md#theme-file)
  rules hold, and every role in [Decorations](#decorations) must appear as
  every role of the scene does. Two rules are added: a file over 64 KiB
  prints `display-core: <file>: too large`, and font tokens naming more
  than 8 distinct files print `too many fonts` with `<where>` the token
  that names the ninth. `themes/solibre.kdl` defines them.
  Now: toolkit-demo R60 (the theme gains the roles, durations and `fallback`
  nodes of that spec's Theme additions; a `fallback`'s file counts among the
  8, and a role may name a duration token).
- **R60:** display-core's spec changes, each with a change log row naming
  this spec's R60: R6, R8, R13 and R54 point to this spec's R8, R15, R19
  and R4; R25 rounds the scale as [Definitions](#definitions) says; its
  Helper requests section gives way to the `seat` interface;
  its Runtime folder table gains this spec's rows; Q2's harness becomes
  this spec's Q2; Q4 follows this spec's Q4; its `display identities` row
  expects R15's capabilities; and its smoke rows run with the startup's
  windows (R66).
- **R61:** gui.md's Protocol section no longer names the helper's decoder
  as an exception; its Open items line on the runtime folder says what
  this task settled; "Isolation, uids and crash survival" says that in M1
  the helper ends the workers and apps when the core ends (R13) and init
  ends the display identities' leftover processes (R52, R53).
- **R62:** The README says `make run` shows the test client's window over
  the card, and its layout section names `src/services/org.solibre.display/protocol/`
  and `tools/protogen/`.
  Now: toolkit-demo R64 (the README says `make run` shows the demo).
  Now: system-settings R24 (the README says how to switch to dark mode with
  System Settings, replacing its card line).
- **R63:** `make run` ends showing the test client's window, titled
  `Solibre`, with its decorations, over the card, with a cursor that
  follows the host pointer (display-core R40); clicking its button counts,
  typing into it shows, and its close button closes it. The smoke test's
  second boot checks the title in the record (`frame time at scale 2`); its
  first boot's `window click`, `key routing` and `window close` rows check
  the click, the typing and the close, for the same test client under the
  titles `One` and `Two`.
  Now: toolkit-demo R63 (`make run` ends showing the demo's window over the
  card, with every behaviour of toolkit-demo's R11 to R58 but R39 and its R72
  to R75).
  Now: system-settings R23: `make run` ends showing the desktop over
  `desktop.background`, with no card.

### Testing

- **R64:** Native tests cover the generator and every generated codec
  (R2 to R7) over socket pairs, the helper's process side (R8 to R15) as a
  non-root uid with only `CAP_SETUID` and `CAP_SETGID` in the audit's
  container, the core's app socket, peer check, connection limit, handoff
  and startup file with its errors (R16 to R20), the worker's tree,
  commits, tokens, regions, syncs and reconnect (R23 to R33), its
  allow-list against R21's list, the core's validation, placement,
  routing, decorations, damage, watchdog and restarts (R34 to R47) against
  fake workers and a fake clock, the test client's arguments and state
  (R49, R50), and the init's R52 to R54 against its fakes.
  Now: seat-helper-split R30.
- **R65:** The gate runs [Reference cases](#reference-cases) natively, each
  an offline match for its committed image; `make update-references`
  rewrites them (display-core R42).
- **R66:** The smoke test's first display step also writes
  [Startup file](#startup-file) with `test-client "One"` then
  `test-client "Two"`, and its other display steps run with both windows.
  It gains the rows in [Smoke test](#smoke-test), after `idle core`, and
  its `frame time` steps, after their clicks on the card's button, also
  click the button of the window on top (`Two`, and `Solibre` in the
  second boot) 10 times, each a press and a release 100 ms apart, 500 ms
  after the previous one, so that window ends focused (R39).
  Now: toolkit-demo R71 (the window on top in the second boot is the demo's,
  and its `frame time` clicks the demo's `Count` button; the demo's rows
  follow).
  Now: desktop R70, Smoke test (the file is `desktop`, `test-client "One"`,
  `test-client "Two"`, so the bar and the dock stand over every first-boot
  screen and its references are taken again; the rows `desktop identity` and
  `user folders` follow `display identities`).
  Now: system-settings R30, Smoke test: the `frame time` steps click System
  Settings' switch in place of the card's button, then `Two`'s button.

## Interfaces

### Runtime folder

display-core's table gains, relative to `/virtual/runtime/machine/`:

| Path | Type | Owner:group | Mode | Made by |
| --- | --- | --- | --- | --- |
| `org.solibre.display/apps/` | folder | `display:app` | 2750 | helper |
| `org.solibre.display/apps/socket` | `SOCK_SEQPACKET` socket | `display:app` | 0660 | core |
| `org.solibre.display/workers/` | folder | `display-worker:display` | 2770 | helper |
| `org.solibre.display/workers/<pid>` | `SOCK_SEQPACKET` socket | `display-worker:display` | 0660 | worker |
| `org.solibre.display/core/windows` | file | `display:display` | 0644 | core |

`app` reaches the app socket through its own gid, with no supplementary
group; `display-worker` and other uids can't search `apps/`.

Now: seat-helper-split Runtime folder.

### Schema files

KDL v2. The one top node is `interface "<name>" version=<n>
max-size=<bytes>` (and, optionally, `namespace="<name>"`, `display` when
absent, which names the C++ namespace `solibre::<namespace>` the codec goes
in; a hyphen is written as an underscore. Now: pinned-folders R18) holding two `side "<name>"` nodes, then any `enum`,
`struct` and `message` nodes:

| Node | Rules |
| --- | --- |
| `enum "<name>" { value "<name>" <n> … }` | 1 to 256 values, numbers 0 to 255, unique |
| `struct "<name>" { field … }` | fields as below, no `fd` or `memfd` |
| `message "<name>" id=<n> from="<side>" { field … }` | `id` 1 to 255, unique; `from` one of the sides; at most 4 `fd` and `memfd` fields, and it always carries exactly one descriptor for each, so none is optional; its largest encoding at most `max-size` |
| `field "<name>" "<type>" …` | types `u8`, `u16`, `u32`, `i32`, `u64`, `bool`; `enum of="<enum>"`; `string max=<bytes>`; `list of="<struct>" max=<n>`; `fd`; `memfd max=<bytes>`. Integers take optional `min` and `max`; strings and lists an optional `min` (default 0), and a memfd one (default 1) on the byte count its message states |

Names match `[a-z][a-z0-9]*(-[a-z0-9]+)*`. Enum, struct and message names
are unique across all three, and value and field names within their enum,
struct or message. The generator adds `hello` (id 0, either side, `min-version`
and `max-version`, `u16`). An error's `<where>` is the offending name, or
`node <n>` as display-core's Theme file counts. Problems: `malformed node`,
`invalid name`, `duplicate`, `unknown type`, `unknown enum`, `unknown
struct`, `unknown side`, `missing max`, `out of range`, `too many
descriptors`, `too large`.

### Interfaces and messages

Now: toolkit-demo R8 (the `app` interface is version 2).
Now: desktop R34, R42 (the `app` and `worker` interfaces are version 3).
Now: toolkit-parts R14 (the `app` interface is version 8 and `worker` version 7:
`window` gains `buttons`, `owner` and the kinds `panel` and `pop-up`; `start`
and `environment` gain `about`; `key` and `region` gain `modifiers`;
`create-window` gains `buttons`, `owner` and, for a `menu`, `items`;
`cursor-shape` gains `pointer`; the messages `open-pop-up`, `pop-up-answer`,
`about`, `open-about`, `undo-text`, `text-break`, `text-step` and
`undo-asked` are new; the versions' other messages stay).
Now: toolkit-showcase (the `app` interface is version 9 and `worker` version
8: the node kinds `choice` and `divider`; `menu-item` gains `checked`;
`set-box` gains `focus-stop` and `report-size`; `key` gains `focus`;
`open-pop-up` gains `beside`; `cursor-shape` gains `across`; the messages
`set-choice`, `chosen`, `set-divider`, `divided`, `set-tooltip`, `scroll-to`
and `box-sized` are new; the versions' other messages stay).
Now: file-tracking Menu protocol (the `app` interface is version 12 and
`worker` version 11, each risen in place: the menu lists cross in batches,
`menu-items`, `menu-items-end`, `focused-menu-items` and
`focused-menu-items-end`, and the heads `set-menu`, `focused-menu`, `menu`,
`open-pop-up` and a menu window's `create-window` carry a `count` in place of
`items`; a submenu item and `create-window`'s `submenu-window` are new; the
Text protocol's messages are new too).
Now: canvas-slider Interfaces (the `app` and `worker` interfaces are version
13, each risen in place: `box-pointer` is new; `set-box` gains
`pointer-buttons`, `keep-drags`, `focusable` and `takes-ring`; `set-scroll`
gains `axes` and `keep-center`; `pointer` and `scroll` gain `modifiers`;
`set-surface`'s `pixels` are optional; sizes run to 32,768 and `grow` to
65,535; the versions' other messages stay).
Now: toolkit-polish App interface (the `app` interface is version 10 and
`worker` version 9, each risen in place, the earlier version's messages not
kept: `item` gains `enabled`, `selection-focus`, `focus-ring` and `overlay`;
`container` gains `border-edges` and `radius-corners`; `set-text` gains
`label-for`; `menu-item` gains `checkable`, and `checked` is allowed in every
menu; the `set-` messages of a button, field, text area, switch, grid, choice
and divider lose their own `enabled`; the message `area-caret` is new, from the
worker).
Now: controls-state-in-app-part-1 R1, R14 (the `app` interface is version 14
and `worker` stays 13: `flipped`, `chosen` and `divided` are gone, as is `seen`
of `set-switch`, `set-choice` and `set-divider`; `region` also names a `switch`
or `choice` node and `box-pointer` a `divider`; `focus-field` gains `within`
and `reveal`).

Now: steadier-speed-checks R19, R21: `worker` version 12: `settle` from core
and `settled` from worker, with no fields (risen in place, its other messages
as they are).

Lengths are in logical units, points in 1/256 logical units, as `i32`.
Windows' and nodes' positions and sizes are lengths; `pointer`'s `x` and
`y` are points. Strings are UTF-8. No message carries more than two
descriptors.

`seat` (sides `core` and `helper`), `max-size` 512. The helper answers each
request with one `reply`, or `opened` for an `open` that succeeds, in
order; `ended` may come between them.

| Message | From | Fields |
| --- | --- | --- |
| `open` | core | `flags`; `path`, 1 to 255 bytes |
| `close` | core | `handle` |
| `start-worker` | core | none; two `fd`s (R9) |
| `start-app` | core | `title`, 1 to 64 bytes |
| `signal` | core | `pid`; `signal`, a signal number from 1 to 64 (R11 refuses all but `SIGTERM` and `SIGKILL`) |
| `reply` | helper | `status` (`ok`, `error`); `value`: a pid, 0 or errno |
| `opened` | helper | `handle`; one `fd` |
| `ended` | helper | `pid`; `exited` and its status, or `killed` and its signal |

`worker` (sides `core` and `worker`), `max-size` 4096:

| Message | From | Fields |
| --- | --- | --- |
| `start` | core | `session` (R23) (Now: desktop R42: and `desktop`, true for the desktop's connection; `bundle`, at most 255 bytes) |
| `screen` | core | Now: desktop R42: `width`, `height`, the screen's size in units, sent after `start` |
| `theme` | core | `text` (`memfd`, at most 64 KiB); `variant`; `scale` (in 1/256); `fonts`, 1 to 8 |
| `font` | core | one `fd`; exactly `fonts` of them follow `theme` (R28) |
| `variant` | core | `variant` |
| `pointer` | core | `window`; `kind` (`enter`, `motion`, `press`, `release`, `leave`); `button` (`none`, `left`, `right`, `middle`); `x`, `y` (Now: desktop R73: and `time`, the input event's time in microseconds) |
| `key` | core | `window`; `keysym`; `text`, at most 32 bytes; `pressed` |
| `focus` | core | `window`; `focused` |
| `close` | core | `window` |
| `sync`, `synced` | core, worker | `serial` |
| `release` | core | `buffer` |
| `window` | worker | `window`; `title`, at most 128 bytes; `width`, `height` (Now: desktop R34, R42: and `kind`, `x`, `y`; the sizes from 1) |
| `window-gone` | worker | `window` |
| `buffer` | worker | `window`; `buffer`, 1 to 2³¹ − 1; `pixels` (`memfd`); `width`, `height` in device pixels; `stride` in bytes |
| `frame` | worker | `window`; `buffer`; `damage`, 1 to 16 rectangles in device pixels |
| `app-gone` | worker | none |

Now: canvas-slider R6 (`pointer`): also `modifiers`, the bits `key` uses, of
those held at the event.

`app` (sides `app` and `worker`), `max-size` 16384:

| Message | From | Fields |
| --- | --- | --- |
| `session` | worker | `session` (R23) |
| `join` | app | `session` (R23) |
| `create-window` | app | `window`; `title`, 1 to 128 bytes; `width`, `height` |
| `destroy-window` | app | `window` |
| `node-add` | app | `window`; `node`; `parent`; `kind` |
| `set-box`, `set-text`, `set-surface`, `set-region` | app | `window`; `node`; then `x`, `y`, `width`, `height`, `role`, `label` and the kind's properties ([Scene nodes](#scene-nodes)), replacing all of the node's; `set-surface`'s pixels are a `memfd` with their `pixel-width`, `pixel-height` and `stride` |
| `node-remove` | app | `window`; `node`, which removes its subtree |
| `commit` | app | none |
| `region` | worker | `window`; `region`; `kind` (`pressed`, `released`, `clicked`) (Now: desktop R73: and `count`, 0 for `pressed` and `released`, else the click count) |
| `key`, `focus`, `close` | worker | as the `worker` interface's |

Now: canvas-slider R26 (`set-surface`): `pixels` is optional; absent keeps
those the node holds, which a message may do only when they are the size it
names.

A worker's `window` ids are its app's, so the app, the worker and the core
name a window alike.

### Limits

Now: toolkit-demo R10 (Limits).

Each limit applies to one connection's sender; going past it is a protocol
error, except where the row says.

| Limit | Value |
| --- | --- |
| Windows of one app connection | 256. Now: desktop R53, Assumptions: 256, not 8, so Files may have as many windows as the user opens; the device-pixel budget below stays |
| A window's width and height | 64 to 4096 units, and at most 8192 device pixels |
| Device pixels of one app connection's windows | 64 Mi (67,108,864) in all, each window's width × height counted at the scale |
| Window and node ids | 1 to 2³¹ − 1; node 0 is each window's root, the content box |
| Nodes per window | 4096, pending ones counted |
| Tree depth below the root | 32 |
| Pending changes before `commit` | 4096 |
| Buffers per window | 2, each checked when its `buffer` arrives: a window that has had `window` and isn't gone, exactly its size in device pixels, a stride from width × 4 to width × 4 + 256 and a multiple of 4, and an id none of the worker's buffers holds; a window's buffers are closed when it goes, freeing their ids |
| Surface pixels | 1 to 2048 by 1 to 2048, stride as for buffers (a multiple of 4, from width × 4 to width × 4 + 256) |
| A `frame`'s buffer | one of that window's, that the core has released or never held |
| A `frame` before the window's `window` | not allowed |
| A `window` | its id not one this worker has sent `window` for without a later `window-gone` |
| A `window-gone` | its id one this worker has sent `window` for without a later `window-gone` |
| A window the core removed (R41) | the worker's `buffer`s and `frame`s for it are ignored, closing their descriptors, a `frame` being answered by `release`; its next `window-gone` is accepted, frees its id and changes nothing on screen; this row takes precedence over the `buffer` and `frame` rows |
| A `synced` | its serial the outstanding sync's |
| App connections the core holds | 16; the 17th is closed (R17) |
| Workers and apps the helper holds | 16 each; then `EAGAIN` (R9, R10). Now: desktop Limits: 17 workers, 16 apps, and one desktop (`EBUSY`) |
| Restarts | R47's |

Now: toolkit-demo Limits (a `resize` outstanding to a worker is one, and a
`resized` only answers it at its size; after it a window's buffers are of
its new size, at most 2 of them, the old-size ones the core holds not
counting and released once the core shows a frame of the new size).

Now: steadier-speed-checks R19 (a `settled` is allowed only while a `settle`
is outstanding to that worker, and answers the oldest; any other is a
protocol error, R35).

Now: seat-helper-split R9 (the process helper, claimed processes included).
### Scene nodes

Now: toolkit-demo R10 (Scene nodes).

Now: toolkit-showcase R9, R47: a `divider` is a node of a split view that
drags its sibling pane's width, and any node may have a tooltip; both are
drawn and handled by the worker as [Tree rules](#tree-rules) and
toolkit-showcase's requirements say.
Now: controls-state-in-app-part-1 R1, R14 (Scene nodes, `divider`): the worker
draws it and forwards its drag as `box-pointer`; the app sets the pane's width.

Now: text-editor (Scene nodes): also a `text-area`, a childless kind with a
text of any size set only by `set-area-text`.

Now: toolkit-polish R5, R15, R27, R50, R53, R55: any node has an own enabled
setting, which the worker passes down the tree, so a node under a disabled
ancestor is disabled and has the disabled state in the worker's tree; a node
may show its inner selection as its focus indicator (`selection-focus`) and
may turn its focus ring off (`focus-ring`); a `text` may name the control it
labels (`label-for`), which the worker reads at frame time, a text naming no
control drawing as any text; a node with the `bottom-start` overlay takes no
room in its parent's flow, sizes to its content up to half its parent's box
width (the cap), sits with its bottom leading corner on its parent's, and
draws and takes presses after its siblings, none reaching what lies beneath
it; a `box` may carry its border on chosen edges and its radius at chosen
corners; a `text-area`'s caret, selection length and line count come to the
app as `area-caret`; and a checkable menu item's node has the role
`menu-item-checkbox` and its checked state.

Each node has an `x`, `y`, `width` and `height` (0 to 8192 units)
relative to its parent's top-left, a `role` (at most 32 bytes) and a
`label` (at most 256 bytes), which aren't drawn. Only a `box` has
children; they draw after it, in order, clipped to the window. Each
window's node 0 is a `box` that `create-window` makes, whose box is
always the content box (`set-box` ignores its `x`, `y`, `width` and
`height`). The colour, radius and font properties are strings of at most
64 bytes, resolved as [Tokens](#tokens) says. Before any `set-`, a node's
numbers are 0, its strings empty, `clip` false, `align` `start` and a
surface has no pixels.

| Kind | Properties | Draws |
| --- | --- | --- |
| `box` | `fill`, `border` (colours), `border-width` (0 to 64), `radius`, `clip` (clips its children to it) | its fill, then its border inside its box |
| `text` | `text` (at most 1024 bytes), `font`, `colour`, `align` (`start`, `centre`) | one line, as display-core R19, clipped to its box: its line, as high as the font's ascender less its descender, is centred on the box's height with its baseline the ascender below the line's top; `start` begins it at the box's left, `centre` centres its advance width on the box's width |
| `surface` | its pixels, XRGB8888 | its pixels scaled to its box, nearest neighbour; nothing with no pixels |
| `region` | none | nothing; R29's target |

Now: canvas-slider R24 (Scene nodes): `x`, `y`, `width` and `height` are 0 to
32,768 units.

Now: desktop R41, R26: a `surface` whose `set-surface` has `alpha` true holds
premultiplied ARGB8888 pixels, drawn over what lies below it by
source-over blending. A button whose `set-button` has `hover-events` true
has the app sent `hovered` as the pointer comes onto it and leaves it, an
input event of R6's, dropped while the app's connection is full.

### Tree rules

Now: toolkit-demo R10 (Tree rules).

Now: toolkit-showcase R9, R12, R47: a `set-divider` breaks the rule when its
pane is 0, is not in use or is not a sibling `box`; a `scroll-to` when its
node is not a `scroll` or its target is not below it; a `set-tooltip` when
its node is not in use.

Each of these is a protocol error (R24). "In use" counts the pending
tree, so an id is free again once its removal is pending.

| Change | Breaks the rule when |
| --- | --- |
| `create-window` | its id is in use, or the app would have more than [Limits](#limits)' windows |
| `destroy-window`, `node-add`, a `set-`, `node-remove` | its window isn't in use |
| `node-add` | its node is 0 or in use, or its parent isn't in use or isn't a `box`, or a limit of [Limits](#limits) is passed |
| A `set-` | its node isn't in use, or is of another kind |
| `node-remove` | its node is 0 or isn't in use |
| Any change | it would pass the pending changes limit |

### Tokens

A property value is resolved in this order, at drawing time:

1. A role of the theme that names a token of the property's kind: that
   token. A role naming no such token falls to the next steps.
2. A token of that kind.
3. For a colour, `#rrggbb` or `#rrggbbaa`; for a radius, a decimal from 0
   to 1000: that value (gui.md's opt-out).
4. Anything else: a transparent colour, a radius of 0, or role `font.body`.

Now: toolkit-demo R20 and Tokens (a colour role of a control is first
replaced by its state role; a spacing and a duration resolve by these steps,
with step 3 a decimal from 0 to 1,000 or from 0 to 10,000, and step 4 giving
0).

### Decorations

In logical units, for a content box at (x, y), w by h.

| Part | Box | Drawn with roles |
| --- | --- | --- |
| Title bar | (x, y − 28), w × 28 | `window.title.fill` when focused, `window.title.fill.inactive` when not, `window.title.fill.unresponsive` when unresponsive, focused or not (and, with no overlay, when toolkit-demo R48 marks the app not responding) |
| Title | the title, centred in the title bar, clipped to w − 64 | `font.window.title`, `window.title.text` |
| Close button | a circle of diameter 12 centred at (x + 16, y − 14); it takes presses in the 20 × 20 square round that centre | `window.close.fill`, `window.close.fill.hover` while the pointer is in that square |
| Border | 1 unit round the title bar and content box together | `window.border` |
| Unresponsive mark | the content box | `window.unresponsive.overlay` blended over the content |

Now: toolkit-demo Decorations (a resizable window has a resize area: a band
5 units wide outside its border, within 12 units of a corner along an edge
that corner's, which takes the pointer before any window below it and after
any window above it, and is drawn with nothing).

The colour roles are those above and `window.background`; the font role
`font.window.title`.

### Placement

The first window's content box is at (40, 72); each next one is 32 right
and 32 down from the last one placed, back at (40, 72) when its frame
would leave the screen. A window created again after a restart keeps its
place (R47).
Now: desktop Placement: a frame that would reach into the screen's bottom 68
units also sends it back to (40, 72).

### Damage

display-core's [Damage](../display-core/spec.md#damage) table gains:

| Change | Damaged rectangles |
| --- | --- |
| A window shown, removed, raised or becoming unresponsive or responsive | its frame |
| A window moved | its frame before and after |
| A focus change | the title bars of both windows |
| A `frame` | its rectangles, offset to the window, cut to the content box |
| The close button's hover changed | the button's square |

Now: toolkit-demo R11 (a `frame`'s rectangles are the difference between the
window's resolved frame and the last one: each node that differs, where it
was and where it is).

Now: toolkit-demo Decorations (a window resized damages its frame before and
after).

### Startup file

`/library/settings/machine/org.solibre.display/startup.kdl`, KDL v2, read
once at the core's start. Each node is `test-client "<title>"` (1 to 64
bytes), with no other argument, property, children or annotation; at most
8. Anything else makes the file invalid, printing
`display-core: <file>: <problem>`, `<problem>` being the parser's message
or `invalid startup file`.

Now: toolkit-demo R5 (the file also takes `app "org.solibre.demo"`, once,
counted in the 8).

Now: desktop Startup file: the nodes are `desktop` (once), `test-client` and
`app "<id>"` (once per id), at most 8 in all.

### Window record

`core/windows` is replaced (a new file, then a rename) within 1 second of
any change to a window's place, stacking, focus or state, with one
line per window, bottom to top:

```text
<worker pid> <window id> <x> <y> <width> <height> <focused> <state> <title>
```

Now: toolkit-parts R71: a dialog is a line directly above its owner, a
panel window a line while it is shown and none while it is hidden, and an
open pop-up menu has none, `focused` being `0` on every line while one is
open.

`<worker pid>` is that of the app's current worker, 0 while it has no pid
from the helper (after a crash, until the new worker's `ok`).
`x`, `y`, `width` and `height` are the content box's in device pixels, rounded as
[Definitions](#definitions) says,
`focused` is `0` or `1`, and `state` is `ok` or `unresponsive`
(`not-responding` too, below `unresponsive`: toolkit-demo R48). Control
bytes in the title, and the C1 controls U+0080 to U+009F, are written as
gui-toolchain's escaping, each byte as `\xNN`.

Now: seat-helper-split R9 (a pid from the process helper); toolkit-demo R48
(the state `not-responding`); desktop R26, R35 (the desktop's windows, the
`bar`, `dock` and `menu`, have no line, and `focused` is `0` on every line
while a `menu` window is shown, as it has the keyboard).

Now: steadier-speed-checks R19, R20: the `<input>` and `<settled>` columns,
after `<state>` and before the title: `<input>` counts the pointer button
presses and releases and the key presses, repeats and releases display-core
has sent the window's worker since the window was made, and `<settled>` the
settles the window's app has answered since then, each from 0 and a whole
number. The line is then
`<worker pid> <window id> <x> <y> <width> <height> <focused> <state> <input> <settled> <title>`,
and a rise of either is a change the file is replaced for within 1 second.

### Test client window

320 × 200 units, root fill role `card.fill`.

| Node | Box | Properties |
| --- | --- | --- |
| Heading | (16, 16), 288 × 24 | text `Hello from <title>`, `font.body`, `text.title` |
| Button | (16, 56), 120 × 36, with a `region` of the same box | fill `button.fill` for an even count, `button.fill.pressed` for an odd one, radius `button.radius`; a child text `Click` at (0, 0), 120 × 36, `align` `centre`, `font.body`, `button.text` |
| Count | (152, 62), 152 × 24 | text `Clicks: <count>`, `font.body`, `text.secondary` |
| Field | (16, 108), 288 × 36 | fill `field.fill`, border `field.border` 1, radius `field.radius`; a child text at (8, 6), 272 × 24, of the typed text, `font.body`, `text.body` |
| Swatch | (240, 152), 64 × 32 | a `surface` of 64 × 32 pixels: four 16-pixel columns of `#e04040`, `#40a040`, `#4060e0` and `#202020` |

### Edition layout

Owned by uid and gid 0. `display-worker` links FreeType, HarfBuzz and the
C++ runtime, and the sandbox and KDL archives statically; `test-client`
links only the C++ runtime.

```text
services/org.solibre.display/display-worker       file 0755
services/org.solibre.display/test-client          file 0755
```

### Messages

New lines; each prints to the kernel log, as display-core's do.

| Program | Text | Then |
| --- | --- | --- |
| core | `display-core: worker <pid>: <problem>` | a protocol error |
| core | `display-core: worker <pid> is not responding` | R45 |
| core | `display-core: app of worker <pid> is not responding`, `display-core: app of worker <pid> is responding` | toolkit-demo R48 |
| core | `display-core: worker <pid> missed its frame deadlines; restarting it` | R45 |
| core | `display-core: worker <pid> ended: exited <status>` or `killed by signal <n>` | R47 |
| core | `display-core: worker for app <pid> keeps failing` | R47 |
| core | `display-core: cannot start a worker: <strerror>` | closes the app connection |
| core | `display-core: cannot start the test client "<title>": <strerror>` | carries on |
| core | `display-core: <startup file>: <problem>` | starts no app |
| worker | `display-worker: app: <problem>`, `display-worker: core: <problem>` | a protocol error |
| worker | `display-worker: <what failed>: <strerror>` | exits 1 |
| worker | `display-worker: accept: <strerror>`, for a connection to the reconnect socket that cannot be taken | carries on |
| test client | `test-client: <problem>`, `test-client: <what failed>: <strerror>` | exits 1 |
| helper | `seat-helper: display processes remain after 5 seconds` | carries on (R13) |
| init | `init: display processes remain after 5 seconds` | carries on |

Now: seat-helper-split Messages; toolkit-demo Messages (the core also prints
`display-core: cannot start the demo: <strerror>` and the two lines of an app
that is, or is no longer, not responding).

### Reference cases

As display-core's, at scale 1 unless the row says.

| Case | Draws |
| --- | --- |
| `decorations` | 512 × 320: a focused, an unfocused and an unresponsive window, one with its close button hovered |
| `composite` | 640 × 400: two overlapping windows from canned buffers, then a frame from damage over a canary, as display-core's `damage` case checks |
| `client light`, `client dark` | the test client's window as its worker draws it, count 1, typed text `Hi`, 320 × 200 |
| `client scale 1.5` | the same at scale 1.5, 480 × 300 |
| `tokens` | 256 × 160: boxes whose fills are a role, a token, a concrete value and an unknown name |

### Smoke test

Now: smoke-speed R2 (the config rows run between the kill rows).

As display-core's [Smoke test](../display-core/spec.md#smoke-test). `One`
and `Two` are the windows of those titles; their boxes, states and worker
pids come from `core/windows` (the record), and their buttons, fields and
close buttons from
[Test client window](#test-client-window) and
[Decorations](#decorations). References are taken at 1280 × 800, scale 1.
The rows from `windows shown` to `worker stuck` run in `dark`, as their
references show: display-core's `frame time` clicks the card's button an
even number of times after its `button click`. Now: system-settings R30: they
run in `light`: `frame time` clicks System Settings' switch ten times, an even
number, and the variant stays `light` until `theme to a stopped app`. A row that ends the core
or the helper (`windows return`, and display-core's `display restarts` and
`seat restarts`) starts no sooner than 11 seconds after the running core
and helper started, so init doesn't count their end as a display failure's
quick end (display-core R35); `display falls back` doesn't wait.

Now: seat-helper-split Smoke test (the rest rule covers the core and both
helpers).

Now: desktop Smoke test (boot 1 runs with the desktop: its references are
taken with the bar and the dock on screen, `idle core` holds for the desktop
and its worker too, a stray process also runs as uid 105, and `display
restarts`, `seat restarts` and `display falls back` check the desktop's
processes as they check the workers' and test clients').

| Label | Sends | Passes when |
| --- | --- | --- |
| `windows shown` | a shell line printing the record | it lists `One` then `Two`, `Two` focused (`scene shown`'s `scene-light` already shows both windows with count 0; `frame time` has since made `Two`'s count 10) |
| `worker identities` | a shell line printing, for each `display-worker` and `test-client` process, its status's `Uid`, `Gid`, `Groups`, `CapPrm`, `CapEff`, `CapBnd`, `CapAmb`, `NoNewPrivs` and `Seccomp` lines, the owner of its `status` file, and the targets of its `fd` entries; and the owner, group and mode of each new [Runtime folder](#runtime-folder) entry | workers: 101, no groups, capabilities 0, `NoNewPrivs` 1, `Seccomp` 2, `status` owned by 0, and every descriptor the kernel log, a socket, a memfd, an anonymous inode or a font under `/system/current/fonts/` (R22). Test clients: 102, no groups, capabilities 0. The entries as the table says |
| `window click` | a click on `Two`'s button | `window-click` (count 11) within 5 seconds, in `Two`'s frame |
| `key routing` | the keys `ok` | `key-routing` (`Two`'s field `ok`) within 5 seconds, in both frames (`One` unchanged) |
| `focus by click` | a click at (8, 100) in `One`'s content box, left of `Two`'s frame and clear of `One`'s button and field, then the key `x` | `focus-click` within 5 seconds: `One` on top and focused, its field `x` |
| `window move` | a press on `One`'s title bar, moves to 300 pixels lower in 10 steps, a release | `window-moved` within 5 seconds; the record gives `One` 300 pixels lower |
| `worker killed` | a mark written to the kernel log (`<7>smoke: mark <t>`), then at once `SIGKILL` to `One`'s worker, then at once a click on `Two`'s button | the kernel log holds, stamped 0 to 2 seconds after the mark by the log's own stamps (smoke-flakes R5 to R7), `display-core: worker <pid> ended: killed by signal 9` with `One`'s old worker pid; `killed-click` (`Two`'s count 12) within 5 seconds, in `Two`'s frame; within 10 seconds `One` `ok` with a new worker pid and `worker-restored` (its field still `x`) in its frame; the core's pid unchanged |
| `worker stuck` | `SIGSTOP` to `Two`'s worker, then a click on `Two`'s button, then a click on `One`'s button | within 3 seconds `Two` unresponsive; `stuck-click` (`One`'s count 1) within 5 seconds, in `One`'s frame; within 10 seconds `Two` `ok` with a new worker pid and `stuck-restored` (its count still 12: the click the stuck worker held is lost) in its frame, and no process has the old pid; the core's pid unchanged |
| `theme to a stopped app` | `SIGSTOP` to `Two`'s test client, then a click on the card's button | `stopped-light` within 10 seconds: both windows and the card in `light`. Now: system-settings R30: the click is on System Settings' switch and the row passes on `stopped-dark` (both test clients' windows and System Settings' in `dark`) within 10 seconds; a second click then gives `stopped-light` within 10 seconds |
| `app killed` | `SIGKILL` to `One`'s test client; then a click on `One`'s close button | `One` unresponsive in the record within 5 seconds; after the click, `One` gone from the record and its worker ended within 5 seconds |
| `forced close` | a click on `Two`'s close button (its app still stopped); then `SIGCONT` to its test client | `Two` gone from the record within 5 seconds, and its worker ended; then its test client ended within 5 seconds |
| `windows return` | `SIGKILL` to the core | a new core within 5 seconds; no old worker or test client remains; `scene-light` within 30 seconds |
| `window close` | a click on `One`'s close button | `One` gone within 5 seconds, its worker and its test client ended, and no `test-client:` line in the kernel log (the client prints one for every exit status but 0) |

display-core's `display restarts` and `seat restarts` rows also pass only
when no worker or test client from before the restart remains; their
`scene-light` shows both windows again. Its `display falls back` row
passes only when no process then runs as `display`, `display-worker` or
`app`.

## Quality requirements

- **Q1:** `scripts/check` and the full `scripts/audit` pass with no floor
  or limit lowered: Mull's 80% and the 80% gcovr branch floor over our new
  and changed C++, every C++ test program but one run under AddressSanitizer
  and UndefinedBehaviorSanitizer, and the Python gates over `tools/protogen/`.
  The exception is the worker's `sandboxed` test, which runs the real
  allow-list and so cannot run under the sanitizers' runtimes, which make
  calls it forbids; the worker code it runs is under both in its other
  tests (a User decision entry).
  Code left out of the floor is only code that needs a real screen, input
  device or QEMU, as display-core Q1 says, and the design names it.
  Now: seat-helper-split Q1.
- **Q2:** The audit runs a libFuzzer harness over each generated decoder, one
  per interface and receiving side (six), a seventh over the root helper's
  check of an `open` request's path (the decoder's output through
  `ResolveDevicePath`, which must never read a link outside the devices folder
  other than the two folders on the way in (`/` and `/virtual`), nor give a
  path outside it), plus display-core's KDL harness, each for 60 seconds under
  AddressSanitizer and UndefinedBehaviorSanitizer from a committed seed
  corpus, which `make update-fuzz-seeds` rewrites from the codecs' test. A
  crash, leak, sanitizer report or timeout fails the audit. No hand-written
  decoder of untrusted data remains.
  Now: seat-helper-split Q2, Q3.
- **Q3:** display-core Q3's limits hold in both smoke boots with the
  startup's windows on screen and R66's clicks on their buttons, the
  frames that composite them included.
  Now: toolkit-demo Q3 and Q4 (the second boot's limits hold with the demo
  on screen, and `worker frame times` reads the worker's own frames after
  the demo's rows).
- **Q4:** The seat helper's sources and `src/services/org.solibre.display/shared/`
  hold at most 2,300 lines, counted by `scripts/count-code-lines.sh`;
  generated code and the shared message transport the sides' codecs use,
  `src/services/org.solibre.display/shared/transport.h` and `transport.cc`, and its
  sealed memory, `sealed.h` and `sealed.cc` there, don't count.
  Now: pinned-folders R18: the four codec types of the shared transport
  live in `kit/codec_types.h` of the service kit, which `transport.h`
  re-exports.
  Now: seat-helper-split Q2, Q3.
- **Q5:** `make smoke-test` still meets console-shell Q1.
- **Q6:** Every new or changed file passes its guide's linters; the schemas
  and startup file go on the scripts' `# No guide` lines.

## Constraints

- **Vendor rule, zero legacy folders, incremental builds, C++ and
  earlier tasks** as display-core's Constraints say: C++23 on musl with
  `-fno-exceptions`, `-fno-rtti` and `std::expected` errors; identities from
  `config/identities.kdl`; the sandbox helper `src/commands/org.solibre.sandbox`;
  our libudev `src/libraries/org.solibre.udev`; Python tools import as
  `tools.<pkg>` and run as `python -m tools.<pkg>`.
- **Init:** C99, static, on the container's glibc; only `sys/pid1.c` and
  `sys/sweep.c` (R52 and R53's sweep) signal processes.
- **Generator:** Python, reading KDL through `tools/kdlnodes`.
- **Host:** as display-core.

## Assumptions

- The core keeps a copy of each app connection but never reads or writes
  it, so a restarted worker can take over the connection and the app keeps
  its own state (R18, R47). gui.md's "apps never hold a connection to the
  core" holds: nothing the app sends reaches the core.
- A restarted worker learns the scene again from its app (`session`,
  R23, R50); the session number lets it skip what the app sent the old
  worker. A dead or stuck app's window keeps the frame it had.
- The watchdog's times (a 1-second deadline, a kill 3 seconds later, 3
  restarts a minute, a 3-second forced close) are first estimates; the
  spike checks them against the smoke steps. Syncs follow only what the
  core sends, so an idle worker is never woken (R44).
- A window is moved by its title bar but not resized: without layout
  (`toolkit-demo`) the app couldn't fill a new size.
  Now: toolkit-demo R47 (a window whose app asked for it is resized from its
  edges and corners, its worker laying it out again at the new size).
- A new window takes focus, so keys go to the card's field only after a
  press over no window; display-core's `typing` step follows its `button
  click` step and so still types into the field.
  Now: system-settings R10: with no card, keys go to no worker when no
  window is focused; `typing` types into `Two`'s field.
- The core starts the test clients one after another (R20) so their
  placement and stacking are the same on every boot.
- The worker is single-threaded, so its allow-list needs no `clone`, and a
  compromised worker can't start a process (R21).
- Windows are opaque XRGB8888; translucent windows and surfaces come later.
- The smoke test gains 13 steps; the spike measures whether Q5 still holds.
- Spike risks, per the task: the socket handoff from the core through the
  helper to the worker; seccomp under `display-worker` with the worker
  still drawing into sealed buffers; the generated decoders under the
  fuzzer.
- User decision, the helper's lines (Q4): Q4 rises from 1,600 to 2,100,
  with generated code and the shared transport outside the count, as the
  fuzzer covers the decoders. The helper and `shared/` were 1,599 lines;
  the process side adds an estimated 500 to 600 and the generator removes
  about 139 to 214. Not chosen: 2,000 with the transport move required; a
  separate 600-line limit for the process side; a second root program.
- User decision, the helper's lines a third time (Q4, 2026-11-19): Q4 rises
  from 2,250 to 2,300, for the sweeper fix of R13 (the child's wait, its stop
  handling and the round counted as not clear, 2,272 lines). Not chosen:
  squeezing the code to fit 2,250; moving the sweep out of the helper.
- User decision, the helper's lines again (Q4): Q4 rises from 2,100 to 2,250,
  after the process side and the plain `openat` and `getdents` listing the
  imports allow took the helper past 2,100 when it was written without
  `std::filesystem`, streams or recursion. Not chosen: keeping 2,100 by
  writing the root helper with `std::filesystem` and `ifstream`, which the
  imports check does not allow.
  Now: desktop R10, R11: the imports check allows libc++'s `std::filesystem`,
  which the helper uses through its `std::error_code` overloads; streams stay
  forbidden.
- User decision, the app socket (R16, R17, [Runtime folder](#runtime-folder)):
  `apps/` `display:app` 2750 made by the helper, `apps/socket` `display:app`
  0660 bound by the core, and the core takes only `app`'s uid, so only
  `display` and `app` reach it. Not chosen: a 0666 socket in `core/`
  relying on the peer check alone; the helper binding it for the core.
- User decision, the reconnect sockets (R14, R16, R33, R47): `workers/`
  `display-worker:display` 2770, made and emptied by the helper at its
  start; each worker binds `workers/<pid>` `display-worker:display` 0660
  before its sandbox and takes only a `display` peer while it has no core
  channel; the core removes ended workers' sockets. Workers share a uid,
  but none can bind, unlink or connect once sandboxed. Not chosen: a
  `root:display` folder per worker, which needs `CAP_CHOWN`; closing every
  reconnect until M2.
- User decision, the helper's capabilities (R15): exactly `CAP_SETUID` and
  `CAP_SETGID`, which starting processes as `display-worker` and `app`
  needs; the helper signals as the target's uid. A decoder bug could then
  act as any non-root uid as well as uid 0. Not chosen: also `CAP_KILL`;
  one spawner per identity forked before the drop.
- User decision, leftover processes (R13, R52, R53; display-core spike-1
  security-reviewer 1): the helper ends every `display-worker` and `app`
  process when the core's connection ends; init ends `display`'s processes
  before restarting the core, and all three identities' before restarting
  the helper and before giving `tty1` a shell. M2 then changes only R13.
  Not chosen: the helper ending only what it started; M2's policy of
  workers outliving the core now.
- User decision, starting the test client (R10, R20, R57): the core starts
  the clients named in `startup.kdl` in machine settings, and the helper
  starts only `test-client` from the display bundle as `app`;
  `toolkit-demo` widens it to app bundles once manifests exist. Not
  chosen: one test client connecting twice; init starting the clients.
- User decision, the card (R28, R36, R38, R39): the card stays as the
  desktop under the windows; its button also sends every worker `variant`,
  proving a stopped app's window follows the theme; keys go to the card's
  field only when no window is focused. Not chosen: removing the card,
  which would leave the live switch to `toolkit-demo` and display-core's
  card steps and Q3's full frames without triggers.
  Now: system-settings R9: the card is removed, and System Settings'
  switch changes the variant for the stopped-app step and Q3's full frames.
- User decision, the sanitizers (Q1; rebuild review 1): the worker's
  `sandboxed` test runs without AddressSanitizer and UndefinedBehaviorSanitizer,
  which would fail under the real allow-list, and the worker code it runs is
  covered under both by the worker's other tests. Not chosen: running it
  sanitized against a test-only list and keeping an unsanitized run for the
  real one.
- Known risks, not closed here (rebuild review 1, security): an app can take
  the focus for its new window at any time (R34, R39), which becomes a path to
  other apps' keystrokes once untrusted apps run (`toolkit-demo`); the helper
  signals as the target's effective uid (R11), which lets an `app` process
  change the helper's niceness, scheduling policy, CPU affinity and I/O
  priority during the one `pidfd_send_signal` call, so a spawner per identity
  or `CAP_KILL` would be needed to close it (the user's decision above
  stands); and the workers and apps keep the helper's descriptors 0 to 2
  (R9), the kernel log that init opened for it read and write (`attach_device`
  gives every service the same), which lets them read the whole log and write
  to it, all sharing the one open file and so its rate limit, so an app that
  floods descriptor 2 can suppress the helper's `display processes remain
  after 5 seconds` line. Opening the kernel log write-only for services,
  which gives no read and needs no permission to read the log, is the
  follow-up and touches every service, not only the display's. The surfaces
  an app sets are not bounded by one total (each is at most 2048 by 2048
  pixels, and a window 4096 nodes): an app can make its worker use memory
  until the system ends it, which R47 counts as a crash and limits to three
  restarts a minute.
- User decision, a process that forks faster than the sweep (R13, R52, R53;
  rebuild review 2 security-reviewer, 2026-11-18): the sweeps' `kill(-1,
  SIGKILL)` from a child for each identity (its ids as the next decision
  gives them) closes it, for `app`, `display-worker` and `display` alike, in
  place of recording it as a risk.
  The count over `/virtual/processes` stays, since `kill(-1, 0)` succeeds
  while any other process exists and so cannot say when none remains. Not
  chosen: `RLIMIT_NPROC` (a loop never holds more than two processes); a
  cgroup for each identity.
- User decision, the sweeps' own identity (R13, R52, R53; rebuild review 3
  security-reviewer 1 and bug-reviewer 1 and 2, 2026-11-18): a child that
  held the swept identity as its real and saved id could be stopped by any
  process of that identity (`kill(-1, SIGSTOP)` in a loop), and the pid 1 or
  helper that waited for it then waited for ever. Both children, init's
  and the helper's, take the new `display-sweeper` identity (uid 103, gid
  103, in `config/identities.kdl`; no process runs as it but these
  children) as their real and saved uid and the swept identity as their
  effective uid, `setresuid(sweeper, identity, sweeper)`, which leaves
  them no capability. The kernel lets such a sender signal the processes
  whose real or saved uid is the identity's or the sweeper's, and lets only
  a process of the sweeper's signal it, so no swept process can stop it. As
  a second guard each waits for the child for about 1 second (1,000 waits of 1 ms), in a way
  that sees a stop, kills a child that is stopped or late (init with
  `CAP_KILL`, the helper through its pidfd as the sweeper, as R11 signals),
  reaps it and counts the round as not clear, so the count's round is not
  the last. Init's and the helper's children share the sweeper's real uid, so
  they may end each other with their `SIGKILL`: that is a child ended by a
  signal, a round not clear, and the next round makes a new child, so neither
  sweep waits for the other or stops. Not chosen: uid 0 (every root process
  would be reached); a pid wait without a deadline.
- User decision, the restart (R47, spike): a crashed worker's replacement
  starts at once, and the smoke test sees the crash in the kernel log, not
  on screen. Not chosen: a 3-second delay, which the spike tried so that a
  screen reference could catch the window unresponsive.
- The smoke test's `worker killed` row times the kill by the kernel log's
  stamps alone (smoke-flakes R8): the log's clock (`local_clock`) and the
  guest's uptime (`CLOCK_BOOTTIME`) differ by an offset set once each boot,
  which measured -17.3 to +50.0 ms over 13 boots, so no row compares one with
  the other. Source: `docs/specs/smoke-flakes/research/kmsg-vs-uptime-clocks.md`.

## Open questions

None.

## Change log

| Date | Ids | Change | Why |
| --- | --- | --- | --- |
| 2026-11-15 | R15, R60 | The helper's bounding set is now empty, with `CAP_SETUID` and `CAP_SETGID` only permitted and effective; display-core's `display identities` row follows through R60. | Only `CAP_SETPCAP` can drop a bounding capability, so the started processes could not clear the two from theirs; found writing the design. |
| 2026-11-15 | R15 | The helper also reads `/virtual/processes`. | R13 must find every process of `display-worker` and `app`, not only those the helper started; found writing the design. |
| 2026-11-15 | Schema files, Interfaces | Strings, lists and memfds take an optional `min`; enums, structs and messages share one namespace; `set-surface` names its pixel size `pixel-width` and `pixel-height`. | The tables already give minimum lengths (a title of 1 to 128 bytes); `width` and `height` are the node's box. Found writing the generator. |
| 2026-11-15 | R3 | An output the generator can't write prints `<output folder>: <strerror>` and exits 1. | spike-1 spec-reviewer 37. |
| 2026-11-15 | R28 | The theme's buffer is also sealed against writes. | spike-1 security-reviewer 2: a worker could rewrite the theme the later workers parse. |
| 2026-11-15 | Q4 | The sealed memory unit split from the transport is outside the count too. | spike-1 architecture-reviewer 4: the helper links only the packet transport now. |
| 2026-11-15 | Q4 | Q4 rises from 2,100 to 2,250 lines; a User decision entry. | user decision during the rebuild: the helper written to the design's imports needs more than 2,100 lines. |
| 2026-11-15 | R4, Schema files | The decoder rejects a string or list shorter than its `min` and a memfd whose stated size is outside its `min` to `max`. | spec-5 spec-reviewer 1. |
| 2026-11-15 | Schema files | Enum, struct and message names are unique across all three, value and field names within their parent. | spec-5 spec-reviewer 2. |
| 2026-11-15 | R9, R10 | A failure in the new process before it runs the program gives `ok`, then `ended` exited 127. | spike-1 spec-reviewer 29. |
| 2026-11-15 | R10 | The 127 rule is stated without R9's closing of descriptors. | spec-5 spec-reviewer 4. |
| 2026-11-16 | Scope, R21, R56 | The allow-list takes `fcntl` only with `F_GET_SEALS` and `F_ADD_SEALS`, through argument rules the sandbox gains. | spike-1 security-reviewer 1: `F_SETOWN` with `O_ASYNC` let a worker signal every other worker. |
| 2026-11-16 | R56 | Argument rules' limits (8 rules, arguments 0 to 5, 1 to 16 values) and `-EINVAL` cases are named. | spec-5 spec-reviewer 5. |
| 2026-11-15 | Definitions, R60 | The scale is rounded to 1/256 for the card and windows alike, and device pixels round halves up. | spike-1 bug-reviewer 4: the core and the worker sized buffers with different scales. |
| 2026-11-16 | Limits (buffers, surface pixels) | A buffer's or surface's stride must also be a multiple of 4. | Decided during the rebuild (a narrowing of our own rule, not of what the user asked): the core reads pixels through `PixelView`, whose strides are in pixels, so it cannot read an odd byte stride. |
| 2026-11-15 | R6 | A worker waits to send to the core. | spike-1 spec-reviewer 36: a dropped `frame` left its buffer held forever. |
| 2026-11-15 | R38 | A press over no window gives the card every pointer event until the release. | spike-1 bug-reviewer 16: a card press released over a window left the button pressed. |
| 2026-11-15 | Definitions | A core channel's opening messages take one sync, after the last `font`. | spike-1 spec-reviewer 12: a sync between them would break the worker's handshake, and none at all left a hung handshake uncaught. |
| 2026-11-15 | R37 | A frame with no damage on screen is shown at once; a buffer replaced before it was shown is released when the next `frame` arrives. | spike-1 spec-reviewer 30, bug-reviewer 6: a frame off screen was never shown, so its worker ran out of buffers and was killed. |
| 2026-11-15 | Window record | The worker pid is 0 while a window's worker has none. | spike-1 spec-reviewer 27. |
| 2026-11-15 | Window record | The record's numbers are device pixels. | spec-5 spec-reviewer 3. |
| 2026-11-16 | R18 | A failure to make the channel or the request is handled as an error reply. | spike-1 bug-reviewer 13, resource-leak-reviewer 7. |
| 2026-11-15 | R47, Assumptions | A crashed worker's replacement starts 3 seconds after the crash is seen. | The spike's restart took under 0.5 seconds, so a window was unresponsive too briefly for the smoke steps (and a user) to see it; the delay also paces a crash loop. |
| 2026-11-15 | R47, Smoke test, Assumptions | The 3-second delay is reverted: the replacement starts at once. `worker killed` clicks `Two`'s button at once and sees the crash in the kernel log; the `worker-killed` reference goes. A User decision entry. | The user's answer after the spike; spike-1 spec-reviewer 1 and 2, architecture-reviewer 5, bug-reviewer 8: with an immediate restart the record and the screen can't catch the window unresponsive. |
| 2026-11-15 | R47 | `keeps failing` names the app's pid from its peer credentials. | spike-1 spec-reviewer 28. |
| 2026-11-15 | R16 | display-core R9's retry also covers a connection that ends before the helper's `hello`. | spike-1 spec-reviewer 22: `seat restarts` met a new core connecting to a dying helper whose socket was still bound. |
| 2026-11-17 | Smoke test | Rows that end the core or the helper start 11 seconds after both started. | spike-1 spec-reviewer 35: the new kills tripped init's three-quick-ends rule; the rebuild's rest helper compares clock ticks (spike-2 spec-reviewer 4). |
| 2026-11-18 | R18 | A failed start of a worker removes the app's windows. | Rebuild review 1 spec-reviewer: the code did, undescribed. |
| 2026-11-18 | R35 | A protocol error condemns the worker: one line, one kill, the channel closed, nothing read after. | Rebuild review 1 security-reviewer, bug-reviewer: a condemned worker went on placing windows and filling the log. |
| 2026-11-18 | R37, R41, Limits (removed window) | A window the core removes releases the buffers it held, and a `frame` for a removed window is answered by `release`; R37 no longer says a buffer is released when its window is gone. | Rebuild review 1 bug-reviewer, spec-reviewer: a live worker was left holding buffers for ever and was killed for not answering. |
| 2026-11-18 | R40 | Each click on the close button sends `close`; the 3 seconds run from the first. | Rebuild review 1 spec-reviewer: the code sent one `close` however often the user clicked. |
| 2026-11-18 | Window record | The pid is the app's current worker's; the C1 controls of a title are escaped. | Rebuild review 1 bug-reviewer, security-reviewer. |
| 2026-11-18 | R2 | Hyphens of an interface's name become underscores in the output file names. | Rebuild review 1 spec-reviewer. |
| 2026-11-18 | Q1, Assumptions | The worker's `sandboxed` test runs without the sanitizers; the known risks of review 1 are recorded. A User decision entry. | The user's decision of 2026-11-18 on rebuild review 1 spec-reviewer; security-reviewer 1 to 4. |
| 2026-11-18 | Limits | The windows of one app connection may have 64 Mi device pixels in all. | Rebuild review 1 resource-leak-reviewer: the per-window limits let eight windows of 256 MiB buffers each hold 4 GiB of shared memory. A narrowing of our own rule. |
| 2026-11-18 | Q2 | A seventh harness fuzzes the helper's path check over what the seat decoder accepts, and `make update-fuzz-seeds` is named. | Rebuild review 1 security-reviewer (protocol), spec-reviewer: the old harness fuzzed `ResolveDevicePath` and the new six did not. |
| 2026-11-18 | Messages | A reconnect socket's failed `accept` prints a line and carries on. | Rebuild review 1 spec-reviewer: the line was printed and the table did not say. |
| 2026-11-18 | Smoke test (`window close`, `app killed`, `worker identities`) | `window close` says what it checks (no `test-client:` line); `app killed` no longer says `One` is still drawn, which no step reads; `worker identities` also checks each `workers/<pid>`. | Rebuild review 1 spec-reviewer, test-reviewer: rows asked for what no step observed, and the reconnect socket's group was never seen. |
| 2026-11-18 | R56 | The sandbox's header stops a big-endian build. | Rebuild review 1 security-reviewer (rest): arm64 reports one architecture for both byte orders, so the argument rules would have compared the wrong words. |
| 2026-11-18 | Smoke test (`rest`) | The 11-second rest, the kernel panic's bound and the app-killed case's absent window are tested against fakes that can fail them. | Rebuild review 1 bug-reviewer (rest), test-reviewer. |
| 2026-11-18 | R13, R52, R53, Assumptions | Each round of both sweeps starts with a `kill(-1, SIGKILL)` from a child of each identity (with its real, effective and saved ids); the fork-loop risk leaves the known risks, and a User decision entry is added. The kernel-log entry now says the descriptors can be read as well as written and share one rate limit; the helper-priority entry names niceness, scheduling policy, affinity and I/O priority. | The user's decision of 2026-11-18 on rebuild review 2 security-reviewer 1, 2 and 4: a process that forks and exits its parent in a loop changes pid faster than a sweep can list and signal. |
| 2026-11-18 | Q2, R63, Smoke test (`worker identities`) | Q2 names the two folders `ResolveDevicePath` reads on the way in; R63 says which smoke rows check which part; `worker identities` holds every `workers/<pid>` entry to the mode and group. | Rebuild review 2 spec-reviewer 3, test-reviewer 1, spec-reviewer 2: the words and the checks differed. |
| 2026-11-18 | R47 | A crash's kill already under way when R41 removes the worker's last window still prints the crash's line (and starts no new worker). | Rebuild review 3 bug-reviewer 3: the line R47 promises for a crash was lost to R41's removal. |
| 2026-11-18 | R52, R53, Init constraint, Assumptions | The kill-all children take the new `display-sweeper` identity (103) as their real and saved uid and the swept identity as their effective one, so no swept process can stop them; init waits at most 1 second, kills a stopped or late child, and counts that round as not clear. A User decision entry says so; the earlier fork-loop entry points to it. The Init constraint names `sys/sweep.c` beside `sys/pid1.c`. | The user's decision of 2026-11-18 on rebuild review 3 security-reviewer 1, bug-reviewer 1 and 2, and spec-reviewer 1: a process of the swept identity could stop the child and hang pid 1, and sweep.c signals. |
| 2026-11-18 | R13, R15 | R13 gives the helper's kill-all child its ids (the `display-sweeper` uid as real and saved, the identity's as effective), its 1-second wait, the kill of a stopped or late child and the round counted as not clear; R15 lets the helper start R13's children. | The user's decision of 2026-11-18 on rebuild review 3 security-reviewer 1, bug-reviewer 1 and 2, and spec-reviewer 2. |
| 2026-11-19 | Q4 | Q4 rises from 2,250 to 2,300 lines; a User decision entry. | The user's decision of 2026-11-19: the sweeper fix of R13 (rebuild review 3 security-reviewer 1, bug-reviewer 2) takes the helper to 2,272. |
| 2026-11-19 | R13, R52 | The 1-second wait is "about 1 second (1,000 waits of 1 ms)", as both loops count it; a child that cannot take its ids ends with status 1, and only a child that exits with status 0 is done, so a failed `setresuid` is a round not clear and not a silent "clear". | Rebuild review 4 spec-reviewer 2 (the figure) and security-reviewer 1 (the child that fails open). |
| 2026-11-19 | R13 | The helper's 5 seconds are measured by the clock from the sweep's start, not counted in rounds. | Rebuild review 4 bug-reviewer 1: a round can take about 4 s when its children are late, so a count of 100 rounds could keep the helper from accepting a core for minutes. |
| 2026-11-19 | see Now lines | The requirements that name the seat helper gain `Now: seat-helper-split ...` lines, as that spec's Requirement map says. | seat-helper-split R32. |
| 2026-11-22 | see Now lines | R1, Interfaces and messages, Scene nodes, Tree rules, Limits and R50 gain `Now: toolkit-demo ...` lines for the version 2 interface, the new kinds and rules, and the test client on version 2. | toolkit-demo R68 (build batch 1). |
| 2026-11-23 | R28, R59, Tokens | R28 and R59 gain `Now: toolkit-demo R60` lines for the `fallback` files and the new roles and durations, and Tokens a `Now: toolkit-demo R20` line for state roles, spacings and durations. | toolkit-demo R68 (build batch 2). |
| 2026-11-23 | R27, Damage | R27 and Damage gain `Now: toolkit-demo R11` lines: the worker's damage is the difference between the resolved frame and the last one. | toolkit-demo R68 (build batch 2, entry 2.7). |
| 2026-11-23 | R29 | R29 gains a `Now: toolkit-demo R21` line: buttons send region events, hit tests read the frame as shown. | toolkit-demo R68 (build batch 2, entry 2.10). |
| 2026-11-24 | R6, R31, R42, R44, Decorations, Window record, Messages | R6, R31, R42 and R44 gain `Now: toolkit-demo` lines (a full app connection keeps the newest `edited`, `rows-wanted` and `resized` and one due `ping`; no ping or mark once the app is gone; the app's not-responding mark apart from the watchdog's; the worker's ping is not the core's sync), the title bar's row of Decorations a note, the record's `state` a `not-responding` value and Messages the two app lines. | toolkit-demo R68 (build batch 4, entries 4.1 to 4.3). |
| 2026-11-26 | Out of scope, R47, Limits, Decorations, Damage, Assumptions | Out of scope, R47, Limits, Decorations, Damage and the resizing assumption gain `Now: toolkit-demo` lines for resizing: the resize area, a re-created window keeping its shown size, the `resize` and `resized` limits and the damage of a resize. | toolkit-demo R68 (build batch 6, entries 6.5 and 6.6). |
| 2026-11-26 | R38 | R38 gains a `Now: toolkit-demo R20` line: a control is hovered only while no press that began elsewhere holds the pointer. | toolkit-demo R68 (build batch 5, entry 5.1). |
| 2026-11-26 | R66 | R66 gains a `Now: toolkit-demo R71` line: the second boot's window on top is the demo's, whose `Count` button `frame time` clicks, and the demo's rows follow. | toolkit-demo R68 (build batch 7, entry 7.3). |
| 2026-11-26 | Q3 | Q3 gains a `Now: toolkit-demo Q3, Q4` line: the second boot's limits hold with the demo on screen, and `worker frame times` checks the worker's frames after the demo's rows. | toolkit-demo R68 (build batch 7, entry 7.5). |
| 2026-11-26 | R10, R20, R25, R49, R57, R62, R63, Startup file, Window record, Messages | These gain `Now: toolkit-demo` lines: `start-app` and the startup file also start the demo; roles name durations and fonts their fallbacks; the test client on version 2; the shipped startup file, the README and `make run` show the demo; the window record's state `not-responding`. | toolkit-demo R68 (build batch 7, entry 7.8). |
| 2026-11-28 | Assumptions | The helper's lines assumption gains a `Now: desktop R10, R11` line: the imports check allows libc++'s `std::filesystem`; streams stay forbidden. | desktop R67 (rebuild-1 entry 4). |
| 2026-11-28 | R52, R53 | `Now: desktop R11` lines: R53's rounds also end the processes of `desktop`, a child for each of the four; R52's end `display`'s alone. | desktop R67 (rebuild-2 entry 10). |
| 2026-11-28 | R10 | A `Now: desktop R10, R12` line: `start-test-client` and `start-bundle` in place of `start-app`. | desktop R67 (rebuild-3 entry 18). |
| 2026-11-28 | R13, R15 | `Now: desktop R11` and `Now: desktop R10, R11` lines: the sweep also ends the processes of `desktop`; the helper also starts, and opens the programs of, `start-bundle` and `start-desktop`. | desktop R67 (rebuild-3 entries 18, 19). |
| 2026-11-28 | R17, R18, R20, Startup file, Limits | `Now: desktop` lines: the connections the core makes, at most 8 taken from the socket, the desktop apart from the 16, the file's three kinds of node, and the helper's limits of 17 workers, 16 apps and one desktop. | desktop R67 (rebuild-3 entries 19, 20). |
| 2026-11-28 | R34, R39, R40, Placement | `Now: desktop` lines: windows of the desktop's kinds, a press on one, a menu bar band no frame goes above, and the dock's band in Placement. | desktop R67 (rebuild-3 entry 21). |
| 2026-11-28 | Interfaces and messages | `Now: desktop R34, R42` lines: version 3, `start` and `window` gain fields, and `screen` gives the screen's size. | desktop R67 (rebuild-3 entry 22). |
| 2026-11-29 | R41, R43, Window record | `Now: desktop` lines: R41's kill applies to an unidentified connection's worker and a stopped app's, not a found app's or the desktop's; the record has no line for a desktop window, and no focused line while a menu is shown. | desktop R67 (rebuild-3 entry 24). |
| 2026-11-29 | Scene nodes | A `Now: desktop R41, R26` paragraph: a surface's `alpha`, and a button's `hover-events` with the `hovered` messages it asks for, input events of R6's. | desktop R67 (rebuild-3 entry 27). |
| 2026-11-30 | Limits | Windows of one app connection: 256, not 8 (a `Now: desktop R53` note); the device-pixel budget stays | desktop R67 (the user's decision, 2026-11-30, with rebuild-5 entry 40). |
| 2026-11-30 | R66, Smoke test | `Now: desktop R70, Smoke test` lines: boot 1's startup file holds `desktop` first, its references are taken again, and `idle core` and the stray-process and restart checks cover the desktop. | desktop R67 (rebuild-6 entry 43). |
| 2026-11-30 | R6 | A `Now: desktop R28, R34` line: a full connection also keeps the app's `picked`, `quit`, `settings` and `reopen`. | desktop R67 (rebuild-1 project-docs-reviewer 2). |
| 2026-11-30 | R6 | The `Now: desktop R28, R34` line gives the numbers of the kept messages: one each of `quit`, `settings` and `reopen`, up to 32 `picked`. | desktop R28 (rebuild-1 spec-reviewer 2, the user's decision). |
| 2026-11-30 | R29, Interfaces and messages | A `Now: desktop R73` note and fields: `pointer`'s `time` and `region`'s `count`, with the worker's click count. Both interfaces stay at version 3. | desktop R73 (rebuild-1 bug-reviewer 3, the user's decision). |
| 2026-12-05 | fuzz quality requirement | With `FUZZ_TIME` set, the audit runs each harness for that many seconds, not 60; unset, 60. | two-instances R43 (R48). |
| 2026-12-06 | Q2 | Each fuzz harness explored runs at least 60 seconds from its seed corpus and its fuzz corpus, and an unchanged harness replays them instead; `FUZZ_ALL=1` explores every harness | fuzz-memory R1 to R6, R20. |
| 2026-12-07 | Scene nodes | A `Now: text-editor` paragraph: the `text-area` kind, childless, its text set only by `set-area-text` | text-editor R38. |
| 2026-12-09 | R28, R36, R38, R39, R46, R62, R63, R66, Assumptions, User decisions | `Now: system-settings` lines: the card is removed, the screen behind the windows is `desktop.background`, a key with no window focused goes to no worker, and `start` and `variant` gain the theme right's fields | system-settings R27. |
| 2026-12-13 | R55, R58 | Each gains `Now: mutation-scope R36.` (every bats test, and the checks that ran them, were removed) | mutation-scope R40 |
| 2026-12-13 | Smoke test | The introduction gains `Now: smoke-speed R2.` | smoke-speed smoke-speed R15. |
| 2026-12-13 | Smoke test | `Now: system-settings R30` lines: the rows run in `light`, and `theme to a stopped app` clicks System Settings' switch | system-settings R30, R27 (build batch 6). |
| 2026-12-13 | Scope, R1, R21, R56, R57, R62, Q4, Constraints | Paths moved by source-layout. | source-layout R14. |
| 2026-12-14 | R6 | `Now: spreadsheet R34.` lines: a full connection keeps a grid's events and cell answers | spreadsheet R34 (build batch 2). |
| 2026-12-16 | Interfaces and messages | A `Now: toolkit-parts R14` line: `app` version 8 and `worker` version 7 | toolkit-parts R14, R2 (build batch 2). |
| 2026-12-18 | R39, Window record | `Now: toolkit-parts` lines for the panel window and the pop-up fields | toolkit-parts R2 (rebuild-1 project-docs-reviewer) |
| 2026-12-21 | R2, Q4, Schema files | `Now:` lines for pinned-folders R18: the schema's optional `namespace` and the codec types in the service kit | pinned-folders build 1 (R47) |
| 2026-12-22 | Interfaces and messages | A `Now: toolkit-showcase` line: the `app` interface is version 9 and `worker` version 8, with the new node kinds, fields and messages | toolkit-showcase Q2, R9, R12, R17, R22 to R25, R47 (build batch 1, entry 1.2) |
| 2026-12-23 | Scene nodes, Tree rules | `Now: toolkit-showcase` lines: the divider and the tooltip, and the rules of `set-divider`, `scroll-to` and `set-tooltip` | toolkit-showcase R9, R12, R47 (build batch 2, entries 2.4 to 2.7) |
| 2026-12-25 | R6, Interfaces and messages, Scene nodes | `Now: toolkit-polish` lines: a full connection also keeps the newest `area-caret` of each text area (R44); the `app` interface is version 10 and `worker` version 9; the nodes' own enabled setting, inner-selection focus, focus ring setting, label link, overlay with its half-width cap, chosen corners and edges, the caret report and the checkable item's role | toolkit-polish R41 (build batch 4, entry 4.1) |
| 2026-12-29 | Interfaces and messages | A `Now: file-tracking Menu protocol` line: the `app` interface is version 12 and `worker` version 11, with the menu lists in batches | file-tracking entry 33 |
| 2026-12-29 | R6 | A `Now: file-tracking R46` line: a full connection keeps the app's input to fields, areas and grids in order, up to 1,024 | file-tracking entry 26 |
| 2026-12-30 | R6, Interfaces and messages, Limits, Window record | `Now: steadier-speed-checks` lines: a full app connection keeps up to 16 settle pings in order; `worker` version 12 with `settle` and `settled`; a `settled` needs a `settle` outstanding to that worker; the `<input>` and `<settled>` columns of the window record | steadier-speed-checks R19, R20, R21 (build batch 10, entry 10.1) |
| 2026-12-31 | R6 | The `Now: steadier-speed-checks` line: the worker holds at most 16 settle pings, and a settle past that is covered by the newest, not dropped | steadier-speed-checks R19 (rebuild-1 review, architecture-reviewer 1, security-reviewer 1) |
| 2026-12-31 | Smoke test, Assumptions | The row `worker killed` marks the kernel log before the kill and checks the core's entry 0 to 2 seconds after the mark by the log's stamps; an assumption on the two clocks | smoke-flakes R8 |
| 2026-12-31 | R6, Interfaces and messages, Scene nodes | `Now: canvas-slider` lines: kept input on sliders and pointer areas, modifiers on `pointer`, optional `set-surface` pixels and sizes to 32,768 | canvas-slider R33, entry 7.7 |
| 2026-12-31 | R33 | A `Now: canvas-slider R9` line: a new core channel ends every press held | rebuild-3 project-docs-reviewer 1 |
| 2027-01-01 | R6, Interfaces and messages, Scene nodes | `Now: controls-state-in-app-part-1` lines: `app` version 14, and the divider drawn only | controls-state-in-app-part-1 R23 |
