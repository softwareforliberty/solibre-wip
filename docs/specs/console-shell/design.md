# Design: console-shell

## Kind of software

Two kinds, as in `docs/specs/filesystem-hierarchy/design.md` (the old
design), whose structure this design extends:

- **OS components** (the OS components guide): the edition init becomes a
  small PID 1 supervisor, a system service with a pure core, thin `sys/`
  edges and steps that reach Linux only through `sys/`.
- **Build tooling** (the rules for all software, scaled to scripts): the
  fetch helper, the release record, the Makefile rules for musl, Bash and
  toybox, the QEMU launcher and the smoke test's serial session.

## Approach

Each `get.sh` hands its pinned release to one POSIX sh helper, which
verifies, extracts and runs a Python tool, `vendortree`, to write the
release record; the same tool compares a tree with its record for the
audit. musl is
built first and installed into a prefix under `build/obj`, and its own
`musl-gcc` wrapper links Bash (built out of tree, in a fresh tree each
time) and toybox (built in a copy). Each component is one stamp rule whose
outputs are installed into `build/obj/bundles/` only when their content
changes, so the edition image rebuilds only for new bytes (R15). The
Makefile owns every bundle id and file name, and passes them to the init
as `-D` macros, as it does `SOLIBRE_INIT_BUNDLE`.

After the banner the edition init runs a supervisor loop: a pure core
decides which console's shell to start and when; the steps carry the
decisions out through new `sys/` edges for spawning, reaping, waiting on
signals and shutting down. The smoke test drives `ttyS0` over two FIFOs
that QEMU's `-serial pipe:` reads and writes.

Alternatives considered, each an unattended decision:

- **Waiting for events:** the shutdown signals and `SIGCHLD` are blocked
  and taken with `sigtimedwait`, whose timeout is the next respawn. Not
  chosen: `signalfd`, one more fd to own and keep from the shells (R28)
  for no gain over one blocking call; handlers with a self-pipe, an fd and
  async code.
- **Reporting a start failure from the child:** `fork`, then a close-on-exec
  pipe the child writes its errno to before `_exit(127)`; an empty read
  means `execve` succeeded. Not chosen: `posix_spawn`, which can't make a
  controlling terminal; `vfork`, whose child may call only `execve` or
  `_exit`, too little for R28's setup.
- **Where the shutdown table lives:** one `static const` table in the steps,
  row for row the spec's [Shutdown](spec.md#shutdown): signal, message,
  `reboot(2)` command. The edges take signal numbers and commands as plain
  `int`s. Not chosen: an enum converted in two edges, two tables for one
  fact.
- **Console names:** `console_open_active`, which already reads the active
  consoles file once at start, keeps the names it read (R27). Not chosen: a
  second read when the shells start.
- **The `PATH` bundles:** one Makefile list, `SHELL_PATH_BUNDLES`, joined
  by the Makefile for Bash's compiled-in `PATH` and passed to the init as
  an initializer macro, so both read one ordered list. Not chosen: a C
  table beside a Make variable.
- **Release record:** `tools/vendortree/`, a package laid out as
  `tools/pathgen/` is, with a pure core and `__main__` as the edge, under
  the project's pytest, coverage and mutation gates. Not chosen: one
  script in `scripts/`, which no import rule can keep I/O out of and no
  Python gate covers; `find` and `sha256sum` in sh, whose comparison needs
  a join no POSIX tool does cleanly.
- **Bash's build tree:** removed and configured again on every rebuild, so
  `bash` is linked once per tree and `BASH_VERSION` keeps its `(1)` (R10).
  Not chosen: an incremental tree, whose build counter climbs.
- **Kernel headers for toybox:** the kernel's own `headers_install` into
  `build/obj/kernel-headers`, from a kbuild tree of its own and keyed on
  the kernel's pinned version only (R14). Not chosen: the image's
  `linux-libc-dev`, which isn't the vendored kernel; the kernel's tree
  `build/obj/kernel`, which the kernel's rule writes at the same time
  under `-j`.
- **Headless serial channel:** `-serial pipe:<base>`, two FIFOs made with
  `mkfifo`. Not chosen: a unix socket, which needs `nc` or `socat` on the
  host; `-serial pty`, whose device name must be read back from QEMU.
- **Vendor volumes in the audit:** the audit builds the same mounts the
  Makefile does from `vendor/*/*/get.sh`, and a gate test keeps its prefix
  equal to `VOLPFX`, as `BATS_PATHSPEC` is kept equal. Not chosen: a new
  public make target the user didn't ask for.
- **Spotting a step that ran:** one `build-steps` rule in
  `scripts/check-lines.sh`, matched against the commands make echoes, shared
  by `make_noop_build.bats` and the audit. Every step of the new components
  names its work folder, `build/obj/<component>/`, so the rule needs one
  term for them. Not chosen: `make --trace`, which the kernel's sub-make
  floods; comparing file times, which the kernel's relink defeats.

## Components

### Fetching: `scripts/fetch-release.sh`, `vendor/*/*/get.sh`, `.gitignore`

- **Job:** R1 to R6.
- **Depends on:** `curl`, `gpg` and `gpgv`, `sha256sum`, `tar`, and
  `vendortree`.
- **Interface:**
  - `fetch-release.sh <package dir> <name> <version> <url> <sha256>
    [<signature url> <fingerprint>]`. With a signature it uses
    `<package dir>/signing-key.asc`, refusing an empty pinned fingerprint
    and a key file that holds anything but one primary key with the
    pinned fingerprint, and checks with `gpgv` against a keyring, in a
    `mktemp -d` `GNUPGHOME`, holding only that key. It asks
    `vendortree has-record` whether R3's record is there. It prints exactly the
    [get.sh output](spec.md#getsh-output) lines, checks the case
    probe first, verifies into the temporary folder, then empties `src/`,
    extracts with `--strip-components=1`, writes the record, and writes
    `src/.get-version` last.
  - Each `get.sh` is a header comment, the pins as variables, and one
    `exec sh` of the helper. The kernel's keeps its pins and passes no
    signature (R6).
  - `.gitignore` gains `!/vendor/*/*/signing-key.asc`.

### Release record: `tools/vendortree/`

- **Job:** the record's format and the pristine comparison, the only copy
  of either (R2, R3's readable record, R7).
- **Depends on:** the Python standard library.
- **Interface:** run as `$PYTHON -m tools.vendortree` from the
  repository root, as the Makefile runs `pathgen`. Typed for `mypy --strict`.
  - `record.py` (core): `Entry(kind, mode, digest, path)`, a frozen
    dataclass; `format_record(entries) -> str`; `parse_record(text) ->
    list[Entry]`, raising `ValueError` on a malformed line; and
    `compare(src, recorded, actual) -> list[str]`, the
    [Pristine check](spec.md#pristine-check) lines for one tree, empty when
    it's pristine. A record line is `<kind> <mode> <digest> <path>`, sorted
    by path bytes, where kind is `f`, `d` or `l`, mode the octal permission
    bits, digest the SHA-256 of a file's content or of a link's target, `-`
    for a folder.
  - `__main__.py` (edge): `record SRC` walks `SRC`, every entry but the
    stamp and the record, hashes it and writes `SRC/.get-release`;
    `has-record SRC` exits 0 when the record is there and parses, and 1
    otherwise; `check SRC...` sorts its `SRC` arguments by path bytes, as
    `compare` sorts entries, then reads each record, walks and hashes the
    tree, prints `compare`'s lines tree by tree and exits 1 on any
    difference, a missing or unparsable record giving the `no release
    record` line. Nothing else names the record's file.

### Our side of the bundles: `src/libraries/org.libc.musl/`, `src/commands/org.gnu.bash/`, `src/commands/net.landley.toybox/`

- **Job:** R11, R19, R21, R22, R24.
- **Interface:**
  - Each holds `manifest.kdl` (R19).
  - `src/libraries/org.libc.musl/build.mk` and `src/commands/org.gnu.bash/build.mk`: make
    fragments that set only that component's variables: musl's configure
    arguments and ABI major (`1`); Bash's configure arguments
    (`--without-bash-malloc`, `--disable-nls`, cross mode on both
    architectures), configure cache values (`/dev/fd`, `/dev/stdin`,
    `confstr`), and `CPPFLAGS` (`DEFAULT_PATH_VALUE`,
    `STANDARD_UTILS_PATH`, the bundled termcap's file macro), built from
    `paths.mk` and the bundle constants. They hold no rule.
  - `src/commands/org.gnu.bash/profile` (R21), with a `# shellcheck shell=bash`
    line, and `src/commands/org.gnu.bash/termcap`
    ([Terminal description](spec.md#terminal-description)).
  - `src/commands/net.landley.toybox/config`: the `CONFIG_*=y` lines of R11 and
    toybox's global options, with a comment per
    [Disabled applets](spec.md#disabled-applets) row.

### Build: the Makefile

- **Job:** R8 to R17, R20.
- **Depends on:** `paths.mk`, the two fragments, the vendor sources.
- **Interface and rules:**
  - Build-wide constants join the existing ones: `MUSL_BUNDLE`,
    `BASH_BUNDLE` and `TOYBOX_BUNDLE` (the `src/` folder names),
    `BASH_COMMAND := bash`, `BASH_PROFILE := profile`,
    `BASH_TERMCAP := termcap` (which the Bash fragment's `TERMCAP_FILE`
    uses too) and
    `SHELL_PATH_BUNDLES := $(BASH_BUNDLE) $(TOYBOX_BUNDLE)`. Each bundle
    has one list of `<file>:<mode>` words, from which both its install
    prerequisites and its staging in `STAGE_EDITION` are derived.
    `INIT_CPPFLAGS` gains `SOLIBRE_BASH_BUNDLE`, `SOLIBRE_BASH_COMMAND`,
    `SOLIBRE_BASH_PROFILE` and `SOLIBRE_SHELL_PATH_BUNDLES`, the last a
    comma-joined list of string literals.
  - `command_bundle` and `library_bundle` turn a bundle id into its
    hierarchy path from the `paths.mk` formats, and `edition_relative`
    drops `SOLIBRE_PATH_SYSTEM_CURRENT/`, so `INIT_DIR` and every new
    bundle use one rule.
  - Each component is one rule on a stamp `$(call stamped,<component>)`,
    whose outputs follow it with `$(NO_COMMAND)`, as the UKI does. Its
    recipe removes `build/obj/<component>/`, builds there, installs each
    output into the bundle's folder under `build/obj/bundles/` with
    `INSTALL_TO`, and touches the stamp. The prerequisites are R14's
    inputs: the component's `src/.get-version`; its fragment or config
    file; `build/obj/settings/<component>`, a FORCE file holding the
    expanded settings, installed only when changed; for Bash and toybox,
    musl's stamp; and for toybox, the kernel headers' stamp.
  - **Kernel headers:** a stamp rule of the same shape, on the kernel's
    `src/.get-version` alone, whose recipe runs the kernel's
    `headers_install`, which needs no `.config`, with its own kbuild tree:
    `make -C $(KSRC) O=$(CURDIR)/build/obj/kernel-headers/obj ARCH=$(ARCH)
    headers_install INSTALL_HDR_PATH=$(CURDIR)/build/obj/kernel-headers`.
    It never uses `KMAKE`'s `O=$(KOBJ)`, so it shares no folder with the
    kernel's rule.
  - **musl:** configured from `build/obj/musl/` with
    `CC=x86_64-linux-gnu-gcc`, `--syslibdir` the musl bundle's path and
    `--prefix=$(CURDIR)/build/obj/musl/prefix`; built, then installed there.
    Outputs: `libc.so` and `COPYRIGHT`. The install writes nothing outside
    `build/obj` (spike).
  - **Bash:** `vendor/.../src/configure` run from `build/obj/bash/` with
    `CC` the prefix's `musl-gcc` and the fragment's settings; outputs
    `bash` and `COPYING`.
  - Each bundle's `manifest.kdl`, and Bash's `profile` and `termcap` (R14's
    copied files), go into the bundle by their own `INSTALL_TO` rules, on
    no stamp, so editing one restages its bundle without compiling
    anything.
  - **toybox:** `cp -a` of the source, its stamp and record included, to
    `build/obj/toybox/`, our config
    added as its `.config`, then toybox's `make` with `CC` the `musl-gcc`
    and `-isystem` the kernel headers, and `make install_flat` into a
    folder of the work tree. Outputs: `toybox` and `LICENSE` into the
    bundle's folder, and `build/obj/toybox-applets`, the sorted names of
    the links `install_flat` made, by `INSTALL_TO` outside every bundle
    folder, so each folder under `build/obj/bundles/` holds exactly its
    bundle's image files.
  - **Edition image:** depends on every file under `build/obj/bundles/`,
    `build/obj/toybox-applets` and the init. `STAGE_EDITION` copies each
    bundle folder as it is with `install -m` into a fresh stage, adds the
    loader link to `libc.so` and one link to `toybox` per
    `toybox-applets` line, then `mkfs.erofs` as now (R17).
  - `_vendor` exports `PYTHON` (the venv's) for the helper.

### Build environment: `Dockerfile`

- **Job:** R16, Q4.
- **Interface:** pinned `gnupg` and `gpgv` join the main package `RUN`, with
  `tools.bats` cases `gpg runs` and `gpgv runs`. `infocmp` and the `linux`
  and `vt100` entries come from the base image's `ncurses-bin` and
  `ncurses-base`; the spike confirms them, and if they're absent they join
  the list with a case of their own.

### Init core: `core/ttys` and `core/supervisor`

- **Job:** R27's mapping, R28's `TERM`, and the supervisor's decisions
  (R29 to R32, R34), with no I/O and no allocation.
- **Depends on:** the C standard library and other core headers.
- **Interface:**
  - `ttys.h`: `ttys_shell_name(const char *console)` returns `tty1` for
    `tty0` and the name otherwise; `ttys_term(const char *console)` returns
    `linux` for `tty` followed only by digits and `vt100` otherwise.
  - `supervisor.h`: `struct supervisor` holds up to `SUPERVISOR_MAX` (8)
    slots, each a console name of under `SUPERVISOR_NAME_BYTES`, a pid (0 when none), a given-up flag and
    its last start time in milliseconds, and a stopping flag.
    - `supervisor_init(struct supervisor *, const char *const *names, size_t n)`
      maps each name and drops repeats, keeping file order; it takes the
      first `SUPERVISOR_MAX` names and ignores the rest (R27).
    - `supervisor_next(const struct supervisor *, long long now_ms, size_t *slot, long long *wait_ms)`
      returns `SUPERVISOR_START` with a slot to start now,
      `SUPERVISOR_WAIT` with the wait until the earliest due start (−1
      for none), or `SUPERVISOR_NONE_LEFT` when every slot is given up
      (R30). A slot is due 1000 ms after its last start (R31), and none is
      while stopping (R34).
    - `supervisor_started(sup, slot, long pid, long long now_ms)`,
      `supervisor_failed(sup, slot)`, which gives the slot up (R29),
      `bool supervisor_ended(sup, long pid)`, false for a pid that is no
      slot's, changing nothing (R32), and `supervisor_stop(sup)`.

### Init edges: `sys/process`, `sys/events`, `sys/pid1`, `sys/console`

- **Job:** the Linux side of the supervisor. Each returns a negative errno
  and prints nothing, apart from `console`.
- **Interface:**
  - `process.h`: `struct process_start` holds the terminal's path, the
    program, `argv`, `envp`, the working folder and the umask.
    `process_spawn(const struct process_start *, pid_t *pid)` forks; the
    child sets every signal to its default and unblocks all, calls
    `setsid`, opens the terminal read-write with `O_NOCTTY`, makes it the
    controlling terminal with `TIOCSCTTY` and 1 (taking it from another
    session), duplicates it onto fds 0 to 2, closes it if above 2, sets
    the folder and umask and calls `execve`. A failure in the child is
    written to the pipe; the parent then reaps that child and returns the
    errno, which is R29's start failure. `process_reap(pid_t *pid)`
    returns 1 with a reaped pid, 0 when no child has ended, or `-ECHILD`
    when init has none.
  - `events.h`: `events_setup(const int *signals, size_t n)` blocks those
    and `SIGCHLD` (R25). `events_wait(long long timeout_ms, struct event *)`
    returns 0 with `kind` `EVENT_CHILD`, `EVENT_SIGNAL` and its `signal`,
    or `EVENT_TIMEOUT`; −1 waits forever. `long long events_now_ms(void)`
    reads the monotonic clock.
  - `pid1.h` gains `pid1_signal_others(int sig)` (`kill(-1, …)`),
    `pid1_power(int command)`, which syncs and calls `reboot(2)` and
    returns its errno if it returns, and `pid1_idle(void)`, the
    never-returning `pause()` loop. `pid1_finish` becomes
    `pid1_power(RB_POWER_OFF)` when `poweroff` is set, then `pid1_idle()`,
    so `pid1_power` is the only caller of `sync` and `reboot`.
    `pid1_console_level(int level)` calls `klogctl(8, NULL, level)`
    (`SYSLOG_ACTION_CONSOLE_LEVEL`, which no userspace header names) and
    returns 0 or the negative errno (R42). These stay out of natively
    tested files, as they would signal, stop or quiet the test host.
  - `console.h`: `struct console` gains `names[CONSOLE_MAX][CONSOLE_NAME_BYTES]`
    and `named`, the names read from the active consoles file, in file
    order, of its first 8 words, kept whether or not they opened, a word
    of `CONSOLE_NAME_BYTES` (32) or more skipped (R27; none when the
    file can't be read), and `paths[CONSOLE_MAX][CONSOLE_PATH_BYTES]`
    (128), the device path each fd was opened on (empty for the starting
    fd 1).
    `console_open_from(struct console *, const char *active_file, const char *devices)`
    reads the names from `active_file` and opens `<devices>/<name>` for
    each kept name only, never for a skipped word;
    `console_open_active` only calls it with the kernel's active file and
    `SOLIBRE_PATH_VIRTUAL_DEVICES`, so the native test can pass its own.
    `console_device(char *out, size_t size, const char *name)` joins a
    name onto `SOLIBRE_PATH_VIRTUAL_DEVICES` for the steps.
    `console_vsay` repeats a write that fails with `EIO` through a
    descriptor it opens on that fd's `paths[]` entry for the line and then
    closes (R41).

### Console shell steps: `steps/console-shells`, `steps/edition-init-steps.c`

- **Job:** R25 to R35 and R42, and the only place their message texts live.
- **Depends on:** `sys/` and the core; the step allowlist doesn't grow.
- **Interface:**
  - `console_shells_prepare(const struct pid1 *)` makes the temp folder,
    `SOLIBRE_PATH_VIRTUAL_RUNTIME_MACHINE_BUNDLE_FMT` of the Bash bundle,
    with `rootfs_mkdir_parents(…, 0700)`, then calls `events_setup` with
    the shutdown table's signals, failing the boot with R25's texts, then
    `pid1_console_level(4)`, printing R42's line on a failure.
  - `console_shells_supervise(const struct pid1 *)` never returns. It
    fills a `struct supervisor` from `con.names`, the file checking at
    compile time that `CONSOLE_MAX <= SUPERVISOR_MAX` and
    `CONSOLE_NAME_BYTES <= SUPERVISOR_NAME_BYTES` with C99
    negative-array-size `typedef`s, then loops: start every
    due slot; fail the boot on `SUPERVISOR_NONE_LEFT`; otherwise wait,
    reap every ended child into `supervisor_ended` on `EVENT_CHILD`, and
    carry out the table's row on `EVENT_SIGNAL`.
  - Starting a slot builds the device with `console_device`, `argv`
    `bash --rcfile <Bash bundle>/<profile>` and the five-variable
    environment of [Console shell](spec.md#console-shell) in fixed
    buffers, the bundle paths from `paths.h` formats and the `-D` macros,
    `PATH` from `SOLIBRE_SHELL_PATH_BUNDLES`, the folder
    `SOLIBRE_PATH_ROOT` and umask 0022. A failure prints R29's line with
    `console_say` and calls `supervisor_failed`.
  - Shutdown (R33): `console_say` the message, `supervisor_stop`,
    `pid1_signal_others(SIGTERM)` then `SIGHUP`, then wait and reap until
    `process_reap` gives `-ECHILD` or 3000 ms have passed, ignoring other
    requests (R34), then `SIGKILL`, `pid1_power` and `pid1_idle`.
  - `session_finish` keeps old R32's power-off path (R26) and otherwise
    calls the two in turn.

### Fake edges: `src/commands/org.solibre.init/tests/fakes/`

- **Job:** every new `sys/` function, with the real signature, scripted
  and recorded in `fake.events`.
- **Interface:** `struct fake` gains a fake clock (`now_ms`); a script of
  up to 16 events, each with the time it arrives; spawn results (a pid or
  an errno, per call); reaped pids; and `events_err` for `events_setup`
  (`rootfs_mkdir_parents` is already scripted). `events_wait` advances the clock to the next event or by its
  timeout; with the script spent and no timeout it records `idle` and
  `longjmp`s back, as `pid1_finish` does. `process_spawn` records
  `spawn <tty> <program> <argv…> | <envp…> <folder> <umask>`;
  `pid1_signal_others`, `pid1_power`, `pid1_console_level` (with
  `level_err` for its result) and `pid1_idle` record and the last
  `longjmp`s. `console_device` joins as the real one does.

### Host runner: `scripts/qemu.sh`

- **Job:** R36, R37's channel.
- **Interface:** `--serial-pipe <base>` runs headless like `--serial`,
  with `-serial pipe:<base>`; the caller makes `<base>.in` and
  `<base>.out` with `mkfifo`. `--serial` and the window are unchanged.

### Smoke test: `scripts/smoke-test.sh` and `scripts/serial-session.sh`

- **Job:** R37 and [Smoke test](spec.md#smoke-test).
- **Depends on:** Bash 4.4, `mkfifo`, `sed`, `grep`, as now.
- **Interface:**
  - `serial-session.sh`, sourced, the session protocol only:
    `session::open <base> <log> <pid>` starts a `cat` of `<base>.out` into
    the log, opens `<base>.in` for writing on a global fd and keeps the
    pid of the guest's process, whose exit ends a wait; `session::send
    <printf format>`; `session::await <offset> <seconds>` waits for the
    prompt after a byte offset in the log, stopping early on QEMU's exit,
    `init: error:` or `Kernel panic`, and leaves the step's stripped output
    and raw output in globals, ending after `<seconds>` by the clock or by
    the count of looks, whichever comes first; `session::drain <offset>`
    waits for the reader to end at the guest's exit and leaves everything
    after the offset in the same globals; `session::strip` drops carriage
    returns and `ESC [` sequences; `session::close` stops the reader and
    closes the fd. The looks are `SESSION_POLL` apart (0.25 s, shorter
    when a test sets it), and the job control step's pause before Ctrl-C
    is `JOB_SETTLE`.
  - `smoke-test.sh` keeps the artifact and firmware checks, the old UEFI
    checks and the mount table, now run on the session's log. The session
    is an ordered array of `label|function` entries, one small function
    per step, using `session::*` and a `step_has_line` check; after a
    failure, every later label prints `FAIL` without sending, and QEMU is
    stopped. The boot has no stop pattern of its own. `TIMEOUT`
    bounds only `shell prompt`; each later step uses 15 s
    (`STEP_TIMEOUT`), except `job control` and `shell restarts`, which
    wait 5 s for their prompt; `powers off` waits up to 30 s
    (`POWEROFF_TIMEOUT`) for QEMU to exit. The three whole-log checks follow.
    The direct boot keeps `--serial` and adds `no shell`.

### Gates and tests: `scripts/check`, `scripts/audit`, `scripts/check-lines.sh`, `tests/`

- **Job:** run [Testing](#testing) and enforce the
  [boundary rules](#boundary-rules) (Q3, Q5).
- **Interface:**
  - `check-lines.sh` gains `build-steps` (the old `expensive` pattern,
    and `build/obj/(musl|bash|toybox|kernel-headers)/`, the slash keeping
    `build/obj/toybox-applets` out), `fetch`
    (`curl`, `gpg`, `sha256sum`, `tar`) and `pid1-only` (a call of `kill`
    or `reboot`).
  - `scripts/check`: `src/commands/org.gnu.bash/profile` joins the shell files;
    `src/*/*/build.mk` joins R9's files; a `fetch` check over
    `vendor/*/*/get.sh` and a `pid1-only` check over `sys/process.c`,
    `sys/events.c` and `sys/console.c`; the `# No guide` lines add `*.asc`,
    `src/commands/net.landley.toybox/config` and `src/commands/org.gnu.bash/termcap`, as the
    audit's do.
  - `scripts/audit`: `vendor_volumes` prints the read-only mounts;
    `build outputs` uses them; after `build`, `check 'vendor sources
    pristine'` runs `vendortree check` over every source in the
    container with them, and `check 'no-change build'` runs `make build`
    and fails when `check-lines.sh build-steps` matches its output.
  - `gcovr.cfg` adds `sys/process.c`, `sys/events.c` and `sys/console.c`.
  - `pyproject.toml` adds `tools/vendortree/tests` to pytest's `testpaths`,
    `tests` to its `pythonpath` (for `import_rule`) and
    `--import-mode=importlib` to its `addopts`, so the two folders'
    same-named `test_imports.py` don't clash, `tests` to mypy's `mypy_path`
    with `explicit_package_bases` for the same reason, and
    `tools/vendortree` to coverage's `source`; mutmut (`tools/`) and
    vulture (`tools`, `tests`) already cover it. The Makefile's test rule
    runs pytest over both test folders.
  - `tests/support/import_rule.py`: pathgen's `imported_names` and `is_import_of`
    moved out of `tools/pathgen/tests/test_imports.py`, with `imported_names`
    taking the package name for relative imports; both packages'
    `test_imports.py` import it and declare only their core modules and
    forbidden names.

### README

- **Job:** R40.

### Earlier documents

The builder edits them in the commits that implement each part:

- `docs/specs/filesystem-hierarchy/spec.md`: R38's four changes, with a
  change log row naming console-shell R38.
- `docs/specs/filesystem-hierarchy/design.md`: `pid1_finish` "idles in
  `pause()`" becomes "idles in `pid1_idle`"; State and concurrency's
  "Neither program forks or installs signal handlers" becomes "The early-boot
  stage neither forks nor handles signals; the edition init's supervisor is
  described in `docs/specs/console-shell/design.md`"; Flows' "the banner and
  finish (R32)" gains "then the console shells (console-shell R25)"; a
  change log row for each.

## Boundary types

- **Makefile to C:** the bundle ids, `bash`, `profile` and the `PATH`
  bundle list as `-D` macros. **Makefile to Bash's configure:** arguments,
  cache variables and `CPPFLAGS`, expanded from `paths.mk`.
- **get.sh to the helper:** positional arguments. **Helper and audit to
  `vendortree`:** a source path; the record file's lines, which only
  `vendortree`'s core parses. **Its edge to its core:** `Entry` values
  and strings.
- **Kernel to the init:** the active consoles file's words, copied into
  `struct console`'s fixed names; signals, turned into `struct event` by
  `events_wait`; wait statuses, of which only the pid crosses.
- **Core to steps:** slot indexes, `long` pids, `long long` milliseconds and
  `enum supervisor_next`. The steps convert `pid_t`.
- **Steps to `process_spawn`:** `struct process_start`, strings the steps
  own for the call.
- **Smoke test to QEMU:** bytes on two FIFOs; the log file the reader
  appends to is all the checks read.

## Flows

- **`make vendor`:** each `get.sh` → the helper: case probe, stamp and
  record (R3), download, signature, SHA-256 (R4), empty, extract, record,
  stamp (R2, R5, R6).
- **`make build`:** paths; kernel and kernel headers; musl (R9); Bash
  (R10) after musl and toybox (R8, R11) after musl and the kernel
  headers; the bundle files, installed
  when changed (R15); the init; the edition image (R17 to R20) when a
  bundle file or the init changed; then the old steps. A no-change build
  runs only the FORCE files' comparisons (R13).
- **Boot, after the banner:** `session_finish`: with `poweroff`, R26.
  Otherwise `console_shells_prepare` (R25), then `console_shells_supervise`:
  `ttyS0`, then `tty1` (R27); each start (R28, R29); `EVENT_CHILD` reaps
  and frees slots, which start again when due (R31, R32); all given up is
  the boot failure (R30); a shutdown signal runs R33 and R34.
- **Smoke test:** artifacts and firmware, the scratch disk, the FIFOs, the
  UEFI boot: first prompt within `TIMEOUT`, the session steps, `poweroff`
  and QEMU's exit; the old and whole-log checks; the direct boot (R37).
- **Audit:** `build`, `vendor sources pristine` (R7), `no-change build`
  (R13), `build outputs` (R12, R14, R17 to R20, R39), `smoke test`, then
  the existing checks.

## State and concurrency

- **Init:** single-threaded. The `struct supervisor` lives in
  `console_shells_supervise`'s frame, the only code that changes it. The
  shutdown signals and `SIGCHLD` are blocked from R25 on and taken only by
  `events_wait`, so no handler runs and no call is interrupted. A boot
  failure after R25, and a `reboot(2)` that returns, idle in `pid1_idle`
  with them blocked, so init reaps nothing and no request reaches it
  (R32 to R34). Every fd init opens is
  close-on-exec; the spawn pipe lives only for one call.
- **Build:** each component's work folder belongs to its stamp rule alone,
  the kernel headers' included, so `-j` runs the kernel, the kernel
  headers and musl side by side, then Bash and toybox. Vendor sources are
  read-only in every run but `_vendor`.
- **Smoke test:** the reader process and the write fd are globals, ended by
  the `EXIT` trap with QEMU.

## Errors

- **Init:** the core returns results, the edges negative errnos. The steps
  turn them into text: R25 and R30 through `pid1_fail`, R29 through
  `console_say` (no `error:`, not a boot failure).
- **Fetch helper:** the [get.sh output](spec.md#getsh-output) errors on
  stderr and exit 1, with `src/` untouched until verification passes.
  `vendortree` prints the pristine lines and exits 1; a usage error
  exits 2.
- **Build:** a failing tool's own message; the recipe removes partial
  outputs and the stamp is touched only after success.
- **Smoke test:** `PASS` and `FAIL` lines, the logs and `SMOKE TEST
  FAILED`, as now.

## Dependencies

- **musl** (latest stable, MIT): the C library and loader, vendored.
- **Bash 5.3** (GPLv3+): the shell, vendored, unpatched.
- **toybox** (latest release, 0BSD): the commands, vendored.
- **GnuPG** (`gpg`, `gpgv`): the signature checks (R2, R16).
- **ncurses** (`infocmp`): the terminal description test, from the base
  image.
- **Guides:** none beyond the brief's. The toybox config, the termcap file
  and the keys have no guide (Q5).

## Testing

- **Gate:**
  - Core: `core/test_ttys.c` (R27's mapping, `TERM`) and
    `core/test_supervisor.c` (repeats, order, names past
    `SUPERVISOR_MAX` ignored, 1000 ms due times, give-up,
    none left, foreign pids, stopping).
  - Steps: `steps/test_console_shells.c` against the fakes: each R25 text;
    the exact `spawn` events for `ttyS0` and `tty1`; a start failure's line
    with the other console unaffected (R29); R30 with no names, an
    unreadable file, and every start failing; a respawn waiting out the
    second (R31); a reaped stranger changing nothing (R32); each shutdown
    row's events in R33's order, a second request ignored, a shell ending
    in shutdown not restarted, and `pid1_idle` after `pid1_power` fails;
    a boot failure after R25 (R30's) ending in the idle with no later
    `events_wait` or `process_reap` (R34);
    `session_finish` with `poweroff` starting nothing (R26) and leaving
    the console log level alone; `console-level 4` after `events-setup`,
    and its failure's line with no boot failure (R42).
    `test_edition_init_steps.c`'s run-order case ends in the new steps.
  - Native edges, in the gate's container: `sys/test_process.c` spawns
    its own binary (`--child-report`) on a pseudo-terminal and reads back, over the master, its
    session, controlling terminal, fds, signal mask and dispositions,
    umask, folder and environment (R28); a missing program and an
    unopenable terminal return their errno with the child reaped (R29);
    `process_reap` gives `-ECHILD` with no children. The clause of R28
    that takes the terminal from a session that still holds it (the `1` of
    `TIOCSCTTY`) has no test: stealing needs `CAP_SYS_ADMIN`, which the
    gate's container lacks (tried; the spawn fails with `EPERM`). The
    clause's behaviour is shown only by the real boot, where the shell
    starts on a console that init's own session never held. Q2's 3 seconds
    are likewise measured by hand: the smoke step allows 5 s and its test
    shows only that the restart decision waits 0 ms. `sys/test_events.c`
    blocks a signal, raises it and gets `EVENT_SIGNAL`, a child's exit as
    `EVENT_CHILD`, and a timeout; and, after `events_setup` with no wait,
    shows a raised shutdown signal and a child's exit staying pending
    (`sigpending`) and the child a zombie, which is how the idle after a
    boot failure reaps nothing and ignores requests (R34).
    `sys/test_console.c` (new), linked with `sys/files.c` as
    `sys/test_blockdev` is, calls `console_open_from` with an active file
    in its scratch folder naming pseudo-terminal slaves as `pts/<n>`,
    relative to `/dev` as the devices folder (`path_join` takes only a
    relative name), and covers every line of `console.c` but the
    compiled-in path's join failing and `snprintf` failing, which can't
    happen, and the reopened write failing: `console_init`'s
    fd 1, `console_device`'s join, the names kept in order, the first 8,
    and whether or not they opened, a word of 32 bytes or more among the
    first 8 skipped, with no fd opened for it and the 8-word cap still
    counting it (R27), an unreadable file keeping fd 1,
    a line reaching every console, and R41's reopen: a console whose fd is
    on a slave whose master has been closed, so writes fail with `EIO`,
    and whose `paths[]` entry names a second, live pty's slave, has its
    `console_say` line read back over the second master. A pty can't be
    hung up and reopened by path in the test: a session leader's exit
    doesn't hang up a pty, `TIOCVHANGUP` and `vhangup` need
    `CAP_SYS_TTY_CONFIG`, which Mull's container drops, and a closed
    master's slave node is gone.
  - Python: `tools/vendortree/tests/` under pytest and coverage, as
    `tools/pathgen/tests/` is: `test_record.py` for the format, parsing and
    `compare` (each difference kind, order, remedies, a missing record),
    `test_main.py` for `record`, `has-record` and `check` on fixture trees
    (trees given out of path order printing in path order), and
    `test_imports.py`, the import rule.
  - Bats: `fetch_release.bats` with a fake `curl` and local archives, keys
    and signatures (each output line, R3, an unreadable record fetching
    again, R4's untouched `src/`, the interrupted extraction, R6, and the
    refusals of an empty fingerprint and of a key file with a second
    key, each with R4's `bad signature` line and `src/` untouched), which also covers the helper's use of
    `vendortree` (the record written, then the stamp); `qemu_boot.bats` for
    `--serial-pipe`; `smoke_test.bats` with a fake QEMU that answers each
    chunk read from `<base>.in` from a script, for each step passing,
    failing and skipping, the `TIMEOUT` scope and the whole-log checks;
    `make_noop_build.bats` with stand-ins for the component stamps and
    bundle files, using `build-steps`, including R15 (a component
    reinstalling identical files runs no `mkfs.erofs`);
    `terminal_description.bats` (R21's profile, and the termcap against
    `infocmp -C`); `check_lines.bats` for the two rules and the audit's
    volume prefix. The manifest test covers every `src/*/*/manifest.kdl`.
- **Audit:** `make build` with the volumes read-only (R8);
  `vendor sources pristine`; `no-change build`; `tests/build/` with the
  vendor volumes: `edition_image.bats` (R12 with `readelf`, R17's listing
  and modes, R18 against the sources, R19, R20, comparing the links with
  what `toybox` prints when run through the image's `libc.so`),
  `component_rebuilds.bats` (R14: touches each copied file and each
  build input under `src/`, restoring its time afterwards, and names each
  of the four pins' `src/.get-version` with `make -W`; `make -n`, with
  `-o` for every FORCE file, must show the `rm -rf build/obj/<component>`
  line of only that component and its dependents for a build input, so
  `bash musl toybox` for musl's pin, `bash` for Bash's, `toybox` for
  toybox's and `kernel-headers toybox` for the kernel's, and of none for
  a copied file), `toybox_config.bats` (R11 against a
  `make defconfig` in a scratch copy), the last two sharing the disabled
  list in `tests/build/disabled_applets.bash`, and `tools.bats`; the smoke
  test (R22, R25 to R37, R41, Q1, Q2), whose `powers off` sees
  `init: powering off` on the serial port whose first shell ended in
  `shell restarts` (R41); the amd64 image (Q4); gcovr's branch floor
  and Mull's 80% bar (Q3), with the six new C test programs, `test_ttys`,
  `test_supervisor`, `test_console_shells`, `test_process`, `test_events`
  and `test_console`, mutated against their sources.
- **By hand in the spike:** R10's `BASH_VERSION`, `make run` in both
  consoles (R36), `halt` and `reboot` under `-no-reboot`, and Ctrl-C
  quitting QEMU on the serial terminal (R40).
- **To prove in the spike** (all settled, with the results in the spec's
  Assumptions and the spike report; two corrections are in the change log:
  `make -n` can't name the rebuilt work folders for R14 unless every FORCE
  file is given with `-o`, and the console descriptors need R41):
  - the pins: musl's and toybox's latest releases, both key fingerprints,
    and whether toybox publishes a checksum or signature;
  - musl: out-of-tree configure, an install that writes only under
    `build/obj`, and `musl-gcc` driving `x86_64-linux-gnu-gcc` on arm64;
  - Bash: which macros `CPPFLAGS` can set, the cache variable names,
    the bundled termcap with no curses library, cross mode on amd64 too,
    building with the source read-only, `(1)`, and a fresh tree giving a
    byte-identical `bash` (R15);
  - toybox: the `defconfig` set and the disabled list, a minimal `.config`
    building without a rewrite, `install_flat`'s relative links, the
    kernel headers under `musl-gcc`, any `/proc/self/exe` re-exec, and a
    byte-identical rebuild;
  - every absolute path in `strings` of `bash`, `toybox` and `libc.so`
    against [Unix paths](spec.md#unix-paths), each missing one added to
    the spec (R22);
  - PID 1 receiving blocked shutdown signals and `SIGCHLD` through
    `sigtimedwait`;
  - `TIOCSCTTY` on `tty1` while init holds `tty0` write-only, and on
    `ttyS0` while init holds it; a headless boot having `tty1`; the
    active file's order;
  - `-serial pipe:` on macOS: opening both FIFOs without blocking, bytes
    both ways, the reader's end at QEMU's exit; bracketed paste and the
    prompt in the stripped output; an empty `HISTFILE` writing nothing;
  - the native spawn test on a pseudo-terminal in the gate's container and
    in Mull's read-only, capability-dropped one;
  - running `toybox` through `libc.so` in the arm64 build container
    (Docker's amd64 emulation); failing that, R20's test reads
    `generated/instlist` from the toybox tree instead;
  - `build-steps` matching every new step and nothing a no-change build
    runs, and `make -n` naming the work folders as R14's test expects;
  - `headers_install` from the read-only tree with its own `O=` and no
    `.config`, running beside the kernel's build under `-j`;
  - Q1's times on the user's Mac.

## Traceability

| Id | Components |
| --- | --- |
| R1 | Fetching |
| R2 | Fetching, Release record, Gates and tests (`fetch_release.bats`) |
| R3 | Fetching, Release record (`has-record`), Gates and tests (`fetch_release.bats`) |
| R4 | Fetching, Gates and tests (`fetch_release.bats`) |
| R5 | Fetching, Gates and tests (`fetch` rule) |
| R6 | Fetching |
| R7 | Release record, Gates and tests (audit, `tools/vendortree/tests/`) |
| R8 | Build, Gates and tests (audit build) |
| R9 | Build, Our side of the bundles |
| R10 | Build, Our side of the bundles, Smoke test |
| R11 | Our side of the bundles, Build, Gates and tests (`toybox_config.bats`) |
| R12 | Build, Gates and tests (`edition_image.bats`) |
| R13 | Build, Gates and tests (`build-steps`, `make_noop_build.bats`, audit) |
| R14 | Build, Gates and tests (`component_rebuilds.bats`) |
| R15 | Build, Gates and tests (`make_noop_build.bats`) |
| R16 | Build environment |
| R17 | Build, Gates and tests (`edition_image.bats`) |
| R18 | Build, Gates and tests (`edition_image.bats`) |
| R19 | Our side of the bundles, Build, Gates and tests (manifest test) |
| R20 | Build, Gates and tests (`edition_image.bats`) |
| R21 | Our side of the bundles, Gates and tests (`terminal_description.bats`) |
| R22 | Our side of the bundles, Console shell steps, Smoke test, Gates and tests (`edition_image.bats`) |
| R23 | Our side of the bundles (no shim) |
| R24 | Our side of the bundles, Gates and tests (`toybox_config.bats`) |
| R25 | Console shell steps, Init edges (`events`), Fake edges |
| R26 | Console shell steps, Fake edges |
| R27 | Init edges (`console`), Init core, Console shell steps |
| R28 | Init edges (`process`), Init core (`ttys`), Console shell steps, Smoke test |
| R29 | Init core (`supervisor`), Init edges (`process`), Console shell steps |
| R30 | Init core (`supervisor`), Console shell steps |
| R31 | Init core (`supervisor`), Console shell steps, Smoke test |
| R32 | Init core (`supervisor`), Init edges (`process`), Console shell steps, Smoke test |
| R33 | Console shell steps, Init edges (`pid1`), Smoke test |
| R34 | Init core (`supervisor`), Console shell steps, Fake edges, Init edges (`events` native test) |
| R35 | Console shell steps, Init edges (`pid1`) |
| R36 | Host runner, Gates and tests (`qemu_boot.bats`) |
| R37 | Host runner, Smoke test, Gates and tests (`smoke_test.bats`) |
| R38 | Earlier documents, Init edges (`pid1` comments), Console shell steps (`session_finish` comment) |
| R39 | Gates and tests (`edition_image.bats`) |
| R40 | README |
| R41 | Init edges (`console`, `sys/test_console.c`), Smoke test |
| R42 | Console shell steps, Init edges (`pid1`), Fake edges, Smoke test |
| Q1 | Smoke test, Build |
| Q2 | Init core (`supervisor`), Smoke test |
| Q3 | Gates and tests, Fake edges, Init edges (native tests) |
| Q4 | Build environment, Gates and tests (audit amd64) |
| Q5 | Gates and tests (`scripts/check`) |

## Boundary rules

Each rule is checked in `scripts/check` unless it says otherwise.

- The old design's rules stand: core includes only C standard and core
  headers; the steps' `nm -u` allowlist, `STEP_LIBC_FNS`, doesn't grow;
  no string literal under `src/*/org.solibre.*/` begins with `/`; the
  `class/block`, R9 (now over `src/*/*/build.mk` too) and R12 rules.
- `sys/process.c`, `sys/events.c` and `sys/console.c` call none of `kill`,
  `reboot` and `klogctl`; only `pid1.c` does, so the native tests can't
  signal, stop or quiet the host: `check-lines.sh pid1-only` over the three
  files.
- `vendortree.record` imports neither `vendortree.__main__` nor `os`,
  `sys`, `io` or `pathlib`: `tools/vendortree/tests/test_imports.py`, using the
  shared `tests/support/import_rule.py` with the package name `vendortree`.
- No `get.sh` downloads, verifies or extracts: `check-lines.sh fetch` over
  `vendor/*/*/get.sh` (R5).
- The make fragments set variables only: a `check_lines.bats` case finds
  no rule or recipe line in `src/*/*/build.mk`.
- The audit's volume prefix equals the Makefile's `VOLPFX`: a
  `check_lines.bats` case.
- No build step writes under `vendor/*/*/src` (R8): every container run
  but `_vendor` mounts those volumes `:ro`, and toybox builds from its copy.

## Change log

| Date | Components | Change | Why |
| --- | --- | --- | --- |
| 2026-11-10 | Init edges | `struct console` also keeps `source[]`, the name index of each fd, and `console_vsay` repeats a write that failed with `EIO` through a descriptor it opens for the line (R41). `process_spawn` makes its pipe with `pipe` and `fcntl`, since `pipe2` needs `_GNU_SOURCE`, and closes the other fds with a loop below 1024. | spike |
| 2026-11-10 | Build | `kernel-headers`, `musl`, `bash` and `toybox` are as designed; musl's install gets `syslibdir` on the command line so the loader link lands in the prefix, not at the bundle path; Bash is configured with `--build`/`--host` and `CFLAGS=-O2 LDFLAGS=-s`; toybox takes `STRIP=$(CROSS_COMPILE)strip` and `HOSTCC=gcc`, and its config is the `allnoconfig` input (`KCONFIG_ALLCONFIG`), so every applet not listed is off. `EDITION_INPUTS` lists the image's prerequisites in one variable (checkmake loses a continued prerequisite line). | spike |
| 2026-11-10 | Smoke test | A step waits for the prompt text anywhere after its offset (kernel messages may follow a prompt) and cuts its output there. | spike |
| 2026-11-10 | Gates and tests | The native `sys/test_process.c` excludes the child's code from coverage (`GCOVR_EXCL_START`): it never writes counters, it ends in `execve` or `_exit`. | spike |
| 2026-11-10 | Smoke test | `job control` and `shell restarts` wait 5 s for their prompt; `STEP_TIMEOUT` and `POWEROFF_TIMEOUT` named. | spec-reviewer 2, bug-reviewer 1, spec-reviewer 4 (spike-1) |
| 2026-11-10 | Gates and tests | `component_rebuilds.bats` probes the four pins with `make -W`, gives `-o` for every FORCE file and matches each component's `rm -rf build/obj/<component>` line, since work-folder names appear in other recipes too. | spec-reviewer 3 (spike-1) |
| 2026-11-10 | Gates and tests, Traceability | R34's idle after a boot failure is tested: a step test ends in the idle with no later wait or reap, and `test_events.c` shows blocked signals and a child's exit stay pending. | spec-reviewer 6 (spike-1) |
| 2026-11-10 | Release record, Fetching, Build | `vendortree has-record` tells the helper whether a readable record is there, a malformed record reads as none, and nothing else names the record's file: the toybox copy keeps the stamp and record. | spec-reviewer 8, architecture-reviewer 5 (spike-1) |
| 2026-11-10 | Build | `BASH_TERMCAP` joins the constants, and each bundle has one `<file>:<mode>` list for both installing and staging. | architecture-reviewer 2 (spike-1) |
| 2026-11-10 | Init core, Console shell steps | A second compile-time check keeps `CONSOLE_NAME_BYTES <= SUPERVISOR_NAME_BYTES`. | architecture-reviewer 4 (spike-1) |
| 2026-11-10 | Fetching, Gates and tests | The helper refuses an empty fingerprint and a key file with any other key, and gives `gpgv` only the pinned key. | security-reviewer 1 (spike-1) |
| 2026-11-10 | Init edges, Gates and tests, Traceability | `console.h` names R41's `source[]` and reopen; a native `sys/test_console.c` writes through a hung-up pseudo-terminal; the smoke test covers R41; R41 gets its traceability row. | spec-reviewer 2 (spec-4) |
| 2026-11-10 | Init edges, Gates and tests | `console_open_from` takes the active file and devices folder, `console_open_active` passing the compiled-in ones; `struct console` keeps each fd's device path (`paths[]`, replacing `source[]`) and the `EIO` reopen goes through it, so `sys/test_console.c` builds its consoles on pseudo-terminal slaves and covers the whole of `console.c`. | architecture-reviewer 1 (design-3), spec-reviewer 1 and 2 (spec-5) |
| 2026-11-10 | Gates and tests, Boundary rules | `sys/console.c` joins the `pid1-only` check and its rule and `gcovr.cfg`; `sys/test_console` links `sys/files.c`; the audit's Q3 bars are gcovr's and Mull's over the six new C test programs. | architecture-reviewer 2 (design-3), spec-reviewer 1 (spec-5) |
| 2026-11-10 | Release record | `vendortree check` sorts its trees by path bytes, giving the Pristine check's path order; R3's readable record is traced to the Release record. | architecture-reviewer 3 and 4 (design-3) |
| 2026-11-10 | Gates and tests | `tools/vendortree/tests/test_cli.py` is `test_main.py`, because mypy rejects two modules named `test_cli`; `--import-mode=importlib` stays. mypy rejects the two `test_imports.py` too, so `pyproject.toml` gives mypy `tests` on its path and `explicit_package_bases`. | spike; rebuild |
| 2026-11-10 | Gates and tests | `sys/test_console.c` gets R41's `EIO` from a pty whose master is closed and reopens through a second, live pty named in `paths[]`, instead of a session leader's exit, which doesn't hang up a pty; its active file names `pts/<n>` relative to `/dev`. | spec-reviewer 2, architecture-reviewer 1 (spike-2); spike Fix 1, proofs (a) and (b) |
| 2026-11-10 | Init edges, Gates and tests | `CONSOLE_PATH_BYTES` (128) bounds `paths[]`; `test_console.c` covers every line of `console.c` but three named ones, not the whole. | spec-reviewer 10 (spike-2) |
| 2026-11-10 | Init edges | `names` skips a word of `CONSOLE_NAME_BYTES` or more, as R27 now says. | spec-reviewer 11 (spike-2) |
| 2026-11-10 | Init edges, Gates and tests | `console_open_from` opens only the kept names, not a skipped word (the spike opened one); `test_console.c` covers a skipped word of 32 bytes or more among the first 8. | spec-reviewer 1 and 2 (spec-6) |
| 2026-11-10 | Smoke test | `session_*` becomes `session::*` (the Bash guide's library prefix); `session::open` takes the guest's pid; `session::drain` is the one place that ends the reader and captures the output (`step_poweroff` used the globals itself); `session::await` also stops by the clock; `SESSION_POLL`, `JOB_SETTLE` and `QUICK_TIMEOUT` can be set so the tests need not wait; `sys/test_process.c` spawns its own binary, not `/bin/sh`. | architecture-reviewer 1, bug-reviewer 2, performance-reviewer 1-3, style-reviewer 6, spec-reviewer 3 (rebuild-1) |
| 2026-11-10 | Gates and tests | `src/commands/org.gnu.bash/profile` stays on the gate's `# No guide` lines: the commit hook maps a file to a guide by extension or `#!`, and the profile has neither. The Bash guide still holds it, since `shell_files` adds it to shfmt and shellcheck (R21, Q5). | architecture-reviewer 2, spec-reviewer 2 (rebuild-1) |
| 2026-11-10 | Testing | The R28 terminal-taking clause and Q2's 3 seconds are recorded as untested by the gate, with the reason. `test_process.c` waits for children with `waitid` and `WNOWAIT` before `process_reap`, and checks its timer fired. | spec-reviewer 4, 5, test-reviewer 5, 9 (rebuild-1) |
| 2026-11-11 | Release record | `vendortree` runs as `$PYTHON -m tools.vendortree` from the repository root, not with `PYTHONPATH=<repo>/tools`. | process-identities: every tool under `tools/` is imported as `tools.<pkg>`, so mutmut's mutant names match the modules the tests import. |
| 2026-12-13 | Our side of the bundles: `src/libraries/org.libc.musl/`, `src/commands/org.gnu.bash/`, `src/commands/net.landley.toybox/`, Fake edges: `src/commands/org.solibre.init/tests/fakes/`, Gates and tests: `scripts/check`, `scripts/audit`, `scripts/check-lines.sh`, `tests/`, Testing, Traceability, Boundary rules, Change log | Paths moved by source-layout. | source-layout R14. |
