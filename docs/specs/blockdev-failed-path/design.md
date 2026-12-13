# Design: blockdev-failed-path

## Kind of software

OS components: the change is in the early-boot stage, a PID 1 program
with a core, thin Linux edges in `sys/` and steps that reach Linux only
through `sys/`. The structure is the one in
`docs/specs/filesystem-hierarchy/design.md` (the old design), and this
design changes only the `blockdev` edge, the early-boot step that calls it,
their fake and tests, and the gate.

## Approach

`blockdev.c` becomes the only place that knows the block devices folder.
`blockdev_scan` builds the folder and hands it to a new
`blockdev_scan_dir`, which scans any folder and copies it to `failed` on a
scan failure. This is the same split as `rootfs_delete_initramfs` and
`rootfs_delete_below`, and for the same reason: a native test can scan a
temporary folder. `scan_partitions` passes a buffer and prints what comes
back.

Alternatives considered, each an unattended decision:

- **Test seam:** an exported `blockdev_scan_dir(dir, …)`. Not chosen:
  building `blockdev.c` for the test against another `paths.h`, which
  tests a build no boot uses and needs a second generated header; and
  passing the sysfs mount point instead of the folder, which keeps a join
  that can fail in the function the test covers.
- **The folder as a build constant (R5):** `blockdev.c` joins
  `SOLIBRE_PATH_VIRTUAL_KERNEL` and its own `class/block` name with
  `path_join` into a buffer whose size is computed from those two
  constants, so the join always fits and has no failure branch. Not
  chosen: a string literal `SOLIBRE_PATH_VIRTUAL_KERNEL "/class/block"`,
  which breaks the opengrep rule `solibre-no-absolute-path-literal` (it
  matches any literal starting with `/`) and would need a suppression;
  and adding the folder to `config/paths.kdl`, which holds hierarchy
  paths, not kernel-defined names.
- **Keeping R8 true later:** a grep in `scripts/check` (see Boundary
  rules) for `class/block`. Not chosen: a gate for `BLOCKDEV_NAME`, since
  once the macro is gone from `blockdev.h` any use of it fails to compile,
  so a one-off grep in Testing is enough.

## Components

### Block devices edge: `src/commands/org.solibre.init/sys/blockdev.c`, `.h`

- **Job:** list the block devices folder and parse each device's `uevent`
  file into `struct part`, as before (old spec R24), and name the folder
  on a scan failure (R1 to R5).
- **Depends on:** the core (`partitions`, `path`), `sys/files`, and
  `<solibre/paths.h>`.
- **Interface** (`blockdev.h`, kernel-doc comments, no macros):
  - `int blockdev_scan(struct part *v, size_t cap, size_t *n, char *failed, size_t size)`
    as in the spec's Interfaces. It scans the block devices folder by
    calling `blockdev_scan_dir`.
  - `int blockdev_scan_dir(const char *dir, struct part *v, size_t cap, size_t *n, char *failed, size_t size)`
    scans `dir`, with `blockdev_scan`'s returns. On a scan failure it
    writes `dir` to `failed` with `snprintf("%s")`, which gives R2's cut
    and its `size` 0 case, as `rootfs.c`'s `fail_at` does. On a return of
    0 it never touches `failed` (R3). Its comment says it exists so a test
    can scan a temporary folder, as `rootfs_delete_below`'s does.
- **Private to `blockdev.c`:** the kernel-defined name `class/block`,
  under a macro not called `BLOCKDEV_NAME` (R8), such as
  `CLASS_BLOCK_NAME`, and the folder buffer of
  `sizeof(SOLIBRE_PATH_VIRTUAL_KERNEL) + sizeof(CLASS_BLOCK_NAME)` bytes:
  one byte per character, one for the slash and one for the NUL, so
  `path_join` cannot report `-ENAMETOOLONG` (R5). Its result is discarded
  with a `(void)` cast and a comment saying why it always fits. A device
  whose `uevent` path doesn't fit is still skipped, as now.

### Early-boot steps: `src/commands/org.solibre.init/steps/early-boot-steps.c`

- **Job:** `scan_partitions` fails the boot with
  `cannot read <failed>: <strerror>` (R6).
- **Depends on:** `sys/blockdev.h`, `sys/pid1.h`, as before.
- **Interface:** unchanged (`boot_partitions`). Inside, `scan_partitions`
  holds a `char failed[PATH_BYTES]` (256 bytes, the file's existing path
  size, which holds the 28 bytes of the folder and its NUL), passes it to
  `blockdev_scan`, and has no `path_join` and no `path too long` branch
  for the scan. The step's other uses of `path.h` and
  `SOLIBRE_PATH_VIRTUAL_KERNEL` stay.

### Fake edges: `src/commands/org.solibre.init/tests/fakes/`

- **Job:** a fake `blockdev_scan` with the real signature (R9).
- **Interface:** `struct fake` gains `const char *scan_failed`, the path
  the fake scan names. On a scripted failure (`scan_err` from scan
  `scan_err_from` on) the fake writes it to `failed` with
  `snprintf("%s")`, or the empty string when it is `NULL`, as the fake
  `rootfs_delete_initramfs` does with `delete_failed`. On success it leaves
  `failed` alone. The fakes define no `blockdev_scan_dir`, so a step that
  called it would fail to link the step tests.

### Gate: `scripts/check`, `Makefile`, `gcovr.cfg`

- **Job:** run the new native edge test and the R8 rule.
- **Interface:**
  - `Makefile`: `test_sources` adds `BLOCKDEV_TEST_SRCS`
    (`$(INIT_SRC_DIR)/sys/files.c`) for `sys/test_blockdev`, in the one
    static pattern rule that builds every C test program, since the
    program links `files.c` as well as its own source and the core.
    Unattended decision: checkmake's `phonydeclared` rejects a recipe-less
    rule that only adds the prerequisite, and a separate rule would copy
    the pattern's recipe (as the first version did). Not chosen: adding
    `files.c` to `SYS_TEST_DEPS`, which links it into every edge test, and
    a checkmake suppression. `BLOCKDEV_TEST_SRCS` is shared with
    `_c-test-programs`.
  - `gcovr.cfg`: a `filter` line for `src/commands/org.solibre.init/sys/blockdev.c`,
    with the other edges that run in a temporary directory. The 80% floor
    stays.
  - `scripts/check`: one `check` line running `scripts/check-lines.sh
    class-block` over `files 'src/commands/org.solibre.init/*' 'src/commands/org.solibre.init/tests/fakes/*' ':!src/commands/org.solibre.init/sys/blockdev.c'`.

### The old design: `docs/specs/filesystem-hierarchy/design.md`

The builder makes three edits in the implementing commit:

- The `blockdev.h` entry under Init edges becomes: "`blockdev.h`:
  `blockdev_scan(struct part *v, size_t cap, size_t *n, char *failed, size_t size)`
  reads each device's `uevent` file in the block devices folder
  (`class/block` under `SOLIBRE_PATH_VIRTUAL_KERNEL`) with `files_read`
  and parses it with `partitions_parse_uevent`. It returns `-E2BIG` when
  more than `cap` partitions remain, passes on the listing's error, and on
  either names the folder in `failed`, so only `blockdev.c` builds it. It
  calls `blockdev_scan_dir(dir, …)`, which does the same for any folder,
  so a native test can scan a temporary directory."
- Boundary rules gain: "No file in `src/commands/org.solibre.init/` or
  `src/commands/org.solibre.init/tests/fakes/` but `sys/blockdev.c` contains
  `class/block`. A grep checks it."
- The change log gains the row: `| <date> | Init edges, Boundary rules |
  blockdev_scan names the block devices folder in
  failed, as rootfs_delete_initramfs does, and blockdev_scan_dir scans
  any folder for a native test. scan_partitions prints that path, and
  blockdev.h no longer exports BLOCKDEV_NAME. | architecture-reviewer 2
  and cleanliness-reviewer 4 (rebuild-1), option 2: the step rebuilt the
  edge's path. |`, with the names in backticks as the other rows have
  them.

## Boundary types

- **`blockdev` edge to the steps:** `struct part` values, a negative
  errno, and on a failure the folder's path as a NUL-terminated string in
  the caller's buffer. The step treats that path as opaque text for the
  message.

## Flows

- **Boot, partitions (R6):** `boot_partitions` calls `scan_partitions`,
  which calls `blockdev_scan(v, PARTITIONS_MAX, &n, failed, sizeof(failed))`.
  That builds the folder (R5) and calls `blockdev_scan_dir`, which lists
  it with `files_names` and reads each device as now (R4). On a listing
  error or `-E2BIG` it copies the folder to `failed` (R2) and returns the
  errno, and the step calls `pid1_fail(…, "cannot read %s: %s", failed,
  strerror(-err))`. On 0, `failed` is untouched (R3) and the retry loop
  goes on as before.

## State and concurrency

None. Every buffer belongs to the caller on its stack, as before.

## Errors

The edge returns the same negative errnos as before (R4) and prints
nothing. The step is still the only place the scan failure becomes text,
through `pid1_fail`.

## Dependencies

None new.

## Testing

- **Native edge test, `src/commands/org.solibre.init/tests/sys/test_blockdev.c`**,
  built with `sys/blockdev.c`, `sys/files.c` and the core under the
  sanitizers and coverage, writing under the scratch directory (with
  `scratch.h`). Its header names `blockdev-failed-path R2, R3, R4` and
  `filesystem-hierarchy R24`. Cases:
  - `blockdev_scan` itself returns `-ENOENT` and names
    `SOLIBRE_PATH_VIRTUAL_KERNEL "/class/block"` in a 64-byte buffer
    (R2's acceptance). It relies on the test container having no
    `/virtual`, and first checks that the folder is missing, failing the
    test with a message if it isn't.
  - `blockdev_scan_dir` on a missing folder names it; with a buffer shorter
    than the path it writes the cut, NUL-terminated prefix; with `size` 0
    it writes nothing (a sentinel byte survives) (R2).
  - A temporary folder of devices, each a folder holding a `uevent` file:
    two named partitions are found, and a device with no `PARTNAME=`, one
    with no `uevent` file and one whose name makes the `uevent` path too
    long are skipped (R4, old R24). The return is 0 and an `x`-filled
    64-byte `failed` is unchanged (R3).
  - The same folder with `cap` 1 returns `-E2BIG` and names the folder
    (R2, R4).
- **Step tests, `src/commands/org.solibre.init/tests/steps/test_early_boot_steps.c`:**
  the three scan-failure cases set `fake.scan_failed` to a test-local
  `SOLIBRE_PATH_VIRTUAL_KERNEL "/class/block"` and keep their exact
  messages (R7). A new case scripts `-EIO` with `/fake/class/block` and
  checks `cannot read /fake/class/block: Input/output error` (R6). The
  file drops its `blockdev.h` include and its use of `BLOCKDEV_NAME`.
- **One-off check (R8), run by the builder and the reviewers:**
  `grep -rn BLOCKDEV_NAME src tests Makefile` prints nothing, and the gate's
  `class/block` rule passes.
- **Gate and audit (Q1, Q2):** `scripts/check` with every gate unchanged
  but the additions above, and `make check`'s smoke test, which finds the
  main partition through the real scan and checks the boot's messages.

## Traceability

| Id | Components |
| --- | --- |
| R1 | Block devices edge |
| R2 | Block devices edge, Gate (native edge test) |
| R3 | Block devices edge, Gate (native edge test) |
| R4 | Block devices edge, Gate (native edge test, smoke test) |
| R5 | Block devices edge |
| R6 | Early-boot steps, Fake edges (step tests) |
| R7 | Fake edges (step tests) |
| R8 | Block devices edge, Early-boot steps, Fake edges, Gate (`class/block` rule) |
| R9 | Fake edges |
| Q1 | Early-boot steps, Gate (smoke test) |
| Q2 | Gate |

## Boundary rules

- The old design's rules all stand: the steps call only `steps/`, `sys/`,
  core and allowlisted libc functions (`nm -u`), and no C string literal
  under `src/*/org.solibre.*/` begins with `/` (opengrep).
- No file in `src/commands/org.solibre.init/` or `src/commands/org.solibre.init/tests/fakes/`
  but `sys/blockdev.c` contains `class/block`. `scripts/check-lines.sh class-block`,
  run by the gate, checks it.
- The steps never call `blockdev_scan_dir`. Linking the step tests against
  the fakes, which don't define it, checks it.

## Change log

| Date | Components | Change | Why |
| --- | --- | --- | --- |
| 2026-11-09 | Gate | `test_blockdev` gets an explicit rule with a copy of the `sys/test_%` recipe instead of a recipe-less rule. | spec-reviewer 2, architecture-reviewer 2 (spike-1): checkmake's `phonydeclared` rejects the recipe-less rule. |
| 2026-11-09 | The old design | The new boundary rule goes after the whole R8 bullet. | spec-reviewer 1, architecture-reviewer 1, bug-reviewer 1 (spike-1): the spike split the R8 bullet from its opengrep sentence. |
| 2026-11-09 | Gate, Boundary rules | The class/block rule runs through scripts/check-lines.sh, and the blockdev test's extra source is a variable that `test_sources` adds in the one test rule, which replaces the explicit rule and its copied recipe. | test-scaffolding R6, R7. |
| 2026-12-13 | Block devices edge: `src/commands/org.solibre.init/sys/blockdev.c`, `.h`, Early-boot steps: `src/commands/org.solibre.init/steps/early-boot-steps.c`, Fake edges: `src/commands/org.solibre.init/tests/fakes/`, Gate: `scripts/check`, `Makefile`, `gcovr.cfg`, The old design: `docs/specs/filesystem-hierarchy/design.md`, Testing, Boundary rules | Paths moved by source-layout. | source-layout R14. |
