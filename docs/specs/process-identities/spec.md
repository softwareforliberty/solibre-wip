# Spec: process-identities

## Summary

Solibre gains the system identities the GUI will run under, before the GUI
exists, as `docs/architecture/gui.md` ("Isolation, uids and crash
survival") lays down: one uid and gid each for the display core, the scene
workers and apps, declared once in `config/identities.kdl` and compiled
into a C header. The edition init can start a program as a given uid and
gid with no supplementary groups, and stays uid 0 itself. A sandbox helper
in `src/commands/org.solibre.sandbox/` lets any of our C or C++ processes drop to a
fixed seccomp system call allow-list. A `sandbox-check` command proves the
helper on the booted x86-64 system. The users are the coming GUI tasks
(`display-core`, `scene-workers`), and the developer through
`make smoke-test` and `make run`.

## Scope

**In scope:**

- `config/identities.kdl` and the header the build generates from it.
- The edition init's spawn edge starting a program as an identity, on a
  terminal or without one; the console shells going through it as uid and
  gid 0.
- The sandbox helper, `src/commands/org.solibre.sandbox/`, and its `sandbox-check`
  command in the edition (R17 to R19).
- `config/kernel.config`, the Makefile, the tests under `tests/`, the smoke
  test, the README, console-shell's Edition layout and gui.md's Open items.
- The shared KDL edge under `tools/`, with pathgen moved onto it, its
  outputs unchanged; every tool under `tools/` imported from the
  repository root, so the audit's mutation tests can score it (Q1).

**Out of scope:**

- Accounts, login, home folders, per-user runtime folders, and any user or
  group lookup by name: no passwd or group file exists, musl's `getpwnam`
  and the rest keep failing, and tools such as `ls -l` show owners as
  numbers.
- Starting anything as a non-root identity at boot: no service exists yet.
  The `display-core` task starts the first one.
- A service table, and keeping capabilities across the identity change.
- Seccomp argument filters (such as allowed `ioctl` requests), user
  notification, and logging actions.
- libseccomp or any other new dependency.

## Definitions

- **Console-shell:** `docs/specs/console-shell/spec.md`; "console-shell
  R28" is its R28.
- **Identity:** a name, a uid and a gid declared in `config/identities.kdl`.
- **Generator error:** the generator prints the line in
  [Identities file](#identities-file) to stderr, exits 1 and leaves the
  header as it was; `make build` then stops non-zero.
- **Start as an identity:** init starts a program through its spawn edge
  with a given uid and gid.
- **Start failure:** as console-shell defines it, plus dropping the
  supplementary groups, setting the gid, setting the uid or entering the
  working folder failing.
- **Native architecture:** the one a program is compiled for: x86-64,
  whose audit architecture is `AUDIT_ARCH_X86_64`, or aarch64, whose is
  `AUDIT_ARCH_AARCH64`.
- **Rule:** one `struct sandbox_rule` of the list given to `sandbox_enter`
  ([Sandbox helper](#sandbox-helper)).
- **Killed by the sandbox:** the whole process, every thread, ends at once
  with `SIGSYS`, which it can't catch, block or ignore, and the call
  doesn't run. Its parent's wait sees `WIFSIGNALED` with `WTERMSIG` of
  `SIGSYS`; Bash reports status 159.

## Requirements

### Identities

- **R1:** `config/identities.kdl` declares exactly the identities in
  [Identities](#identities), in that order.
- **R2:** The build generates `build/obj/include/solibre/identities.h` from
  it, as [Identities file](#identities-file) describes. After the file is
  edited, the next `make build` regenerates the header, replaces it only
  when its bytes change, and then recompiles exactly the objects that
  include it; an edit that leaves the bytes unchanged, such as to a
  comment, recompiles nothing.
- **R3:** A file that breaks a rule in [Identities file](#identities-file)
  is a generator error.

### Starting a program as an identity

- **R4:** A program started as an identity with uid `u` and gid `g` runs
  with real, effective, saved and filesystem uid `u`, the same four gids
  `g`, and no supplementary groups. When `u` isn't 0 it holds no
  capability: `CapPrm`, `CapEff` and `CapAmb` in its
  `/virtual/processes/<pid>/status` are all 0.
- **R5:** The child drops its supplementary groups, then sets the gid,
  then the uid, after it has made fds 0 to 2 and closed the other fds, and
  before it enters the working folder and calls `execve`. So a
  working folder the identity can't search, or a program it can't
  execute, is a start failure with `EACCES`.
- **R6:** A start failure while starting as an identity is reported as any
  other: the program never runs, the spawn returns the failing step's
  negative errno, and the child is reaped.
- **R7:** Starting a program as an identity changes nothing in init: its
  uids, gids, supplementary groups and capabilities are the same after the
  spawn as before it.
- **R8:** Init starts each console shell as uid 0 and gid 0 through the same
  edge; console-shell R28 and R29 hold unchanged, and the step tests' fake
  spawn records the uid and gid it was given.
- **R25:** The spawn edge can also start a program without a terminal, as
  a service: the child makes a new session, opens a device the caller
  names read-write as fds 0 to 2, and takes no controlling terminal (field
  7, `tty_nr`, of its `/virtual/processes/<pid>/stat` is 0), so no console
  shell's terminal changes hands. R4 to R7 hold for it, and failing to
  open the device is a start failure.

### Sandbox helper

- **R9:** `src/commands/org.solibre.sandbox/sandbox.h` declares the interface in
  [Sandbox helper](#sandbox-helper). The helper compiles for x86-64 and
  aarch64; on any other architecture, any file that includes `sandbox.h`
  fails to compile with
  `#error "org.solibre.sandbox supports only x86-64 and aarch64"`.
  Now: seat-helper-split R36.
- **R10:** `sandbox_enter` with a valid list sets `no_new_privs`, then
  installs one seccomp filter on every thread of the process, and returns
  0. From then on, for each system call any thread makes:
  - a call of the native architecture whose number has a rule with `err`
    0 runs as normal;
  - one whose rule has `err` from 1 to 4095 doesn't run, and returns -1
    with `errno` set to `err`;
  - every other call is killed by the sandbox.

  `sandbox_enter_args` takes also argument rules, each naming a call that
  has a rule with `err` 0 and one argument, 0 to 5, with 1 to 16 values;
  such a call runs only when both 32-bit halves of that argument equal
  one of the values, and is otherwise killed by the sandbox.
  `sandbox_enter` is `sandbox_enter_args` with none.
- **R11:** On both architectures, a call under any architecture other
  than the native one, such as a 32-bit `int 0x80` call on x86-64, is
  killed by the sandbox whatever the rules say. On x86-64, so is a call
  whose number has bit 30 (`__X32_SYSCALL_BIT`) set.
- **R12:** `sandbox_enter` returns `-EINVAL` and changes nothing
  (`no_new_privs` stays as it was and no filter is added) when `rules` is
  `NULL` and `count` isn't 0, `count` is above `SANDBOX_MAX_RULES`, a rule's
  `syscall` is below 0 or above 4095, a rule's `err` is below 0 or above
  4095, or two rules name the same `syscall`. `sandbox_enter_args` returns
  it, changing nothing, also for more than 8 argument rules, an argument
  above 5, no values or more than 16, a `NULL` values pointer, a `NULL`
  `arg_rules` with a count above 0, two argument
  rules for one call, and one whose call has no rule with `err` 0. A `count`
  of 0 is valid: every later call is killed by the sandbox.
- **R13:** When the kernel refuses `no_new_privs` or the filter,
  `sandbox_enter` returns its negative errno and no thread gets the
  filter; `no_new_privs` may stay set. When another thread of the process
  has a filter the calling thread lacks, it returns `-ESRCH`.
- **R14:** A second `sandbox_enter` only narrows: a call runs only when
  every filter allows it, a call one filter fails with an errno and none
  kills returns that errno (the most recently installed filter's, when
  several fail it), and a call any filter kills is killed. The
  filters are kept across `fork` and `execve`.
- **R15:** The helper prints nothing, installs no signal handler and
  allocates no memory.
- **R16:** `config/kernel.config` sets `CONFIG_SECCOMP=y`,
  `CONFIG_SECCOMP_FILTER=y` and `CONFIG_IA32_EMULATION=y`, so
  `scripts/check-kconfig.sh` fails the build if any doesn't take.
  Now: seat-helper-split R36.

### Sandbox check

- **R17:** The edition image gains the entries in
  [Edition layout](#edition-layout). `sandbox-check` is a static x86-64
  executable, as the init is: no program interpreter and no `NEEDED`
  entry.
- **R18:** `sandbox-check` with no arguments runs each case in
  [Sandbox check](#sandbox-check-cases) in order, each in a child process
  of its own, prints one line per case to stdout, and exits 0 when every
  case passed and 1 otherwise. With any argument it prints
  `usage: sandbox-check` to stderr and exits 2. It writes no file, and a
  killed child leaves no core file.
- **R19:** The smoke test's UEFI session gains the `sandbox` step in
  [Smoke test](#smoke-test), after `console log level` and before
  `powers off`.

### Build and documents

- **R20:** A no-change build (console-shell's definition) runs no step of
  the identities generator, the helper or `sandbox-check`, and no
  `mkfs.erofs`. Editing the helper recompiles only it and what links it,
  and rebuilds the edition image only when `sandbox-check`'s bytes change.
  `make_noop_build.bats`, `component_rebuilds.bats` and the audit's
  `no-change build` check cover these steps.
  Now: mutation-scope R36.
- **R21:** `src/commands/org.solibre.sandbox/manifest.kdl` is a valid KDL v2
  document whose only content is a comment saying the manifest format is
  designed later, copied unchanged into the bundle.
- **R22:** The README's layout section names `config/identities.kdl` and
  `src/commands/org.solibre.sandbox/`, and says `sandbox-check` checks the sandbox
  in the booted system.
- **R23:** console-shell's [Edition layout](../console-shell/spec.md#edition-layout)
  gains this spec's entries, and its [Smoke test](../console-shell/spec.md#smoke-test)
  the `sandbox` row, with one change log row naming process-identities
  R23. `tests/build/edition_image.bats` checks R17.
  Now: mutation-scope R36.
- **R24:** `docs/architecture/gui.md` says what holds the root powers the
  non-root display core lacks: the seat helper, a root process in the
  display bundle started by init, which on the core's request opens the
  DRM and input devices, hotplugged ones included, and passes them to the
  core; starts workers as `display-worker` and apps as `app`; kills them;
  and creates the runtime folder
  `/virtual/runtime/machine/org.solibre.display/`. Its Open items keeps one
  line for the owners and modes in that folder, how `app` reaches the
  core's socket with no supplementary groups and how `display-worker`
  publishes its reconnect sockets there, for `display-core` and
  `scene-workers` to settle. One more line names `CONFIG_IA32_EMULATION`,
  which gives every process the 32-bit call entry only for
  `sandbox-check`'s proof; no task settles it, and it is revisited once
  that proof is not needed, as gui.md says.
  Now: seat-helper-split gui.md names the two helpers and the jobs of each (R31).

## Interfaces

### Identities

| Name | uid | gid | Runs |
| --- | --- | --- | --- |
| `display` | 100 | 100 | the display core |
| `display-worker` | 101 | 101 | every scene worker |
| `app` | 102 | 102 | every app |
| `display-sweeper` | 103 | 103 | the short-lived children that end every process of the other four (scene-workers R13, R52, R53), and nothing else |
| `config` | 104 | 104 | the config server |
| `desktop` | 105 | 105 | the desktop (desktop R11) |
| `pinned-places` | 106 | 106 | the pinned-places service (pinned-folders R24) |

Now: desktop R11: the table gains `desktop`, whose processes init's and the
helper's sweeps also end.

Now: pinned-folders R24: the table gains `pinned-places` 106 106, last, the
pinned-places service.

### Identities file

`config/identities.kdl` is KDL v2. Each top-level node is
`identity "<name>" uid=<n> gid=<n>`, with no children.

- **Names** match `[a-z][a-z0-9]*(-[a-z0-9]+)*` and are unique.
- **uids and gids** are integers from 100 to 999. No two identities share
  a uid, and no two share a gid. 0 to 99 stay unused and 1000 up are left
  for the accounts work.
- **The header** begins with `/* Generated from config/identities.kdl. Do
  not edit. */`, is guarded by `SOLIBRE_IDENTITIES_H`, and defines, per
  identity in file order, `SOLIBRE_IDENTITY_<NAME>_UID <n>` and
  `SOLIBRE_IDENTITY_<NAME>_GID <n>`, where `<NAME>` is the name in upper
  case with `-` written as `_`. It compiles cleanly with
  `-std=c99 -Wall -Wextra -Werror`.

Each error line is `<input>: <name>: <problem>`, `<name>` being the node's
first argument when that is a string and `node <n>` otherwise, `<n>` its
1-based place among the top-level nodes. Invalid KDL, including a file
that isn't UTF-8, prints `<input>: ` and the parser's or decoder's
message. Only the first offending node in file order is reported, with
the first row it breaks.

| Problem | Printed problem |
| --- | --- |
| Not an `identity` node, no string first argument, an extra argument, a property other than `uid` and `gid`, a type annotation on the node or a value, or children | `malformed identity` |
| No `uid` | `missing uid` |
| No `gid` | `missing gid` |
| A name that breaks the name rule | `invalid name` |
| A uid that isn't an integer from 100 to 999 | `uid out of range` |
| A gid that isn't an integer from 100 to 999 | `gid out of range` |
| A name an earlier node used | `duplicate name` |
| A uid an earlier node used | `duplicate uid <n>` |
| A gid an earlier node used | `duplicate gid <n>` |

### Sandbox helper

```c
#define SANDBOX_MAX_RULES 512
#define SANDBOX_MAX_ARG_RULES 8
#define SANDBOX_MAX_ARG_VALUES 16

struct sandbox_rule {
	int syscall; /* a SYS_* number of the native architecture */
	int err;     /* 0 to allow the call, or the errno it fails with */
};

struct sandbox_arg_rule {
	int syscall;                 /* a call with a rule whose err is 0 */
	unsigned int arg;            /* 0 to 5 */
	size_t count;                /* 1 to SANDBOX_MAX_ARG_VALUES */
	const unsigned long *values; /* the values the argument may hold */
};

int sandbox_enter(const struct sandbox_rule *rules, size_t count);
int sandbox_enter_args(const struct sandbox_rule *rules, size_t count,
		       const struct sandbox_arg_rule *arg_rules,
		       size_t arg_count);
```

`sandbox_enter` and `sandbox_enter_args` are marked `warn_unused_result` on GCC and Clang through
the macro `SANDBOX_MUST_USE`, so a caller that drops the result fails to
compile under `-Werror`.

Callers list their calls with `<sys/syscall.h>`'s `SYS_*` names, so one
list compiles for either architecture. The header's declarations are
wrapped in `extern "C"` when compiled as C++. The helper builds against
the container's glibc for the init's toolchain and its native tests.

### Edition layout

```text
commands/org.solibre.sandbox/                   dir 0755
commands/org.solibre.sandbox/manifest.kdl       file 0644
commands/org.solibre.sandbox/sandbox-check      file 0755
```

### Sandbox check cases

Each line is `sandbox-check: <case>: ok` when the child ended as its row
says, and otherwise `sandbox-check: <case>: failed (<how>)`, `<how>` being
`exited <status>`, `killed by signal <number>`, or
`cannot start: <strerror>` when the case's child can't be forked or
waited for.

| Case | The child, under a list that allows what it needs to finish | Passes when the child |
| --- | --- | --- |
| `allowed call runs` | calls `getpid`, which the list allows | exits 0, having got its pid |
| `listed call fails with its errno` | calls `getppid`, listed with `ENOSYS` | exits 0, having got -1 and `ENOSYS` |
| `unlisted call kills the process` | calls `getuid`, which isn't listed | is killed by the sandbox |
| `other thread is filtered` | starts a thread, drops, then the thread calls `getuid` | is killed by the sandbox |
| `32-bit call kills the process` | makes an `int 0x80` call whose number the list allows | is killed by the sandbox |
| `x32 call kills the process` | calls `getpid`'s number with bit 30 set | is killed by the sandbox |

Now: seat-helper-split R37.

### Smoke test

As console-shell's [Smoke test](../console-shell/spec.md#smoke-test),
with one more row:

| Label | Sends | Passes when |
| --- | --- | --- |
| `sandbox` | `(cd "$(mktemp -d)" \|\| exit; /system/current/commands/org.solibre.sandbox/sandbox-check; echo "status $?"; shopt -s dotglob nullglob; f=(*); echo "files ${#f[@]}")⏎` | the six `ok` lines of [Sandbox check](#sandbox-check-cases) in order, then a line `status 0`, then a line `files 0`: the run left nothing, core file included, in its new empty working folder in the temp folder. Now: seat-helper-split R37. |

## Quality requirements

- **Q1:** `scripts/check` and the full `scripts/audit` pass with no floor
  or limit lowered: Mull's 80% for every new or changed C test program,
  the 80% gcovr branch floor over the helper and `sys/process.c`, and the
  Python gates over every changed module under `tools/`, the identities
  generator and the shared KDL edge among them.
  Now: mutation-scope R24.
- **Q2:** The helper's and the spawn edge's native tests run in the gate's
  container on its own architecture, amd64 or arm64, and in the audit's
  read-only container with only its kept capabilities (`CHOWN`, `SETUID`,
  `SETGID`, `DAC_OVERRIDE`, `FOWNER`) and `no-new-privileges`; no
  capability is added. They cover R4 to R7, R25 and R10 to R15, R11 where
  the container is x86-64.
- **Q3:** `make smoke-test` still meets console-shell Q1: under 5 minutes
  after an up-to-date `make build`.
  Now: desktop Q5 (console-shell Q1's limit is 7 minutes).
- **Q4:** Every new or changed file passes the gate's linters under its
  guide.

## Constraints

- **Vendor rule, zero legacy directories and incremental builds** as
  console-shell says: no dependency source or generated file of one is
  edited, nothing creates a legacy folder, and no shim is added.
- **Init:** C99, static, on the container's glibc. The step-import
  allowlist doesn't grow, and every hierarchy path comes from `paths.h`.
- **Helper and `sandbox-check`:** C99, no string literal beginning with
  `/`, the filter built by our own code. `sandbox-check` is built with
  the init's toolchain and flags.
- **Host:** as console-shell: QEMU 11.1 from Homebrew and Bash 4.4 or
  later.

## Assumptions

- Unattended decision: identities are declared in `config/identities.kdl`
  and compiled into a header, as the paths are. Not chosen: Makefile
  constants with no file of their own; a field in each bundle's manifest,
  whose format isn't designed and whose display bundle doesn't exist yet.
- Unattended decision: nothing resolves identity names at run time; the
  header gives init and our programs the numbers. Not chosen: a passwd
  file, a legacy path; our own `getpwnam` layer, which is the accounts
  work.
- Unattended decision: uids and gids 100 to 999, each identity with a gid
  equal to its uid. Not chosen: 1 to 99; Debian's dynamic 100 to 999 ids
  assigned at boot.
- Unattended decision: this task proves the identity edge with native
  tests and starts nothing new at boot (no service exists). Not chosen: a
  placeholder service started as `display`.
- Unattended decision: an unlisted call kills the whole process, so a
  compromised worker dies at its first probe and the core sees it end; a
  rule can fail a call with an errno instead, for calls a library tries
  and falls back from, such as `clone3` or `rseq`. Not chosen: an errno
  for every unlisted call; killing only the calling thread.
- Unattended decision: the filter goes on every thread at once, as a
  worker may start threads before it drops. Not chosen: the calling thread
  only.
- Unattended decision: the helper is a static library in the sandbox
  bundle, linked into each program, so it isn't in the edition. Not
  chosen: a shared library bundle.
- Unattended decision: `sandbox-check` is called by its full path, so the
  console shell's `PATH` (console-shell R28) is unchanged.
- The `32-bit call` case relies on `CONFIG_IA32_EMULATION`, which R16
  makes the build check.
- The x86-64 filter can't be exercised in the gate on the user's Apple
  Silicon Mac: the container runs arm64, and QEMU user emulation refuses
  seccomp. On that host, `sandbox-check` in the smoke test is its only
  proof.
- Unattended decision: one identity per role (R1). Workers sharing a uid
  are kept apart only by their seccomp sandbox and by being non-dumpable,
  which `scene-workers` builds; apps sharing one uid can still reach each
  other, which a later task addresses. Not chosen: a uid per worker and
  per app, given out at run time.
- The non-root core's privileges were first left open in gui.md as an
  unattended decision. The user then chose the seat helper (R24). Not
  chosen: init taking the core's requests itself; the core keeping
  `CAP_SETUID`, `CAP_SETGID` and `CAP_KILL`.
- Unattended decision: the x86-64 filter is proven in the booted system by
  `sandbox-check` and its smoke step (R17 to R19). Not chosen: no booted
  proof until `scene-workers`; init running the cases at boot.

## Open questions

None.

## Change log

| Date | Ids | Change | Why |
| --- | --- | --- | --- |
| 2026-11-11 | R18, R19 | The `sandbox` smoke row runs `sandbox-check` in a new empty folder in the temp folder, and passes only when that folder is still empty afterwards (`files 0`). | spike-1 spec-reviewer 2: nothing automated checked R18's "writes no file" and "a killed child leaves no core file". |
| 2026-11-11 | Scope, Q1 | Scope names the shared KDL edge under `tools/`, with pathgen moved onto it and its outputs unchanged; Q1's Python gates cover it. | spec-3 spec-reviewer 1: since the spike-1 move to `tools/kdlnodes/`, Scope and Q1 named only the identities generator. |
| 2026-11-11 | Scope | Scope names the change of every tool's import root, which reaches `vendortree` and its callers. | spike-2 spec-reviewer 1: mutmut scores no tool imported from `tools/`. |
| 2026-11-11 | Q1 | Q1's Python gates cover every changed module under `tools/`, `pathgen` and `vendortree` included. | spec-4 spec-reviewer 1: Q1 named only the identities generator and the shared KDL edge, though Scope changes every tool. |
| 2026-11-11 | R9 | The Sandbox helper block says `sandbox_enter` is marked `warn_unused_result` through `SANDBOX_MUST_USE`. | rebuild-2 spec-reviewer 1: the header gained the attribute on security-reviewer 1 without the spec saying so. |
| 2026-11-11 | R24 | R24's list gains the `CONFIG_IA32_EMULATION` Open items line. | rebuild-2 spec-reviewer 2: security-reviewer 2 added that line to gui.md. |
| 2026-11-11 | R3 | Invalid KDL, including a file that isn't UTF-8, prints the parser's or decoder's message. | rebuild-2 spec-reviewer 3: bug-reviewer 1 made a decode error one line. |
| 2026-11-11 | R24 | R24's `CONFIG_IA32_EMULATION` line is its own clause: revisited once `sandbox-check` no longer needs the proof, not settled by `display-core` or `scene-workers`. | rebuild-3 spec-reviewer 2: the spec and gui.md disagreed on who settles it. |
| 2026-11-11 | R24, Assumptions | gui.md gives the core's root powers to a seat helper started by init as root; its Open items keep only the runtime folder's owners and modes, and the `CONFIG_IA32_EMULATION` line. | The user chose the seat helper over init taking the requests and over capabilities on the core. |
| 2026-11-16 | R10 | `sandbox_enter_args` runs a call only when an argument holds one of the rule's values. | scene-workers R56: the worker's `fcntl` runs only with `F_GET_SEALS` and `F_ADD_SEALS`. |
| 2026-11-16 | R12 | `sandbox_enter_args` returns `-EINVAL` for a bad argument rule, naming each case. | scene-workers R56 and spike-2 spec-reviewer 3. |
| 2026-11-18 | Identities | The table gains `display-sweeper` (103, 103), the identity of the kill-all children of scene-workers R13, R52 and R53. | scene-workers: the user's decision of 2026-11-18 (rebuild review 3 security-reviewer 1): a process of the swept identity could stop a child that held that identity's ids. |
| 2026-11-19 | see Now lines | The requirements that name the seat helper gain `Now: seat-helper-split ...` lines, as that spec's Requirement map says. | seat-helper-split R32. |
| 2026-11-15 | Identities | The table gains `config` 104 104, the config server. | config-service R66, and its port onto the master that gave 103 to `display-sweeper`. |
| 2026-11-28 | Q3 | A `Now: desktop Q5` line: console-shell Q1's limit is 7 minutes. | desktop R67 (rebuild-1 entry 1). |
| 2026-11-28 | Identities | The table gains `desktop` 105 105, with a `Now: desktop R11` line. | desktop R67 (rebuild-2 entry 10). |
| 2026-11-30 | Identities | The `display-sweeper` row says its children end every process of the other four, `desktop` included. | desktop R67 (rebuild-1 project-docs-reviewer 3). |
| 2026-12-12 | Q1 | Q1 gains `Now: mutation-scope R24.` (the Python gates no longer include mutation testing) | mutation-scope R25 |
| 2026-12-13 | R20, R23 | Each gains `Now: mutation-scope R36.` (every bats test, and the checks that ran them, were removed) | mutation-scope R40 |
| 2026-12-13 | Summary, Scope, R9, R21, R22 | Paths moved by source-layout. Renamed by source-layout. | source-layout R14, R36. |
| 2026-12-21 | Identities | The table gains `pinned-places` 106 106, with a `Now: pinned-folders R24` line. | pinned-folders R24 and R47. |
