# Design: fuzz memory

## Kind of software

A script-sized command-line tool, the fuzz check's runner, plus a new
command of `tools/store` (itself a command-line tool) and changes to the
Makefile and `scripts/audit`. The command-line tools guide applies at the
size of a small tool: a pure core of plain functions, with the edges
(make, libFuzzer, the store's command line, the clock, the environment)
around it. The two-instances architecture holds as it is: the check is one
make step of the checkout instance, reached only through Instance, and the
store is written only by `tools/store` (ADRs 0006, 0007, 0009, 0010).

## Approach

The Makefile keeps one job for fuzzing: building the harnesses and listing
them. Everything the audit decided by running `_fuzz-<harness>` moves into
a new Python package, `tools/fuzzcheck`, which `scripts/audit`'s `fuzz`
runs as its one make step. The runner validates the settings, has make
list and build the harnesses, asks the store which have a pass record,
splits the time, runs libFuzzer over each, has the store merge each
explored harness's new inputs, records passes and prints the result lines.

A fuzz corpus lives as ADR 0010 says: `fuzz-corpus/<harness>` is a link to
one version folder, `fuzz-corpus/.versions/<harness>.<id>/`, and a merge
publishes a new version under a store lock per harness and moves the link
by one rename. Readers resolve the link once and read that version in
place; a superseded version stays an hour before a later merge removes it,
so no reader loses its files mid-run.

Unattended decisions:

- **The runner is Python, in `tools/`,** like the store and the other
  tools: the time split, the result lines and their precedence are rules
  that want unit tests, and `mull_score.py`'s pattern of logic in a Bash
  string inside the audit would leave them untested. Not chosen: Bash in
  `scripts/audit`; recipes in the Makefile, where today's run lives.
- **The store runs the merge command,** as it runs a target build's
  command into a stage: the runner gives it the harness and its fixed
  options, and the store adds `-merge=1` and the folders. Not chosen: the
  store handing out a stage for the runner to fill and publish, which
  would hold a store lock across two commands.
- **Versions behind a link,** since a folder can't be replaced by rename
  over a non-empty one, and `entries.replace_link` already swaps a link
  atomically. Not chosen: copying the corpus into each run's scratch
  folder (spec R10 reads it in place); deleting the old folder at once,
  under a reader.
- **One make step for the whole check,** as today's `_fuzz`; the runner
  calls make twice inside it (list, then build with `-k`), so one parse of
  the Makefile builds every harness.
- **The audit passes the commit** (`git rev-parse --short=12 HEAD`, on the
  host): a child worktree's `.git` names a folder the step can't see.

No new decision record: 0010, drafted with the spec, records the fuzz
corpora; the rest is easy to change.

## Components

### Makefile fuzz rules

- **Job:** define, build and list the harnesses; nothing runs them.
- **Depends on:** the store's `compile` and `link`, as today.
- **Interface:** `FUZZ_HARNESSES`, the harness names in today's `_fuzz`
  order, the one list both goals use. `_fuzz-programs` builds every
  harness; for each one whose link succeeds it appends its name, one a
  line, to the file `FUZZ_BUILT` names (run with `-k`, a failed harness
  leaves no line). `_print-fuzz-harnesses` prints, one a line in
  `FUZZ_HARNESSES` order, `<harness> <program> <key file> <seed corpus
  folder>`. `_fuzz`, each `_fuzz-<harness>` run recipe and `FUZZ_TIME`
  go.
- **Entry points:** the two goals above.

### Fuzz runner (`tools/fuzzcheck`)

- **Job:** the fuzz check, from its settings to its result lines and exit
  status.
- **Depends on:** the Makefile's two goals, libFuzzer's command line, and
  the store's command line (`python -m tools.store`), each through one
  edge module; never a module of `tools/store`. The store edge also spells
  `-merge=1`'s command, with the fuzzer edge's `RUN_OPTIONS`.
- **Interface:** `python -m tools.fuzzcheck --store <dir> --commit
  <hash>`, run from `/os`, reading `FUZZ_ALL`, `FUZZ_BUDGET` and
  `FUZZ_TIME` from its environment. Result lines to stdout, in order;
  each failed harness's captured libFuzzer output to stderr after them;
  make's build output and the store merges' output go to stderr as they
  run. When make or the store cannot be run, one `fuzz: <reason>` line on
  stderr, no result lines and exit 1. Exit 0 when every harness passed, 1 when any failed, 2 on a
  settings error (its message on stderr, before make runs).
  - `core` (pure): `parse_settings(env) -> Settings` (raises
    `SettingsError`); `iso_week(date) -> str`; `pass_texts(build_key,
    seed_names, week) -> list[str]`; `seconds(settings, explored) -> int`;
    `outcome(...) -> Outcome`, taking the facts of a run as keywords, with
    spec Interfaces' precedence; `result_line(harness, outcome) -> str`;
    `records_pass(outcome, seconds) -> bool`; the types `Settings`,
    `Outcome` and `Kind` (its six kinds); the constants `RUN_OPTIONS`
    (`("-timeout=10",)`), `MIN_PASS_SECONDS` (60, also R5's floor) and
    `DEFAULT_BUDGET` (600).
  - `check` (command): `run_check(settings, week, commit, harnesses,
    built, edges) -> list[Result]`, the flow (flows 3 to 7): choosing,
    timing, emptying each finds folder, running, merging after every
    explored run, recording, and going on after a failed harness. It
    touches nothing itself: `edges` is a small `Edges` protocol, owned
    here, of the calls it makes (`pass_key(harness, week)`,
    `passed_commit(key)`, `record_pass(key, commit)`, `corpus(name)`,
    `count_inputs(folders)`, `empty_finds(name)`, `explore(harness,
    seconds, folders, finds)`, `replay(harness, folders, finds)`,
    `merge(harness, inputs)`), which the edge modules implement. `check`
    also owns the types the edges exchange with it: `Harness`, `Run`,
    `Merge` and `Result`, whose `Outcome` is `core`'s, with its line and
    its log path.
  - `make` (edge): `harnesses() -> list[Harness]`, `build(list_file) ->
    set[str]`; its failures are a `MakeError`.
  - `fuzzer` (edge): `empty_finds(name) -> Path` (empties and returns
    `build/fuzz-finds/<name>/`), `explore(harness, seconds, folders,
    finds) -> Run` and `replay(harness, folders, finds) -> Run`; it picks
    each run's scratch log and returns its path in the `Run`.
  - `store` (edge): `pass_key(harness, week) -> str` (reads the key file
    and the seed names, has `core.pass_texts` word them and the store's
    `records key` hash them), `passed_commit(key) -> str | None`,
    `record_pass(key, commit)`, `corpus(name) -> Path | None`,
    `merge(harness, inputs) -> Merge`, where the merge command is the
    harness's program with its fixed options.
  - `__main__`: reads the environment and the clock, parses the
    settings, lists and builds through `make`, builds the edges, calls
    `run_check`, prints the lines and the failed logs, and exits.
- **Entry points:** `python -m tools.fuzzcheck`; its tests also import
  `tools.fuzzcheck.core`, `tools.fuzzcheck.check` and the edge modules
  they test.

### Store fuzz corpora (`tools/store`, new module `corpora.py`)

- **Job:** keep each harness's fuzz corpus: its current version, merges
  into it and their clean-up (spec R9, R11 to R13).
- **Depends on:** `entries` (`locked`, `staged`, `publish_at`,
  `replace_link`, `discard`).
- **Interface:** two commands on the store's command line:
  - `fuzz path <harness>`: prints the current version's folder, resolved,
    or nothing when the harness has none.
  - `fuzz merge <harness> --inputs <dir> -- <command>`, with the cap
    (`CAP_BYTES`, 16 MiB, spec R12) a constant of `corpora`:
    under the lock `fuzz-<harness>`, copies the current version into a
    stage, runs `<command> -merge=1 <stage> <dir>` (skipped when `<dir>` is
    empty), and when the stage is over the cap runs `<command> -merge=1
    <second stage> <stage>` and keeps the second; publishes the stage as a
    new version, moves the link to it (a relative target, so it resolves
    under any mount), marks the old version's time, and discards each of
    this harness's versions that is not current and was marked over an
    hour ago, or is unmarked (published but never linked, by a killed
    merge) and whose folder is over an hour old. The
    command's output goes to stderr; stdout gets one line, `added <k>
    inputs <n> over <0|1>`. A failed command, copy or publish publishes
    nothing and exits 1 with `store: could not merge <harness>'s corpus:
    <reason>`.
- **Entry points:** the store's command line, as for every other store
  command.

### Audit fuzz check (`scripts/audit`'s `fuzz`)

- **Job:** run the runner as one make step.
- **Depends on:** Instance (`instance::step make`).
- **Interface:** `fuzz()`, called by `check 'fuzz' fuzz`. It passes each of
  `FUZZ_ALL`, `FUZZ_BUDGET` and `FUZZ_TIME` that is set by `--env` (spec
  R8), and the commit, and appends the runner's stdout to `RESULTS`.
- **Entry points:** `fuzz`.

### Documents

- **Job:** spec R19 to R21: the README, `docs/README.md`'s decision line,
  and the change log rows of the seven specs.

## Boundary types

- **Harness** (make to runner): name, program path, key file path, seed
  corpus folder; parsed from `_print-fuzz-harnesses`' lines in `make`, the
  only module that knows their form.
- **Settings:** `explore_all: bool`, `budget: int`, `time: int | None`;
  made only by `parse_settings` from the environment's strings.
- **Run** (`fuzzer` to `check`): exit status, the name of the find file
  saved (a `crash-`, `timeout-`, `leak-` or `oom-` file in the finds
  folder) or none, the path of the captured output, and for an explored
  run the scratch folder holding the inputs it added (the merge's inputs).
- **Merge** (`store` to `check`): inputs added, whether the corpus is over
  the cap, or the store's error message; parsed from `fuzz merge`'s stdout
  and status in `store`. `check` counts the inputs itself, through
  `count_inputs`, after the merge.
- **Outcome:** one of not built, find, failed with no input saved, corpus
  not kept, explored, replayed, with the numbers its line needs.

## Flows

1. **Settings** (R7, R8): `__main__` reads the three variables, which the
   audit passed in; `parse_settings` fails with the spec's message and
   exit 2 before make runs.
2. **List and build** (R16, R22): `make.harnesses()`, then `make.build()`
   with `-k` into a scratch list file; a harness missing from it is not
   built.
Flows 3 to 7 are `check.run_check`'s, through its `Edges`; `__main__`
reads the week once and passes it in.

3. **Choose** (R1, R2, R3): for each built harness
   the pass key is `records key` of `pass_texts` (the build key from its
   key file, `RUN_OPTIONS`, the week, each seed file's name) and each seed
   file's bytes; `records file <key> commit` gives the commit when it
   passed. With `FUZZ_ALL` or no record, it is explored.
4. **Time** (R5, R6): `seconds(settings, number explored)`, the same for
   each explored harness.
5. **Run** (R10, R15): in `FUZZ_HARNESSES` order, the runner empties
   `build/fuzz-finds/<harness>/`, resolves `store.corpus`, and runs
   libFuzzer over an empty scratch folder first, then the seed corpus, then
   the version folder when there is one, with `RUN_OPTIONS` and
   `-artifact_prefix=build/fuzz-finds/<harness>/`: explore with
   `-max_total_time=<seconds>`, replay with `-runs=0`. Output goes to a
   scratch log.
6. **Merge** (R11 to R14): after an explored run, whatever it ended in,
   `store.merge` with the scratch folder as inputs and the command
   `<program> -timeout=10 -artifact_prefix=<scratch>/merge-`, so nothing
   the merge saves reaches `build/fuzz-finds/`.
7. **Outcome and record** (R3, R4, R18): `outcome` picks the line by the
   spec's precedence; `<n>` is the seed corpus's files plus the version's
   (after the merge for an explored harness). When `records_pass` holds,
   `records pass --key <key> --file <scratch>/commit`.
8. **Report** (R17): `__main__` prints the `Result`s' lines to stdout in
   order, then each failed harness's log to stderr, and exits 1 if any
   failed.

## State and concurrency

- **Fuzz corpora:** owned by `tools/store`'s `corpora`. A merge holds the
  store lock `fuzz-<harness>` from copying the current version to moving
  the link, so concurrent merges of one harness run one after the other,
  each from the last's result (R13). Readers take no lock: they resolve
  the link once and read that version, which stays at least an hour after
  it is superseded. A killed merge leaves its stage in the store's
  `stage/`, which the trim removes after a day, or an unlinked, unmarked
  version, which the next merge of that harness removes once its folder
  is an hour old.
- **Pass records:** the store's records, written once (shared-store).
- **Finds:** `build/fuzz-finds/<harness>/`, owned by the runner, emptied
  before its harness runs.
- **Scratch:** a temporary folder of the step, removed when the runner
  ends (the step's `/tmp`).
- Harnesses run one at a time; the check is one process.

## Errors

- `core` raises `SettingsError` with the spec's message; `__main__` prints
  it as `fuzz: <message>` and exits 2.
- Edges return failures as values (`Run`'s status, `Merge`'s error, a
  missing build line); none raises past the runner, so one harness's
  failure never stops the others (R16). An edge that can't run its tool at
  all (no `make`, no store) raises, and `__main__` prints `fuzz: <reason>`
  and exits 1.
- `tools/store` reports as every store command does: `store: <message>`
  and its status.
- The audit shows what `check` shows: the result lines always, the step's
  output on failure.

## Dependencies

None new: libFuzzer and the sanitizers as built today, Python 3's
standard library, and `tools/store`.

## Testing

- **`core`:** pytest unit tests with plain values: every setting's valid
  and invalid values, the week at year ends, the seconds table of R5, the
  precedence of every pair of outcomes, each result line and the suffix,
  when a pass is recorded.
- **`check`:** pytest unit tests of `run_check` with a fake `Edges` that
  records its calls and returns set results: every harness runs after one
  fails or didn't build (R16, R22); a merge follows every explored run,
  a find included, and never a replay (R11); no record when the corpus
  wasn't kept, the run was under 60 s or replayed (R3, R4, R14); each
  finds folder emptied before its harness runs (R15); the order kept.
- **`corpora`:** pytest against a store in a temporary folder, with a
  small Python merge command that copies its later folder's new files into
  its first and can fail, crash or hang on demand: add-only merge, the
  minimisation over the cap (the test sets `CAP_BYTES` small), the link
  moving, an hour-old superseded version removed and a newer one kept, an
  hour-old never-linked version removed, a failed command leaving the old
  version, two merges at once both kept (two processes).
- **`fuzzer` and the whole runner:** a pytest marked `subprocess` that
  compiles a tiny harness with the dev image's `clang++
  -fsanitize=fuzzer,address` (crashing on an input starting `BUG`) and
  runs the runner with a fake make listing over it and a temporary store:
  an explore that adds inputs, a replay that writes nothing to either
  folder, a find saved under `build/fuzz-finds/`, a crash during a merge
  that fails nothing.
- **`make`, `store` edges:** pytest with fake listings and fake store
  outputs, through the functions above.
- **Makefile:** `tests/scripts/fuzz.bats`'s dry runs: `_fuzz-programs`
  builds every harness, `_print-fuzz-harnesses` prints them in order, and
  no recipe runs a harness.
- **Audit:** the audit's bats tests: `fuzz` passes each set variable and
  only those, and the commit.
- **Q1, Q2:** the builder's audit runs: a second audit with nothing
  changed shows every harness replayed and the check's seconds; the
  store's `fuzz-corpus/` versions measured after it.
- `tools/fuzzcheck/tests` joins the gate's pytest list and coverage sources, as
  `tools/store/tests` is.

## Traceability

| Id | Components |
| --- | --- |
| R1 | Fuzz runner (check, store) |
| R2 | Fuzz runner (core `pass_texts`, store `pass_key`), Makefile (key file) |
| R3 | Fuzz runner (check, core `records_pass`, store), Audit (commit) |
| R4 | Fuzz runner (check, core `outcome`) |
| R5 | Fuzz runner (core `seconds`) |
| R6 | Fuzz runner (core) |
| R7 | Fuzz runner (core `parse_settings`, `__main__`) |
| R8 | Audit fuzz check |
| R9 | Store fuzz corpora |
| R10 | Fuzz runner (fuzzer), Store fuzz corpora (`fuzz path`) |
| R11 | Store fuzz corpora (`fuzz merge`), Fuzz runner (check, merge command) |
| R12 | Store fuzz corpora (`CAP_BYTES`), Fuzz runner (core line suffix) |
| R13 | Store fuzz corpora |
| R14 | Fuzz runner (check, store edge, core), Store fuzz corpora |
| R15 | Fuzz runner (check, fuzzer, finds folder) |
| R16 | Makefile (`_fuzz-programs`, `FUZZ_HARNESSES`), Fuzz runner (check) |
| R17 | Fuzz runner (check `Result` logs, `__main__`) |
| R18 | Fuzz runner (core `result_line`) |
| R19 | Documents |
| R20 | Documents |
| R21 | Documents |
| R22 | Fuzz runner (make edge, check, core), Makefile |
| Q1 | Fuzz runner (replay), Store fuzz corpora (cap) |
| Q2 | Store fuzz corpora |

## Boundary rules

Each is a `scripts/check-lines.sh` rule run by `scripts/check`, with a
breach in `scripts/breaches/` that `bin/rules-bite` proves bites.

- **`fuzz-core-pure`** (new): `tools/fuzzcheck/core.py` imports only
  `__future__`, `collections.abc`, `dataclasses`, `datetime` (for its
  types), `enum` and `typing`, so it reads no environment, clock, file or
  process. Breach: an `import os` in it.
- **`fuzz-check-pure`** (new): `tools/fuzzcheck/check.py` imports only
  what `fuzz-core-pure` allows, `pathlib` (for the `Path` type) and
  `tools.fuzzcheck.core`, never an edge module, so the flow reaches the
  world only through the `Edges` it is given. Breach: an `import
  subprocess` in it, and one of `tools.fuzzcheck.store`.
- **`fuzz-entry`** (new): outside `tools/fuzzcheck/` and its tests, no
  line names one of its modules (`tools[./]fuzzcheck[./][A-Za-z_]`); the
  audit runs `python -m tools.fuzzcheck`. Breach: the audit importing
  `tools.fuzzcheck.core`.
- **`store-entry`** and **`store-writes`** keep their meaning and now
  cover `tools/fuzzcheck`: it reaches the store only by `python -m
  tools.store`, with the folder its `--store` names, and never spells
  `/store` or writes under it.
- **`fuzz-run`** (new): only `tools/fuzzcheck/` and its tests spell
  `-max_total_time`, `-runs=0` or `-merge=1` outside comments, but
  `tools/store/corpora.py` (`-merge=1`), so no Makefile recipe or script
  runs a harness. Breach: today's `_fuzz-<harness>` recipe.
- Outside each component, code and the component's tests use only its
  entry points.

## Change log

| Date | Components | Change | Why |
| --- | --- | --- | --- |
| 2026-12-05 | Fuzz runner (`check`, `__main__`), Flows, Testing, Traceability, Boundary rules | The flow moves from `__main__` into `check.run_check`, which takes its edges as an `Edges` protocol and is unit-tested with a fake; `__main__` only reads, wires, prints and exits; new rule `fuzz-check-pure` | architecture-reviewer 1, design round 1 |
| 2026-12-05 | Store fuzz corpora, State and concurrency, Testing | A merge also discards a never-linked, unmarked version once its folder is an hour old | architecture-reviewer 2, design round 1 |
| 2026-12-05 | Fuzz runner (`fuzzer`, entry points), Boundary types | `empty_finds` belongs to the `fuzzer` edge; tests may import `check`; `Run` and `Merge` go to `check` | architecture-reviewer 1, design round 2 |
| 2026-12-05 | Store fuzz corpora, Fuzz runner (core), Traceability | The 16 MiB cap is `corpora`'s constant `CAP_BYTES`; `fuzz merge` loses `--cap-bytes` and the core its `CAP_BYTES` | architecture-reviewer 3, design round 1 |
| 2026-12-06 | Fuzz runner (`core`, `check`, edges), Boundary types | The design's interfaces match the built `check` and `core`: `Edges`' calls and the types `check` owns (`Harness`, `Run`, `Merge`, `Result`); `count_inputs` is an edge; `Run` carries the explored run's scratch folder and no log argument; `Merge` has no total; `outcome` takes keyword facts | build 2 differences, builder |
| 2026-12-06 | Fuzz runner (interface, depends on) | Make's and the merges' output stream to stderr as they run; a make or store failure is one `fuzz:` line with exit 1; the store edge spells the merge's libFuzzer options | architecture-reviewer 1, 2, spec-reviewer 1, 4 (rebuild 1) |
| 2026-12-13 | Testing | Paths moved by source-layout. | source-layout R14. |
