# Spec: blockdev-failed-path

## Summary

In Solibre's early-boot init, the block-device scan `blockdev_scan`
(`src/commands/org.solibre.init/sys/blockdev.c`, `.h`) names the folder it failed
on through a `failed` out-argument, as `rootfs_delete_initramfs` already
does. The early-boot step that calls it, `scan_partitions` in
`src/commands/org.solibre.init/steps/early-boot-steps.c`, prints that path instead
of building its own copy, so it drops its `path too long` branch, and
`blockdev.h` stops exporting `BLOCKDEV_NAME`. This closes the deferred
findings architecture-reviewer 2 and cleanliness-reviewer 4 of
`.vibes/filesystem-hierarchy/review/rebuild-1/` by their second option.
What a booting machine prints does not change.

## Scope

**In scope:**

- `blockdev_scan`'s interface and its comment in `blockdev.h`.
- `scan_partitions`' failure message.
- The fake `blockdev_scan` in `src/commands/org.solibre.init/tests/fakes/` and the
  early-boot step tests that use it.
- The entries of `docs/specs/filesystem-hierarchy/design.md` this change
  makes untrue, starting with `blockdev.h` under Init edges, with a change
  log row, so that design stays true.

**Out of scope:**

- The findings' first option, a `blockdev_dir` function.
- `efivars_dir` and `efi_vars_dir`, which cleanliness-reviewer 4 also
  names, the shared `PATH_BYTES` (cleanliness-reviewer 1) and every other
  finding.
- Which block devices are scanned, skipped or reported (filesystem-hierarchy
  R24), and every other boot message.

## Definitions

- **Block devices folder:** `/virtual/kernel/class/block`, the sysfs
  folder `blockdev_scan` lists: `SOLIBRE_PATH_VIRTUAL_KERNEL` followed by
  `/class/block`.
- **Scan failure:** a non-zero return from `blockdev_scan`: `-E2BIG`, or
  the negative errno of listing the block devices folder.
- **Old spec:** `docs/specs/filesystem-hierarchy/spec.md`.

## Requirements

### The scan names its folder

- **R1:** `blockdev_scan` takes two more arguments, `char *failed` and
  `size_t size`, the buffer for the path it failed on and its size in
  bytes, as in Interfaces.
- **R2:** On a scan failure, `blockdev_scan` writes the block devices
  folder to `failed`, NUL-terminated and cut to `size - 1` bytes when it
  doesn't fit, as `rootfs_delete_below` does. With `size` 0 it writes
  nothing. Acceptance: with a 64-byte buffer and the folder missing, it
  returns `-ENOENT` and `failed` holds `/virtual/kernel/class/block`.
- **R3:** When `blockdev_scan` returns 0, it leaves `failed` unchanged.
  Acceptance: a scan of a readable block devices folder that returns 0
  leaves a 64-byte buffer filled with `x` unchanged.
- **R4:** `blockdev_scan` returns the same values as before for the same
  devices: 0, `-E2BIG` when more than `cap` partitions remain, or the
  listing's negative errno, and still skips the devices the old spec's
  R24 says it skips. Acceptance: `make check`'s smoke test passes, which
  needs the scan to find the main partition, and a scan of a folder
  holding more than `cap` partitions returns `-E2BIG`.
- **R5:** The block devices folder's path is a constant of init's build,
  so no scan fails because that path is too long.

### The step prints what the scan names

- **R6:** On a scan failure, `scan_partitions` fails the boot with the
  old spec's R32 text `cannot read <path>: <strerror>`, where `<path>` is
  exactly what `blockdev_scan` wrote to `failed`, through a buffer that
  holds the whole block devices folder. It builds no path of its own for
  the message, and has no `path too long` branch for the scan.
  Acceptance: a fake scan that fails with `-EIO` and names
  `/fake/class/block` gives `cannot read /fake/class/block: Input/output
  error`.
- **R7:** The step tests that assert the scan's failure text keep their
  exact messages, with the fake naming the block devices folder:
  `cannot read /virtual/kernel/class/block: Input/output error` for a
  first scan failing with `-EIO`, the same for a later scan after one
  100 ms wait, and `cannot read /virtual/kernel/class/block: Argument list
  too long` for `-E2BIG`.

### The folder's name stays in the edge

- **R8:** No file under `src/` or `tests/`, nor the `Makefile`, contains
  `BLOCKDEV_NAME`. In `src/commands/org.solibre.init/` and
  `src/commands/org.solibre.init/tests/fakes/`, no file but `sys/blockdev.c` contains
  the text `class/block`.
- **R9:** The fake `blockdev_scan` has the real one's signature, and on a
  scripted scan failure writes a scripted path to `failed` the way R2
  says, from a scripted field like `fake.delete_failed`. On success it
  leaves `failed` unchanged.

## Interfaces

```c
/**
 * blockdev_scan() - Read every block device's uevent file.
 * ...
 * @failed: Receives the path it failed on.
 * @size: Size of @failed in bytes.
 */
int blockdev_scan(struct part *v, size_t cap, size_t *n, char *failed,
		  size_t size);
```

The boot failure text is unchanged: `init: error: cannot read
/virtual/kernel/class/block: <strerror>`.

## Quality requirements

- **Q1:** Every text the early-boot stage can print is the same as before
  the change, apart from `path too long: class/block`, which no boot could
  print (R5). `make check`, with its smoke test, passes.
- **Q2:** The init's existing gates pass unchanged: compiler warnings as
  errors, the linters, lizard's limits, the `nm -u` rule on `steps/` and
  the gcovr branch coverage floor, without lowering any limit or floor.

## Constraints

- C99, in the style of the existing `sys/` and `steps/` code: kernel-doc
  comments on headers, negative errnos, no printing in `sys/` except
  `console` and `pid1`.
- The steps reach Linux only through `sys/` (filesystem-hierarchy design,
  Programs), so the fake edges stay link-compatible with the real ones.
- Never modify `vendor/*/*/src`.

## Assumptions

- Unattended decision: `failed` and `size` go last in `blockdev_scan`'s
  arguments, in the order `rootfs_delete_below` uses. Not chosen: putting
  them first, or returning a struct with the errno and the path.
- Unattended decision: `failed` names the block devices folder for every
  scan failure, including `-E2BIG`, because that is the path R32's message
  names today. Not chosen: naming a device's `uevent` file, which R24
  skips rather than fails on.
- Unattended decision: the unreachable `path too long: class/block` text
  is dropped rather than kept (R5), because the task removes the step's
  branch for it and the path is fixed when init is built. Not chosen:
  having the edge return `-ENAMETOOLONG` for it and the step print `path
  too long: class/block` from that errno.
- Unattended decision: `failed` is written only on a scan failure (R3),
  matching `rootfs_delete_below`. Not chosen: always writing it, or
  clearing it on success.
- How a native test of R2 to R4 reaches a missing or populated block
  devices folder, such as building `sys/blockdev.c` for the test with
  another `SOLIBRE_PATH_VIRTUAL_KERNEL`, is left to the design, which must
  give the scan such a test seam.

## Open questions

None.

## Change log

| Date | Ids | Change | Why |
| --- | --- | --- | --- |
| 2026-11-10 | Interfaces | `blockdev.h` exports `BLOCKDEV_NAMES_MAX`, the entries a scan can hold, so the limit test uses it instead of a copy. | User request: deferred review finding cleanliness-reviewer 8. |
| 2026-12-13 | Summary, Scope, R8 | Paths moved by source-layout. | source-layout R14. |
