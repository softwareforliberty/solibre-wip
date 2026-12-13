# Design: process-identities

## Kind of software

Three kinds, extending `docs/specs/console-shell/design.md`, whose
conventions this design keeps:

- **OS components** (the OS components guide): the edition init's spawn
  edge gains an identity; the sandbox helper is a system library with a
  pure core and a thin edge over the kernel, and `sandbox-check` a small
  command that uses it.
- **Build tooling** (the rules for all software, scaled to scripts): the
  identities generator, laid out as `tools/pathgen/` is, the KDL edge both
  generators share, and the Makefile
  rules for the header, the helper and `sandbox-check`.

## Approach

`tools/identgen/` reads `config/identities.kdl` and renders the header; a
stamp rule installs it only when its bytes change, as the components'
outputs are, and the init's `-MMD` dependency files recompile only the
objects that include it (R2). `struct process_start` gains the uid, gid
and whether the device becomes a controlling terminal; the child drops
groups, gid and uid between closing the fds and `chdir` (R5). The helper
validates the rules and builds a classic BPF program in a pure core, and
its edge sets `no_new_privs` and installs the program with
`SECCOMP_FILTER_FLAG_TSYNC`. `sandbox-check` links the helper's static
library and runs the six cases, each in a forked child.

Alternatives considered, each an unattended decision:

- **A generator of its own,** `identgen`. Not chosen: a second input to
  `pathgen`, whose job is the hierarchy; Make variables, which the spec's
  Assumptions rule out.
- **One shared KDL edge,** `tools/kdlnodes/`, which `pathgen` and
  `identgen` both use. Not chosen: the edge copied into `identgen`, whose
  clones fail the audit's `jscpd` (spike); exempting them in `.jscpd.json`,
  which loosens a gate for new code; importing `pathgen.kdl_input`, which
  ties one tool to the other's core types.
- **The tools imported from the repository root,** as `tools.<pkg>`, so
  mutmut's mutant names match the modules the tests import. Not chosen:
  pytest's `pythonpath = ["tools"]` as now, under which mutmut scores
  nothing (spike); running mutmut from inside `tools/`, which leaves the
  tests outside its copy.
- **Installing the header only when changed** with the Makefile's
  `INSTALL_TO` and a stamp. Not chosen: a compare inside the generator, a
  second copy of the rule `install-if-changed.sh` already owns.
- **The identity in `struct process_start`,** with an enum for the
  session kind (the C guide avoids `bool` fields that switch behaviour).
  Not chosen: a second spawn function, which would copy the child's whole
  sequence for one skipped `ioctl`.
- **`setgid` then `setuid`,** which for a caller with `CAP_SETUID` and
  `CAP_SETGID` set the real, effective, saved and filesystem ids. Not
  chosen: `setresuid`/`setresgid`, which need `_GNU_SOURCE`.
- **One linear filter:** check the architecture, then one `JEQ` and `RET`
  per rule, then kill. Not chosen: a binary search over numbers, faster
  for long lists, but the kernel's action cache already skips the filter
  for always-allowed calls, and no list is long yet.
- **`SECCOMP_FILTER_FLAG_TSYNC_ESRCH`** gives R13's `-ESRCH` directly. Not
  chosen: `TSYNC` alone, which returns a thread id the edge would convert.
- **The program on the caller's stack,** `SANDBOX_FILTER_MAX_INSNS` (1029)
  instructions, about 8 KiB. Not chosen: a static buffer, which is shared
  state; `malloc`, which R15 forbids.
- **A test-side BPF interpreter** for the core's program, so the x86-64
  filter is checked on the arm64 gate too. Not chosen: the kernel alone,
  which only runs the native architecture's filter.

## Components

### Identities: `config/identities.kdl` and `tools/identgen/`

- **Job:** R1 to R3.
- **Depends on:** the Python standard library and the shared KDL edge.
- **Interface:** run as `$PYTHON -m tools.identgen <input> <header>` from
  the repository root ([Python import root](#python-import-root-pyprojecttoml-and-the-tools-callers));
  typed for `mypy --strict`.
  - `identities.py` (core): `Identity(name, uid, gid)`, a frozen
    dataclass; `IdentityError`; `check(nodes: Sequence[RawNode]) ->
    list[Identity]`, raising `IdentityError("<name>: <problem>")` for the
    first offending node and its first broken row of
    [Identities file](spec.md#identities-file), a node with `children`
    being malformed and a KDL boolean not counting as an integer;
    `render_header(source, identities) -> str`.
  - `__main__.py` (edge): reads the input, parses with `kdlnodes.parse`,
    checks and renders before writing anything, then writes the header;
    on `IdentityError` or `KdlInputError` prints `<input>: <message>` to
    stderr and exits 1; a wrong argument count prints a usage line and
    exits 2.

### Shared KDL edge: `tools/kdlnodes/`

- **Job:** turn KDL v2 text into plain nodes for `identgen` and `pathgen`,
  so neither holds a copy of the edge (Q1's duplication check).
- **Depends on:** `ckdl`, already pinned.
- **Interface:**
  - `nodes.py` (no `ckdl`): `RawNode(name, args, props, children,
    annotated)`, frozen, moved unchanged from `pathgen.tree`, and
    `KdlInputError(Exception)`.
  - `parse.py` (edge, the only `ckdl` import under `tools/`): `parse(text)
    -> tuple[RawNode, ...]`, pathgen's present conversion, raising
    `KdlInputError` with the parser's message.
- **`pathgen` after the move:** `tree.py` imports `RawNode` from
  `kdlnodes.nodes`; `pathgen/kdl_input.py` goes; `__main__` calls
  `kdlnodes.parse.parse` and catches `KdlInputError` beside `PathgenError`
  with the same line, so pathgen's outputs and messages don't change; its
  Makefile rule depends on `tools/kdlnodes/*.py` too.

### Python import root: `pyproject.toml` and the tools' callers

- **Job:** Q1's mutation score. mutmut names a mutant by its file's path
  from the repository root, such as `tools.identgen.identities.*`, and
  finds its tests by the module name they import, so the two must match.
- **Interface:**
  - Every tool under `tools/` imports as `tools.<pkg>`: `tools/` is a
    namespace package, with no `__init__.py`; a tool's modules import their
    own package and `tools.kdlnodes` by that full name; and every caller
    runs a tool as `$PYTHON -m tools.<pkg>` with the repository root as its
    working folder or `PYTHONPATH`: the Makefile's paths and identities
    rules, `scripts/audit`'s vendortree check, `scripts/fetch-release.sh`
    and the tests that run one. Elsewhere this design names modules without
    the `tools.` prefix, except in the import-rule tests below.
  - The import-rule tests name modules in full, as the tools now import
    them: each `imported_names` call passes `tools.<pkg>` as the package,
    and the forbidden sets name `tools.kdlnodes.parse` and
    `tools.<pkg>.__main__` (`ckdl` and the I/O modules as now). Each
    package's finder self-test, as pathgen's is, feeds a `from
    tools.kdlnodes import parse` and a relative import of the package's
    `__main__` and expects both caught.
  - `pyproject.toml`: pytest's `pythonpath` and mypy's `mypy_path` name `.`
    where they named `tools`. mutmut keeps `source_paths = ["tools/"]` and
    gains `also_copy` for the files the tests read (`config/` and
    `src/commands/org.solibre.init/`) and `pytest_add_cli_args = ["-m",
    "not subprocess"]`: a test that runs a tool with `python -m`, which
    mutmut's copy can't drive, carries the registered `subprocess` marker
    and still runs in the gate.
  - `scripts/audit`'s `mutation_tests` keeps the `tools/` prefix when it
    turns a changed path into a pattern, so `tools/identgen/identities.py`
    becomes `tools.identgen.identities.*`.

### Build: the Makefile

- **Job:** R2, R17, R20, and building the helper (R9).
- **Interface and rules:**
  - `IDENTITIES_H := $(OBJ)/include/solibre/identities.h`. A stamp rule,
    `$(call stamped,identities)`, on the KDL file, `tools/identgen/*.py`,
    `tools/kdlnodes/*.py` and `$(call missing,$(IDENTITIES_H))`, runs the generator into
    `$(IDENTITIES_H).new`, then `INSTALL_TO` and touches the stamp; the
    header follows the stamp with `$(NO_COMMAND)`. A generator error stops
    the recipe before `INSTALL_TO`, so the header stays as it was (R3).
  - The header is an order-only prerequisite of every init object, beside
    `$(PATHS_H)`, joins `HEADER_DEPS` for the test objects, and is a
    prerequisite of `_compile`, since no build object includes it yet. A
    new `_headers` goal makes both generated headers, which the gate's C
    checks call in place of `_paths`.
  - Constants: `SANDBOX_BUNDLE := org.solibre.sandbox`,
    `SANDBOX_CHECK_COMMAND := sandbox-check`, and the bundle's file list
    `SANDBOX_FILES := $(SANDBOX_CHECK_COMMAND):0755 manifest.kdl:0644`,
    from which `EDITION_INPUTS` and `STAGE_EDITION` take its entries as
    for the other bundles; the manifest uses the existing copy rule.
  - **Helper:** `$(OBJ)/sandbox/%.o` from the bundle's `.c` files, keeping
    their `core/` and `sys/` folders, with `SANDBOX_CC = $(CC) $(CFLAGS)
    -O2 -D_DEFAULT_SOURCE` and `-MMD -MP`; `core/filter.o` and
    `sys/sandbox.o` archived into `$(OBJ)/sandbox/libsandbox.a`. Every
    symbol the core exports carries the `sandbox_` prefix, so the archive
    needs no localising step.
  - **Consumer interface:** a program using the helper, `sandbox-check`
    now and the display core and scene workers later, compiles with
    `-Isrc/commands/org.solibre.sandbox`, includes `"sandbox.h"`, the only header
    at the bundle's top level, and links `$(OBJ)/sandbox/libsandbox.a`;
    `SANDBOX_INCLUDE` and `SANDBOX_LIB` name the two.
  - **`sandbox-check`:** a stamp rule on `sandbox-check.o`, `sys/check.o`
    and the library links `-static` into the bundle file's `.new`, then
    `INSTALL_TO`, so the image rebuilds only for new bytes (R20); the
    bundle file follows the stamp. `sys/check.o` isn't archived.
  - **Tests:** a test program's kind may be `sandbox-core` or
    `sandbox-sys`, mapping `sandbox-<k>/test_<name>` to
    `src/commands/org.solibre.sandbox/tests/<k>/test_<name>.c`, and to the subject
    `src/commands/org.solibre.sandbox/<k>/<name>.c` for Mull. A core test links
    with the helper's core alone; a sys test with the core and
    `sys/<name>.c`. `SANDBOX_HEADERS`, the bundle's and its tests'
    headers, is a list of its own, not part of `INIT_HEADERS`; through
    `is_sandbox`, `test_cppflags` gives the sandbox kinds no init flags and
    `test_deps` only `SANDBOX_HEADERS` and `tests/support/*.h`, so a
    sandbox header recompiles no init test and an init header no sandbox
    test. The init's test objects depend on `tests/support/*.h` too.
    `_test` runs pytest over `tools/identgen/tests` and `tools/kdlnodes/tests` too.
  - `_sandbox-imports` runs `scripts/check-sandbox-imports.sh`, which calls
    `scripts/check-step-imports.sh` on the helper's core and edge objects
    and lists the library's global symbols ([Boundary rules](#boundary-rules)).
    A new script, because checkmake limits a recipe to five lines.

### Spawn edge: `sys/process`

- **Job:** R4 to R7 and R25.
- **Interface:** `struct process_start` becomes `device` (was `tty`),
  `session` (`enum process_session`: `PROCESS_ON_TERMINAL`, which makes
  the device the controlling terminal with `TIOCSCTTY` as now, or
  `PROCESS_AS_SERVICE`, which doesn't), `program`, `argv`, `envp`, `dir`,
  `umask`, `uid` and `gid`. The child: signals reset, `setsid`, the
  device opened with `O_NOCTTY` onto fds 0 to 2, the `ioctl` only on a
  terminal, the other fds closed, then `setgroups(0, NULL)`, `setgid`,
  `setuid`, `chdir`, `umask`, `execve` (R5). Each failure goes through the
  pipe as now (R6). The parent changes no id of its own (R7).

### Console shell steps and fakes

- **Job:** R8.
- **Interface:** `spawn_shell` sets `.session = PROCESS_ON_TERMINAL`,
  `.uid = SHELL_UID` and `.gid = SHELL_GID`, both 0, named in
  `console-shells.c` with a comment that the shells run as root until the
  accounts work. The fake `process_spawn` records
  `spawn <device> <program> <argv…> | <envp…> <folder> <umask> uid=<u>
  gid=<g> terminal|service`.

### Sandbox helper: `src/commands/org.solibre.sandbox/`

- **Job:** R9 to R15, R21.
- **Depends on:** the C library and the kernel's UAPI headers
  (`linux/filter.h`, `linux/seccomp.h`, `linux/audit.h`).
- **Layout:** `sandbox.h` is the only header at the bundle's top level,
  beside `sandbox-check.c` and `manifest.kdl`; the private core is under
  `core/` and the edge under `sys/`, as in the init bundle, and the
  bundle's files include each other by relative path (`"../sandbox.h"`,
  `"../core/filter.h"`). `sys/check.c` is `sandbox-check`'s case runner,
  linked into the command only, not into `libsandbox.a`.
- **Interface:**
  - `sandbox.h` (public): [Sandbox helper](spec.md#sandbox-helper)'s
    declarations, `<stddef.h>` its only include, the `#error` of R9 for any
    architecture but `__x86_64__` and `__aarch64__`, and `extern "C"`
    under `__cplusplus`, with `sandbox_enter` marked `warn_unused_result`
    through `SANDBOX_MUST_USE`. Its comment says `sandbox_enter` may be called
    from any thread and uses about 8 KiB of the caller's stack.
  - `core/filter.h`/`core/filter.c` (core, no system calls):
    `SANDBOX_FILTER_MAX_INSNS` (`5 + 2 * SANDBOX_MAX_RULES`) and `int
    sandbox_filter_build(const struct sandbox_rule *rules, size_t count,
    uint32_t arch, struct sock_filter *prog, unsigned short *len)`, which
    returns `-EINVAL` for every case of
    R12, writing nothing, or 0 with the program: load `arch`, kill unless
    it is `arch`; load `nr`; per rule, `JEQ` and `RET` of
    `SECCOMP_RET_ALLOW` or `SECCOMP_RET_ERRNO | err`; then
    `SECCOMP_RET_KILL_PROCESS`. An x32 number never equals a rule, as no
    rule is above 4095, so R11's bit 30 needs no code of its own.
  - `sys/arch.h` (private): `ARCH_AUDIT`, the native audit architecture;
    with `sandbox.h`, the only files that test the architecture.
  - `sys/sandbox.c` (edge): `sandbox_enter` calls `sandbox_filter_build` with
    `ARCH_AUDIT`, then `prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0)`, then
    `syscall(SYS_seccomp, SECCOMP_SET_MODE_FILTER, SECCOMP_FILTER_FLAG_TSYNC
    | SECCOMP_FILTER_FLAG_TSYNC_ESRCH, &prog)`, returning 0 or the negative
    errno (R12, R13). R14's narrowing and inheritance are the kernel's.
  - `manifest.kdl`: R21's comment.

### Sandbox check: `src/commands/org.solibre.sandbox/sandbox-check.c`

- **Job:** R17, R18.
- **Depends on:** `sandbox.h`, the C library and its threads.
- **Interface:**
  - `sys/check.h`/`sys/check.c` (edge, both architectures): `struct
    check_case` (name, function, expected end: exit 0 or `SIGSYS`) and
    `int check_run(const struct check_case *cases, size_t count, FILE
    *out)`. For each case it flushes `out`, forks and waits; the child sets
    `RLIMIT_CORE` to 0 and runs the function, which ends the child itself;
    when the function returns, the child `_exit`s 1. It writes the
    case's line ([Sandbox check](spec.md#sandbox-check-cases)) to `out`
    and returns 0 when every case passed, 1 otherwise.
  - `sandbox-check.c`: `main` prints the usage line and exits 2 for any
    argument, otherwise returns `check_run` over its `static const` table
    of the six cases, with `stdout`. Each case function builds its own
    rule list with the calls it needs to finish (such as `exit_group`),
    enters and makes its call. The `32-bit` and `x32` cases use x86-64
    inline assembly and `syscall`; the program is built only for x86-64.

### Kernel configuration: `config/kernel.config`

- **Job:** R16: the three lines.

### Smoke test: `scripts/smoke-test.sh`

- **Job:** R19: a `sandbox|step_sandbox` entry before `powers off`, whose
  function sends the row's command, takes the session output's lines
  beginning `sandbox-check: `, `status ` or `files `, and passes only when
  they are exactly the six `ok` lines, `status 0` and `files 0`, in that
  order.

### Gates and tests: `scripts/check`, `scripts/audit`, `scripts/check-lines.sh`, `tests/`

- **Job:** [Testing](#testing) and the [boundary rules](#boundary-rules)
  (Q1, Q2, Q4).
- **Interface:**
  - `check-lines.sh`: `build-steps` gains `-m tools.identgen` and `sandbox` among
    the work folders; new rules `arch-test` (`__x86_64__`, `__aarch64__`,
    `__i386__`), `nested-include` (a `#include "` whose name holds a `/`
    other than a leading `../`, `core/`, `sys/`, `../core/` or `../sys/`:
    one pattern for the includes with a slash, and a second, `rule_allowed`,
    for the names to let through, since the gate runs the script on the
    host, whose `grep` has no lookahead) and `sys-include` (a `#include "`
    whose name holds `sys/`).
  - `scripts/check`: `INIT_FLAGS` makes `_headers`; the existing `core
    includes` check narrows to `src/commands/org.solibre.init/core/*`, as the sandbox
    core includes Linux headers by design; checks for `_sandbox-imports`, `arch-test` over `core/filter.c`, `core/filter.h`,
    `sys/sandbox.c`, `sys/check.c` and `sys/check.h`, `nested-include` over the bundle's files, and
    `sys-include` over its `core/`.
  - `gcovr.cfg` adds `core/filter.c`, `sys/sandbox.c` and `sys/check.c`;
    `pyproject.toml` adds `tools/identgen/tests` and `tools/kdlnodes/tests` to
    `testpaths` and `tools/identgen` and `tools/kdlnodes` to coverage's
    `source`.

### Documents

- **Job:** R22 to R24: the README's layout lines; console-shell's
  Edition layout, Smoke test row and change log row; gui.md's Open items
  lines. The builder edits each in the commit of the part it describes.
- **Earlier documents:** the import root's new invocations, each with a
  change log row naming process-identities: console-shell's design
  (`vendortree`'s Interface, `PYTHONPATH=<repo>/tools $PYTHON -m
  vendortree`) and filesystem-hierarchy's design (`pathgen`'s `__main__.py`,
  `python -m pathgen`) become `$PYTHON -m tools.<pkg>` from the repository
  root.

## Boundary types

- **KDL to the generators:** `ckdl` values, turned into `RawNode` in
  `kdlnodes.parse`; `Identity` values from the core to the renderer. **Generator
  to C:** the header's macros.
- **Steps to `process_spawn`:** `struct process_start`, with `uid_t` and
  `gid_t` the steps set from their constants.
- **Caller to the helper:** `struct sandbox_rule` and a count, validated
  once in `sandbox_filter_build`. **Core to edge:** `struct sock_filter` and a
  length, the kernel's own ABI types. **Kernel to caller:** a negative
  errno.
- **`sandbox-check` to the smoke test:** its stdout lines and exit status.

## Flows

- **`make build`:** paths; identities (R2, R3); the init, whose objects see
  the headers; the helper, its library and `sandbox-check` (R9, R17); the
  edition image when a bundle file changed (R20); the rest as now.
- **Spawn as an identity:** steps fill `process_start` → fork → child: R5's
  sequence, failures over the pipe → parent reaps on failure (R4 to R7,
  R25). Console shells take the same path as uid 0 (R8).
- **`sandbox_enter`:** `sandbox_filter_build` (R12) → `no_new_privs` → seccomp
  with `TSYNC` (R10, R13); the kernel then applies R10, R11 and R14.
- **Smoke test:** after `console log level`, `sandbox` runs
  `sandbox-check` (R18, R19), then `powers off`.

## State and concurrency

- **Init:** unchanged; the identity change happens only in the child,
  after `fork`.
- **Helper:** no state; the program lives in `sandbox_enter`'s frame.
  The kernel applies the filter to every thread at once and fails the
  whole call when one can't take it, so callers need no lock.
- **`sandbox-check`:** each case's state is its own child's.
- **Build:** the identities stamp and `build/obj/sandbox/` belong to their
  rules alone, so `-j` runs them beside the other components.

## Errors

- **Generator:** `IdentityError` and `KdlInputError` become one line on
  stderr and exit 1 in `__main__`; the header is untouched.
- **Spawn edge:** the failing step's negative errno, as now.
- **Helper:** `-EINVAL` from the core, the kernel's negative errno from the
  edge; it prints nothing (R15).
- **`sandbox-check`:** a line per case and the status, from `check_run`,
  and the usage line.

## Dependencies

- **Linux seccomp filters** (`CONFIG_SECCOMP_FILTER`, kernel 5.7 or later
  for `TSYNC_ESRCH`) and **IA-32 emulation** for R11's case: the vendored
  kernel, configured by R16.
- **ckdl:** the KDL parser `pathgen` already uses, now only through
  `tools/kdlnodes`.
- **Guides:** none beyond the brief's. The bats test of `sandbox.h` as
  C++ compiles an inline snippet with the image's `g++`, adding no C++
  file.

## Testing

- **Shared test support:** `tests/support/check.h`, moved from
  `src/commands/org.solibre.init/tests/`, and `tests/support/self.h`, which both
  bundles' tests include by relative path.
- **Gate:**
  - Python, under pytest and coverage as `tools/pathgen/tests/` is, and mutmut
    through the [Python import root](#python-import-root-pyprojecttoml-and-the-tools-callers):
    `tools/identgen/tests/`: `test_identities.py` (each table row, first
    offender and first row, the header's text, fed `RawNode`s);
    `test_main.py` (success, an error writing nothing, invalid KDL, usage);
    `test_config.py` (R1 against the real file); `test_imports.py` (the
    import rule). `tools/kdlnodes/tests/`: `test_parse.py`, pathgen's
    `test_kdl_input.py` moved, and `test_imports.py`. pathgen's other
    tests stand, importing `RawNode` from `kdlnodes.nodes`.
  - `src/commands/org.solibre.sandbox/tests/core/test_filter.c`, with `bpf_run.h`, a
    test-side interpreter of the three opcodes the core emits that fails
    on any other: every R12 rejection with nothing written, the edges (0
    and 4095, 512 and 513 rules, count 0), and, for both audit
    architectures, the native arch with an allowed, an errno and an
    unlisted number, another arch, and an x32 number.
  - `src/commands/org.solibre.sandbox/tests/sys/test_sandbox.c`, native, one forked child
    per case (an errno case uses `getgid`, not `getppid`: LeakSanitizer's
    exit-time tracer calls `getppid` and hangs on a failure): R10's three outcomes, from a second thread too; R11 under
    `#if defined(__x86_64__)` in the test; R12 in the parent, with
    `PR_GET_NO_NEW_PRIVS` and `Seccomp_filters` unchanged; R13's `-ESRCH`
    (a thread with a filter of its own, installed by the test) and a
    kernel refusal (stacking 512-rule filters past the kernel's
    instruction limit); R14 (narrowing, the latest errno, inheritance
    across `fork` and `execve` of the test itself). The children that must
    keep their coverage counters enter with every number below
    `SANDBOX_MAX_RULES` allowed and `exit` normally.
  - `src/commands/org.solibre.sandbox/tests/sys/test_check.c`, native, `check_run`
    over cases of its own writing to a temporary stream (R18): a passing
    exit and a passing `SIGSYS` give `ok` lines and 0; a case expected to
    exit 0 that exits 3, one expected to be killed that exits 0, and one
    killed by `SIGTERM` give `failed (exited 3)`, `failed (exited 0)` and
    `failed (killed by signal 15)`, and 1; a case that exits 0 only when
    its `RLIMIT_CORE` is 0 passes.
  - `sys/test_process.c` adds: a start as `display`, from the generated
    header, reporting its `Uid`, `Gid`, `Groups`, `CapPrm`, `CapEff` and
    `CapAmb` lines (R4); `EACCES` for a root-only folder and a 0700
    program (R5), each reaped (R6); the parent's same lines unchanged
    (R7); a service on a pseudo-terminal with `tty_nr` 0, and a missing
    device's `-ENOENT` (R25).
  - `steps/test_console_shells.c`: the `spawn` events with `uid=0 gid=0
    terminal` (R8).
  - Bats: `make_identities.bats` (the header from the real file, compiled
    with `-std=c99 -Wall -Wextra -Werror`; a broken file failing the build
    with its line and keeping the header; a comment edit keeping the
    header's time); `make_noop_build.bats` (R2: a probe include in an init
    source, then a uid change recompiling only that object; R20: a
    comment edit to the helper recompiling only it and running no
    `mkfs.erofs`, a real change rebuilding the image);
    `sandbox_header.bats` (R9: the header under `clang-18 --target` for
    x86-64 and aarch64, the `#error` for riscv64, and C++ seeing
    `sandbox_enter` unmangled); `check_lines.bats` for the new rules;
    `smoke_test.bats` for the `sandbox` step.
- **Audit:** `edition_image.bats` (R17: listing, modes, `readelf` showing
  no interpreter and no `NEEDED`); `sandbox_check.bats` (R18's usage line
  and exit 2); `component_rebuilds.bats` (the helper's sources and the
  identities file); the no-change build; the smoke test (R18's no file
  and no core file, R19, Q3); Mull's 80% over `test_filter`,
  `test_sandbox`, `test_check`, `test_process` and
  `test_console_shells`; mutmut over every changed module under `tools/`,
  `identgen` and `kdlnodes` among them, with mutants tested; `jscpd`; and
  gcovr's floor (Q1, Q2).
- **By hand:** `make run`.
- **To prove in the spike:**
  - seccomp with `TSYNC_ESRCH` under the gate's container and Mull's
    read-only, capability-dropped, `no-new-privileges` one, on top of
    Docker's own filter, with the sanitizers in the children;
  - a child as uid 101 or 100 executing the test binary under `TEST_OBJ`
    (the volume's and bind mount's modes);
  - the instruction limit's errno for R13's refusal, and the
    `Seccomp_filters` status field;
  - static glibc threads in `sandbox-check` and the calls each case needs;
    `int 0x80` and the x32 bit on the vendored kernel;
  - a comment-only edit giving a byte-identical `sandbox-check`;
  - `clang-18 --target=riscv64-linux-gnu` reaching the `#error`.

## Traceability

| Id | Components |
| --- | --- |
| R1 | Identities (`config/identities.kdl`, `test_config.py`), Shared KDL edge |
| R2 | Identities, Shared KDL edge, Build, Gates and tests (`make_identities.bats`, `make_noop_build.bats`) |
| R3 | Identities, Shared KDL edge, Build, Gates and tests (`make_identities.bats`) |
| R4 | Spawn edge, Gates and tests (`sys/test_process.c`) |
| R5 | Spawn edge, Gates and tests (`sys/test_process.c`) |
| R6 | Spawn edge, Gates and tests (`sys/test_process.c`) |
| R7 | Spawn edge, Gates and tests (`sys/test_process.c`) |
| R8 | Console shell steps and fakes, Smoke test (`runs as uid 0`) |
| R9 | Sandbox helper (`sandbox.h`, `sys/arch.h`), Build (consumer interface), Gates and tests (`sandbox_header.bats`) |
| R10 | Sandbox helper, Gates and tests (`test_filter`, `test_sandbox`), Sandbox check |
| R11 | Sandbox helper (`core/filter.c`), Gates and tests, Sandbox check, Kernel configuration |
| R12 | Sandbox helper (`core/filter.c`), Gates and tests |
| R13 | Sandbox helper (`sys/sandbox.c`), Gates and tests (`test_sandbox`) |
| R14 | Sandbox helper, Gates and tests (`test_sandbox`) |
| R15 | Sandbox helper, Gates and tests (`_sandbox-imports`) |
| R16 | Kernel configuration, Build (`check-kconfig.sh`) |
| R17 | Build, Sandbox check, Gates and tests (`edition_image.bats`) |
| R18 | Sandbox check (`sys/check.c`), Smoke test, Gates and tests (`test_check`, `sandbox_check.bats`) |
| R19 | Smoke test, Gates and tests (`smoke_test.bats`) |
| R20 | Build, Gates and tests (`build-steps`, `make_noop_build.bats`, `component_rebuilds.bats`, audit) |
| R21 | Sandbox helper (`manifest.kdl`), Gates and tests (manifest test) |
| R22 | Documents |
| R23 | Documents, Gates and tests (`edition_image.bats`) |
| R24 | Documents |
| R25 | Spawn edge, Gates and tests (`sys/test_process.c`) |
| Q1 | Gates and tests (gcovr, Mull, Python gates, `jscpd`), Shared KDL edge, Python import root |
| Q2 | Gates and tests (native tests in both containers) |
| Q3 | Smoke test |
| Q4 | Gates and tests (`scripts/check`) |

## Boundary rules

Each is checked in `scripts/check` unless it says otherwise.

- The console-shell rules stand: the init core's includes, the step
  allowlist `STEP_LIBC_FNS` (unchanged), no string literal under
  `src/*/org.solibre.*/` beginning with `/` (now covering the sandbox
  bundle), `pid1-only` over `sys/process.c`.
- `core/filter.o` calls nothing but `memset`, `memcpy` and
  `__stack_chk_fail`, and `sys/sandbox.o` nothing but `core/filter.o`,
  `prctl`, `syscall`, `__errno_location` and `__stack_chk_fail`, so the helper prints,
  allocates and handles no signal (R15): `_sandbox-imports`. Every symbol
  `libsandbox.a` defines begins with `sandbox_`: `_sandbox-imports` too,
  with `nm --defined-only`.
- Only `sandbox.h` and `sys/arch.h` test the architecture:
  `check-lines.sh arch-test` over `core/filter.c`, `core/filter.h` and
  `sys/sandbox.c`.
- The sandbox bundle includes only system headers and its own:
  `check-lines.sh nested-include` over `src/commands/org.solibre.sandbox/` and its
  subfolders. Its core includes no edge header: `check-lines.sh
  sys-include` over `src/commands/org.solibre.sandbox/core/`.
- `identgen.identities` and `kdlnodes.nodes` import neither
  `kdlnodes.parse`, a `__main__`, `ckdl`, `os`, `sys`, `io` nor
  `pathlib`; `pathgen`'s rule names `kdlnodes.parse` where it named
  `pathgen.kdl_input`; and only `kdlnodes.parse` imports `ckdl`:
  `tools/identgen/tests/test_imports.py`, `tools/kdlnodes/tests/test_imports.py` and
  `tools/pathgen/tests/test_imports.py`, using `tests/support/import_rule.py`, with the
  full `tools.` names of the [Python import root](#python-import-root-pyprojecttoml-and-the-tools-callers).
- Only `core/filter.o` and `sys/sandbox.o` are archived into
  `libsandbox.a`; `sys/check.o` links into `sandbox-check` alone, so
  `_sandbox-imports` doesn't cover it.

## Change log

| Date | Components | Change | Why |
| --- | --- | --- | --- |
| 2026-11-11 | Build, Gates and tests | `_sandbox-imports` is a script, `scripts/check-sandbox-imports.sh`; `nested-include` is two patterns, for the host's `grep`; the `core includes` check covers the init core only. | spike: checkmake's five-line recipe limit; the gate runs `check-lines.sh` on macOS; the sandbox core includes `<linux/filter.h>`. |
| 2026-11-11 | Testing | The errno cases in sanitized children use `getgid`: LeakSanitizer's `getppid` fails and hangs the exit. | spike |
| 2026-11-11 | Boundary rules | `core/filter.o` and `sys/sandbox.o` may also call `__stack_chk_fail`. | spike-1 spec-reviewer 6: the build's stack protector adds it; the row was missing. |
| 2026-11-11 | Shared KDL edge, Identities, Build, Boundary rules, Testing | A shared `tools/kdlnodes/` (`RawNode`, `KdlInputError`, `parse`) replaces `identgen`'s copied edge and `pathgen/kdl_input.py`; `identgen` checks `RawNode`s. | spike-1 spec-reviewer 1, architecture-reviewer 1: the copy fails the audit's `jscpd`. |
| 2026-11-11 | Build, Testing | `SANDBOX_HEADERS` is separate from `INIT_HEADERS`; the sandbox test kinds take no init flags and depend only on their own and the shared test-support headers. `check.h` and `self.h` move to `tests/support/`. | spike-1 architecture-reviewer 2 and 3: the two bundles' tests were coupled. |
| 2026-11-11 | Sandbox check, Build, Gates and tests, Testing | The case runner and line format move to `sys/check.c` (`check_run`), tested natively by `test_check`; `sandbox-check.c` keeps `main` and the cases. | spike-1 spec-reviewer 2: nothing tested the `failed` lines and exit 1. |
| 2026-11-11 | Smoke test, Testing | `step_sandbox` compares the session's `sandbox-check: `, `status ` and `files ` lines with the expected block, and checks the new `files 0` line. | spike-1 spec-reviewer 2 and 5: the spec's new smoke row; the design named `step_has_line`, which the code doesn't use. |
| 2026-11-11 | Sandbox helper | The Layout says `sys/check.c` is `sandbox-check`'s case runner, linked into the command only. | design-3 architecture-reviewer 1: the Layout called all of `sys/` the helper's edge. |
| 2026-11-11 | Python import root, Identities, Gates and tests, Testing, Traceability, Alternatives | The tools import as `tools.<pkg>` from the repository root and run as `-m tools.<pkg>`; pytest and mypy name `.` for `tools`; mutmut gains `also_copy` and skips `subprocess`-marked tests; the audit's patterns keep `tools.`. | spike-2 spec-reviewer 1: under `pythonpath = ["tools"]` the tests import `identgen.*` while mutmut keys `tools.identgen.*`, so it scores nothing. |
| 2026-11-11 | Sandbox check | `check_run`'s child `_exit`s 1 when a case function returns. | spike-2 spec-reviewer 4: the design said 0, which would pass such a case. |
| 2026-11-11 | Python import root, Boundary rules | The import-rule tests pass `tools.<pkg>` to `imported_names`, forbid `tools.kdlnodes.parse` and `tools.<pkg>.__main__`, and each finder self-test catches a `from tools.kdlnodes import parse` and a relative import. | design-4 architecture-reviewer 1: with bare names the rules match nothing under the new import root. |
| 2026-11-11 | Documents | Console-shell's and filesystem-hierarchy's designs get the `$PYTHON -m tools.<pkg>` invocations, with change log rows. | design-4 architecture-reviewer 2: their documented commands would no longer run. |
| 2026-11-11 | Python import root | mutmut's `also_copy` names the folder `src/commands/org.solibre.init/` for the manifest, not the file. | 1.3: mutmut 3 fails copying a file whose folder it hasn't made. |
| 2026-11-11 | Sandbox helper | `sandbox.h` marks `sandbox_enter` `warn_unused_result` through `SANDBOX_MUST_USE`. | rebuild-2 spec-reviewer 1 (security-reviewer 1). |
| 2026-12-13 | Python import root: `pyproject.toml` and the tools' callers, Build: the Makefile, Sandbox helper: `src/commands/org.solibre.sandbox/`, Sandbox check: `src/commands/org.solibre.sandbox/sandbox-check.c`, Gates and tests: `scripts/check`, `scripts/audit`, `scripts/check-lines.sh`, `tests/`, Testing, Boundary rules, Change log | Paths moved by source-layout. | source-layout R14. |
