# Design: lint-test-caches

## Kind of software

Build and gate tooling: Bash and POSIX sh scripts, the Makefile, the
Dockerfile, and `tools/store` in Python. The architecture README's page
alone applies, with the project's existing components (the gate, Instance,
the store) as they are. No new component is added; three gain an
interface.

## Approach

**Clean results by the store's unit records (R1 to R7).** A source's lint
key becomes the hash of its **inputs key** and today's settings: its
path, its arguments, any `--config` file's content, clang-tidy's version
and `--dump-config`'s output. The inputs key is `H(root key, digest)`
for the source's preprocessing command, `clang++-18 -E -CC <args>
<source>`, through the unit records (ADR 0012). The root key covers the
command, the working folder, the root and the image's id. The digest is
the one the walk of the record chain computed and matched, or a new
record's: the content of every path inside the checkout that the
preprocessing read, or looked for and didn't find. It is never the key
of the record where the chain ended. A record key is a place in a chain,
and after a trim the same place can hold another state. So the inputs
key is the same exactly when R2 and R3 say the inputs are, with the
image standing for everything outside the checkout. A new `tools/store` command finds the
record that matches the tree without preprocessing, and on a miss traces
the preprocessing once and records it. `tidy-cached.sh` asks it for the
key. When no record can be made (the recorder fails), it falls back to
today's key over the preprocessed text, which is also compared by
content. The size-and-time records (`files/`) and `TIDY_READ` go, so
every run reads the cache (R1). Clean results stay in `tidy-cache/`,
under the new keys, with the owner lists as today (R7). The old keys
leave the cache as each owner's next full lint replaces its list.
Decision record 0013 (draft beside this file) records the choice.

**Pass records without build stamps (R8 to R13).** A pass key is already
the program's store key, which is content-based (objects by their
preprocessed text, libraries a link names by their content), plus the
test data sum and the image's id. What reran every program on a
`Makefile` edit is `$(OBJ)/stamps/*` in the test data. Those stamps are
build keys that hold recipe text. They go from `LIST_TEST_DATA`. The
shared libraries a program loads are those its link names with `-l`,
whose content the program key already holds, but for the native libc++,
which `-stdlib=libc++` and the compiler's config file give the link:
`TEST_CXX_LINK` names it with `-L` and `-lc++` too (R26). `TEST_ALL` goes from the
Makefile and from `scripts/check`, so a full run takes records as a
commit run does (R8, R9).

**Shell lint (R14, R15).** `shell_lint_files` becomes a closure over
"sources" as R14 defines it: the changed shell files, then every shell
file that sources one of them or a path deleted since `HEAD`, repeated
until nothing is added. `shell_lint` passes `-x`.

**The image (R16 to R20)** is edited as the spec lists, in one commit, so
the image is rebuilt once.

Alternatives not chosen:

- **A content fast path over the line markers' files**, replacing today's
  size-and-time check with hashes. It can't see a header added where none
  was found (R3), which the unit records already cover.
- **Clean results as store entries,** trimmed by the store: against ADR
  0006 and the glossary, which keep `tidy-cache/` outside the entries
  (spec R7).
- **A unit record's key over relative paths only,** so that any working
  folder matches. Every step sees its tree at `/os` (the step sandbox's
  `check_tree`), so the working folder and root are the same in every
  checkout, copy and worktree as they are.
- **Each program's own test data:** the spec keeps one set (Assumptions).
- **The sources rule in a Python tool:** it replaces a Bash function of
  the same size and kind in `scripts/check`. Its tests would be the only
  reason for a new component and its boundary rules.

## Components

### Store (`tools/store`), extended

- **Job:** as today, plus finding or making a command's inputs key.
- **Depends on:** as today (the inputs recorder through
  `tools.inputtrace.library`).
- **Interface:** `unit_records.inputs_key(store, command, root, image,
  env, values) -> str | None`. It walks the command's chain as `find`
  does, without the object lookup. On a match it returns `H(root key,
  matched digest)`. On a miss it runs `traced_preprocess` and `record`,
  then returns `H(root key, the new record's digest)`; the hash is a new
  `key.py` function, `inputs_key(root, digest)`. It returns `None` when
  tracing fails (`UnknownInputs`). The command line gains `inputs --image
  <id> --root <dir> -- <command>`, which prints the key and exits 0, or
  prints `store: no inputs key: <reason>` on stderr and exits 3 when there
  is none. A usage error exits 2, as the other commands do.
- **Entry points:** `python -m tools.store` and the package, as today
  (`store-entry`).

### clang-tidy runner (`scripts/tidy-cached.sh`)

- **Job:** lint one source unless a clean result holds its key (R1 to R4,
  R6).
- **Depends on:** clang-tidy, clang++, `python -m tools.store inputs`.
- **Interface:** `tidy-cached.sh <source> [<compiler argument>]...`, as
  today. Environment: `TIDY_CACHE`, `TIDY_USED`, and the new `STORE` and
  `SOLIBRE_IMAGE_ID`. When either of the last two is empty, it uses the
  preprocessed-text key. `TIDY_READ` goes. The key is
  `sha256(inputs key or preprocessed text, settings)`. A clean result is
  written as today: the key file made whole by rename, then the key
  appended to `TIDY_USED`.
- **Entry points:** the script, run by `scripts/check`'s
  `cxx_lint_group`.

### Gate (`scripts/check`)

- **Job:** as today, with:
  - `cxx_lint_group`: no `tidy_read`. It passes `STORE` and the run's
    image id, and runs `xargs -P "$(nproc)"` as today (R5).
  - `unit_tests`: no `TEST_ALL` (R8).
  - `shell_lint_files`: R14's closure. `sourced_paths <file>` prints the
    paths a file sources by R14's rule. `deleted_files` gives the
    deleted paths.
  - `shell_lint`: `shellcheck -x` (R15).
  - The opening comment (R22).
- **Depends on:** Instance, as today.
- **Interface:** `scripts/check`'s command line, unchanged.
- **Entry points:** `scripts/check`, and its functions for
  `scripts/tidy-one`, `scripts/test-one` and `scripts/check-file`, which
  source it, as today.

### Test rules (Makefile)

- **Job:** as today, less `$(OBJ)/stamps/*` in `LIST_TEST_DATA` and its
  comment's "native libraries' stamps", and less `TEST_ALL` in `coverage`
  and `to_run` (R8 to R12).
- **Entry points:** `make _test`, `_c-tests`, as today.

### Dev image and Instance

- `Dockerfile`: the `kcov` stage, the kcov-libraries `RUN` and its
  comment, `COPY --from=kcov`, `bats=` in the first `apt-get`, and the
  two `COPY` lines of `sandbox-tests` (R16, R17). A pin the archive no
  longer serves is set from `scripts/apt-pin-versions` (R20).
- `docker/requirements.txt`: R18's seven packages and the header
  comment's "mutmut".
- `docker/step-sandbox/`: `tests/` and `sandbox-tests` go; `mutmut` and
  `coverage` leave `KINDS` (R19).
- Instance (`scripts/lib/instance/internal/`): `kinds.bash` loses the
  `mutmut` and `coverage` cases; `holds.bash` and `runs.bash` lose the
  `coverage` folder; `lifecycle.bash` loses `_INSTANCE_SANDBOX_TESTS` and
  `instance::sandbox_tests` goes (R17, R19).
- `scripts/instance`: the `sandbox-tests` verb, usage word and opening
  comment line go (R17).
- `.editorconfig`: `[coverage/**]` and its comment (R19).

## Boundary types

- **Inputs key:** 64 hex digits on stdout of `tools.store inputs`,
  `H(root key, digest)`, never a record's key. Nothing else crosses from
  the store to the runner.
- **Clean result:** an empty file `tidy-cache/<key>`, and the key in an
  owner list, as today.

## Flows

- **A lint (R1 to R6):** `cxx_lint` → `cxx_lint_group` → per source, in
  parallel, `tidy-cached.sh`. It computes the settings, then asks `tools.store
  inputs` for the inputs key. On exit 3 it preprocesses and uses the
  text. With the key it checks `tidy-cache/<key>`: a hit appends to
  `TIDY_USED` and ends, and a miss runs clang-tidy and remembers a clean
  run. A trace happens only on a unit-record miss, once per state of a
  source's inputs.
- **Tests (R8 to R13):** `unit_tests` → `make _test` → `to_run` lists the
  programs with no pass record under the new data sum, in every mode.
- **Shell lint (R14, R15):** changed files ∩ shell files, plus the
  closure, → `shellcheck -x`. A full run gives every shell file.
- **The first run after the task:** the image's id changes, so every unit
  record, pass record and clean result misses once (spec Assumptions).

## State and concurrency

- Unit records: the store's, written once by `tools/store`, staged and
  published whole (ADR 0006). Two lints tracing the same source at once
  both publish, and the second finds the key taken, as compiles do today
  (R6).
- `tidy-cache/`: as shared-tidy-cache R3; the runner writes nothing but
  key files and the owner run list.
- Shell lint keeps its state in function locals.

## Errors

- `tools.store inputs` exit 3 is a fallback, never a failure. Any other
  non-zero status (2, or a crash) also falls back, with its stderr passed
  through, and the runner prints `tidy-cached: no inputs key for
  <source> (store exit <n>); keyed on the preprocessed text` on stdout,
  which `cxx_lint_group` shows. The lint never fails or is skipped for
  the store's sake (R6), and a store that keeps crashing shows in every
  run's output.
- Every other error is as today: a check's output shows when it fails.

## Dependencies

None new. The image loses kcov, bats and mutmut with its seven packages
(R16 to R18). No new guide applies.

## Testing

- **Store:** pytest in `tools/store/tests/` (`Covers: lint-test-caches R<n>`)
  for `inputs_key` and the `inputs` command. Cases: a record trimmed
  from the chain's start, then the tree changed, gives a key different
  from the old state's; the same state traced again after a trim gives
  the same key; a hit with no tracing;
  a changed header; a header added where one was looked for; a changed
  argument; a touched file with unchanged content; an unreadable record;
  a trace failure giving exit 3. They use the existing unit-record test
  fakes for the recorder.
- **Native runtime:** `tools/store/tests/test_native_runtime_key.py` (R26).
- **Scripts, Makefile and image:** no bats test (spec Assumptions). R1 to
  R5, R8 to R15 and R16 to R20 are checked by their acceptance at the
  finish, each one run once in the checkout's instance and recorded in
  the finish report. Examples: two full runs; a touched tree; R10's
  edits; R15's three commits; `pip check`; `git ls-files '*.bats'`;
  `scripts/instance sandbox-tests`.
- **Q1 to Q3:** measured once at the finish, from the time lines of the
  runs the spec names.

## Traceability

| Id | Components |
| --- | --- |
| R1 | clang-tidy runner, Gate (`cxx_lint_group`) |
| R2 | Store (`inputs_key`), clang-tidy runner |
| R3 | Store (`inputs_key`), clang-tidy runner |
| R4 | clang-tidy runner |
| R5 | Gate (`cxx_lint_group`) |
| R6 | Store, clang-tidy runner |
| R7 | clang-tidy runner, `tidy-cache-owners.sh` (as today) |
| R8 | Gate (`unit_tests`), Test rules |
| R9 | Test rules (`coverage`) |
| R10 | Test rules, Store (program keys, as today) |
| R11 | Test rules |
| R12 | Test rules |
| R13 | Test rules (as today) |
| R14 | Gate (`shell_lint_files`) |
| R15 | Gate (`shell_lint`) |
| R16 | Dev image |
| R17 | Dev image, Instance, `scripts/instance` |
| R18 | Dev image (`requirements.txt`) |
| R19 | Instance, step sandbox, `.editorconfig` |
| R20 | Dev image |
| R21 | README |
| R22 | Gate, `scripts/tidy-one` (comments) |
| R23 | `docs/README.md` |
| R24 | Earlier specs' `Now:` lines and change logs |
| R25 | `scripts/audit` (`disk_manifest`) |
| R26 | Makefile (`TEST_CXX_LINK`) |
| Q1 | clang-tidy runner, Store, Test rules |
| Q2 | clang-tidy runner, Gate (`shell_lint_files`) |
| Q3 | clang-tidy runner, Gate (`cxx_lint_group`) |

## Boundary rules

No new rule. These existing rules hold and cover the new code:

- `store-writes`: only `tools/store` writes the store's entries. The
  runner reaches unit records only through `python -m tools.store`, and
  writes only `tidy-cache/`, as today.
- `store-entry`: outside `tools/store`, code names only the package.
- `inputs-entry` (gate-speed-3, mutation-build-reuse): `tools/store`
  reaches the recorder only through `tools.inputtrace.library`.
- Outside each component, code and its tests use only its entry points.

## Open questions

- **(fact)** Why did follow-up 3's rules-bite step use about one core
  for 30 minutes? Did the copy's keys miss, from a different native
  prefix path in the preprocessed text, or a regenerated header? Or was
  the step's CPU limited? The design meets R5 and Q3 either way, since
  the unit-record key doesn't see times and `cxx_lint_group` asks for no
  processor limit. But if the cause is the run's CPU weight, Q3 needs a
  change to Instance's weights that this design doesn't include.

## Change log

| Date | Components | Change | Why |
| --- | --- | --- | --- |
| 2026-12-13 | R25, R26 | The audit's disk manifest diagnostics and the native libc++ in the C++ link. | Rebuild review 1. |
| 2026-12-13 | Testing | Paths moved by source-layout. | source-layout R14. |
