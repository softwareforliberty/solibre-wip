# Design: fuzz-explore

## Kind of software

A change to the fuzz check's runner, `tools/fuzzcheck`, a small
command-line tool built as a pure core with edges (fuzz-memory's design),
and one line of the Makefile's fuzz rules. The command-line tools guide
applies at that size, and the two-instances architecture holds as it is.

## Approach

The Makefile's harness listing gains each harness's header lists and pin
files. The runner's make edge carries them in `Harness`; the store edge,
which words and hashes the pass key today, reads the header lists, has
the core parse them and pick the checkout files, and hashes those files'
and the pin files' bytes under their relative paths in place of the build
key, with the seed corpus, options and week as before. When a header
list, a file it names or a pin file can't be read,
the store edge words the key from the build key, as today (spec R4).
`check` is unchanged: it still asks its edges for a pass key.

Alternatives, recorded in the spec's Assumptions: the store's unit
records (keyed on the image's id); the preprocessed text (holds the
system headers); a trace of the paths looked for (the cost of tracing).
No decision record: the pass key's wording is easy to change, as old
records only go unused and expire.

## Components

### Makefile fuzz rules

- **Job:** as before; the listing adds the header lists and pin files
  (spec Interfaces).
- **Interface:** `fuzz_program` takes a sixth argument, the pin files of
  the vendor libraries the harness links, kept as `$(1)_PINS`:
  `fuzz_text_layout` and `fuzz_text_area` pass `$(NATIVE_UNICODE_PINS)`,
  a new variable beside `NATIVE_UNICODE_LIBS` holding `$(call
  pin_of,$(LIBUNIBREAK_SRC)) $(call pin_of,$(SHEENBIDI_SRC))`, so the
  libraries and their pins are named in one place; the others pass
  nothing. `_print-fuzz-harnesses` prints `<harness> <program> <key
  file> <seed corpus folder>` then, for each of `$(1)_UNITS` in order, its
  header list (the key file's name with `.key` made `.d`, the path
  `unit_compile` passes as `--deps`), then, when `$(1)_PINS` isn't empty,
  `--` and the pin files.
- **Entry points:** `_fuzz-programs`, `_print-fuzz-harnesses`.

### Fuzz runner (`tools/fuzzcheck`)

- **Job:** as before; its pass key covers the harness's sources (R1 to
  R4).
- **Depends on:** as before.
- **Interface,** the changes only:
  - `core` (pure):
    - `source_paths(header_lists: Sequence[str], root: str) -> list[str]`:
      every prerequisite of every rule in the header lists' texts, in
      make's syntax as Clang writes it (backslash-newline continuations,
      `\ ` for a space, `$$` for `$`), kept when it is a checkout file of
      `root` (spec Definitions), named relative to `root` with `.` and `..`
      resolved lexically, without repeats, sorted. Raises
      `HeaderListError` (a `FuzzCheckError`) for a text with no rule.
    - `source_texts(paths, pins) -> list[str]`: `source <path>` for each
      path, then `pin <path>` for each pin file, and
      `build_texts(build_key) -> list[str]`: `[f"build {build_key}"]`.
    - `pass_texts(basis, seed_names, week)`: `basis` (from either of the
      two above) first, then `options` and `week` as today, then the
      seed names sorted.
  - `check`: `Harness` gains `header_lists: tuple[Path, ...]` and
    `pins: tuple[Path, ...]`.
  - `make` (edge): `_harness` takes at least one header list after the
    four fields, then optionally `--` and at least one pin file; any
    other line is the `MakeError` `not a harness: '<line>'`, as today.
  - `store` (edge): `pass_key(harness, week)` reads each header list,
    calls `source_paths` with the working folder as `root`, and passes
    `records key` the texts of `pass_texts(source_texts(paths, pins),
    ...)` with one `--file` for each source and pin file, in the same
    order, then each seed file. On an `OSError` or a `UnicodeDecodeError`
    reading a header list, a `HeaderListError`, or a source or pin file
    that isn't a readable file, it uses `build_texts` of the key file and
    no source or pin files instead (R4).
- **Entry points:** as before: `python -m tools.fuzzcheck`; its tests
  import `core`, `check` and the edge modules.

### Documents

- **Job:** spec R5, R6: fuzz-memory's R2 `Now:` line and change log row,
  the README's fuzz bullet, `docs/README.md`'s Specs line.

## Boundary types

- **Harness** (make to runner): adds the header list and pin file paths,
  parsed from
  the listing in `make`, the one module that knows its form.
- **Header list text** (store edge to core): the file's text as read;
  `core` alone knows the dependency format, and returns plain relative
  path strings.

## Flows

1. **List** (Interfaces): `make.harnesses()` parses each line into a
   `Harness` with its header lists.
2. **Choose** (R1 to R4): for each built harness, `run_check` asks
   `edges.pass_key`; the store edge reads the header lists, `core` gives
   the sorted checkout paths, the store's `records key` hashes the texts
   and the sources' and seeds' bytes. The rest of the check is unchanged:
   no record or `FUZZ_ALL` explores, else the harness replays its current
   build.

## State and concurrency

No new state. Header lists are written by make's compile of each unit in
the checkout's build tree, before the fuzz check reads them in the same
step. A header list stays as its unit's last compile left it; make
compiles a unit again whenever its source or a header its list names
changes, so the list read is that of the build replayed. Neither a
shadowing header outside the folders the unit's rule lists nor a
`Makefile`-only flag change makes make compile the unit again (its rule
depends on the source, the listed headers and `NATIVE_CXX_DEPS`, not the
`Makefile`), so the replayed build is the one a fresh explore would fuzz,
and leaving them out of the key loses no coverage beyond today's.

## Errors

A header list problem is a value the store edge handles (R4), never a
check failure. Every other error is as before: `records key` failing
raises `StoreToolError`, and `__main__` prints `fuzz: <reason>`.

## Dependencies

None new. Fuzz units keep compiling without the store's record mode,
whose hits write no header list; a later change to that needs R4's
fallback or this design revisited.

## Testing

- **`core`:** pytest with plain strings: a Clang header list with
  continuations and `-MP`'s empty rules; escaped spaces and `$$`; paths
  with `./` and `..`; an absolute path under and outside `root`; a `..`
  path leaving the checkout; repeats across lists; no rule raises;
  `pass_texts` with each basis, the order fixed.
- **`make` edge:** pytest with fake listings: a line with several header
  lists, one with `--` and pin files, a line of four fields, an empty
  `--` and a `--` before any header list refused.
- **`store` edge:** pytest with a fake store runner and header lists,
  sources and pin files in a temporary folder: the texts and `--file`s
  passed; the same key for two checkouts in different folders (R3); a key
  that changes with a source's bytes, a pin file's, a new unit, or a
  seed, and doesn't with a path outside the checkout (R1, R2); each R4
  case falling back to the build key.
- **Makefile listing:** by hand: `make -s _print-fuzz-harnesses` in the
  instance names an existing header list for each unit of every harness,
  and the two pin files for `fuzz_text_layout` and `fuzz_text_area` only.
- **Q1:** pytest of the store edge with the real `records key` (through
  `run_store_command`): one harness's key is equal across two key files
  of different content, and differs after one source's bytes change. By
  hand, once, in the instance's make step after `_fuzz-programs`: compute
  `fuzz_icon`'s pass key with the store edge's `pass_key` over the real
  listing; again with a `Harness` whose key file is a scratch copy holding
  another key (equal); and again with a comment appended to
  `src/libraries/org.solibre.toolkit/tests/fuzz/fuzz_icon.cc` and the harness rebuilt
  (different), the edit undone after. No image change and no timing.
- R5, R6: read in review.

## Traceability

| Id | Components |
| --- | --- |
| R1 | Fuzz runner (core `source_paths`, `source_texts`, `pass_texts`; make edge; store `pass_key`), Makefile listing (`$(1)_PINS`, `NATIVE_UNICODE_PINS`) |
| R2 | Fuzz runner (core `source_paths`) |
| R3 | Fuzz runner (core relative paths) |
| R4 | Fuzz runner (store `pass_key`, core `build_texts`, `HeaderListError`) |
| R5 | Documents |
| R6 | Documents |
| Q1 | Fuzz runner (store `pass_key`, core), Makefile listing |

## Boundary rules

fuzz-memory's rules hold unchanged, each a `scripts/check-lines.sh` rule
with a breach that bites: `fuzz-core-pure`, `fuzz-check-pure`,
`fuzz-entry`, `store-entry`, `store-writes` and `fuzz-run`. No new rule.
The header list parsing and the lexical resolving of `.` and `..` live in
`core` within `fuzz-core-pure`'s imports, by splitting on `/`: never
`os`, `os.path`, `posixpath` or `pathlib`, and the rule isn't widened.

- Outside each component, code and the component's tests use only its
  entry points.

## Change log

| Date | Components | Change | Why |
| --- | --- | --- | --- |
| 2026-12-13 | Q1 | Paths moved by source-layout. | source-layout R14. |
