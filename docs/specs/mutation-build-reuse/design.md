# Design: mutation-build-reuse

## Kind of software

Build and test tooling: the audit's Bash (`scripts/audit`), the Makefile's
test program rules, and the Python store tool (`tools/store`), which gains
a module that uses the inputs recorder (`tools/inputtrace`) through a new
library entry point.
The general architecture page applies: scripts kept as functions with their
I/O at the edges, and pure key functions (`tools/store/key.py`) behind the
store's file-system edge. The store's command line keeps the
command-line tools guide's conventions: data alone on stdout, 0 on success,
2 for a usage error. Nothing under `src/` changes.

## Approach

A unit's object is found today only after preprocessing it, because its
key hashes the preprocessed text. This design adds **unit records**
(ADR 0012, `GLOSSARY.md`): store entries that find the object from what
the unit's preprocessing read, so an unchanged unit isn't preprocessed.
Two places use them:

- **The plan:** once a check, before any program is mutated, one step
  prints every program's build commands from the Makefile and asks the
  store, in one process, which programs it can assemble from records alone.
  For each one, every unit's record matches, each object is in the store,
  and the program entry that the store's own link key names is in the
  store. Such a program is a reused build (R1). Its mutation step only
  links `${obj}/${program}` to that entry, with no make run at all.
- **A build:** every other program is built by make as today, with the
  store's `compile` in record mode. A unit whose record matches is found
  without `-E`. Any other unit is preprocessed once under the recorder,
  which writes its record. So a changed program preprocesses only the
  units whose inputs changed, and records them for the next audit (R8).

A record is keyed on the unit's compile command, the working folder, the
checkout root (`/os`), the image id, and the values, or absence, of the
environment variables Clang's driver and preprocessor read: `CPATH`,
`C_INCLUDE_PATH`, `CPLUS_INCLUDE_PATH`, `OBJC_INCLUDE_PATH`,
`OBJCPLUS_INCLUDE_PATH`, `CCC_OVERRIDE_OPTIONS`, `COMPILER_PATH` and
`SOURCE_DATE_EPOCH`. The list is `unit_records.PREPROCESSOR_ENV`. It holds the recorder's input lines
for the paths inside the root: content for each file read, presence for
each failed lookup, the listing for each folder read. It also holds their
digest. The image id stands for everything outside the checkout: the
compiler, the plugin, `mull-runner`, and the system and Clang headers. When
the digest no longer matches, the next record is under
`child(key, current digest)`, so entries are never rewritten (ADR 0006).
A unit object record, keyed on a unit record and the program's key text
(`TEST_CC_KEY`), names the object key (R6). The object key, the program
key and the programs' bytes stay as today's (R5).

**The flagged fact is settled by design, not research.** The design
doesn't rely on `-MD`. `-MMD` leaves out system headers, and neither
`-MD` nor `-MMD` names a path the compile looked for and didn't find, so
R4 can't be met from them. The recorder traces those lookups exactly. The
syscalls Clang's header search uses (`openat`, `newfstatat`, `statx`,
`faccessat`, `readlinkat`) are all in its tables
(`tools/inputtrace/syscalls_*.py`). Whatever else the Mull plugin reads
while compiling, beyond the preprocessed text, the object key accounts for
exactly as it does today. Unit records only replace the step that produces
the preprocessed text.

Alternatives considered:

- **`-MD` header lists plus listings of the include folders.** Not chosen:
  it misses `__has_include` and `..` lookups, and macro includes such as
  FreeType's (R4).
- **Keep each program's work folder and trust make's times.** Not chosen:
  it breaks R3 and the user's Q3.
- **Records per program only.** Not chosen: any change would trace every
  unit of the program, about 5 to 7 times a plain `-E` (the measured
  recorder overhead), which makes a slightly changed tree slower than today.
- **Unit records only, with make run per program.** Not chosen: make's
  start and one Python start per unit cost roughly 1 to 12 s a program,
  past Q2.
- **Keep the preprocessed text.** Not chosen: several MB a unit.
- **Seccomp-filtered tracing.** Left to the recorder idea; it would only
  make building a record cheaper.

**Risk:** making a record traces `-E`.
- **What's measured:** the recorder slowed the programs' own runs 1.1 to
  5.4 times (`.vibes/ideas/inputs-recorder-seccomp-tracer.md`). Building
  was about 1,100 s of the 2,242 s baseline, almost all of it `-E` with
  store hits.
- **Bound:** a trace happens once per distinct unit command, which is a
  kind's source with one compiler. Today an audit preprocesses each unit
  once per program of its kind, so the traced units are at most today's
  preprocessed ones.
- **Worst case:** the first audit after an image change misses every
  record and traces each distinct unit command once. The estimate is about
  5.4 times the `-E` time of the distinct units, not of the ~1,100 s,
  which counts a kind's units once for every program of the kind.
  - With an assumed average of about four programs a kind, the distinct
    units' `-E` time is about 275 s, so tracing costs about 1,500 s run
    serially. The build's make runs with `-j` (see Audit), so on four
    processors it takes about 400 s of wall time, once, against today's
    1,100 s every audit.
  - The 5.4 is the recorder's worst ratio on program runs, not one
    measured on Clang's `-E`.
  - A header many units include costs the same, but for those units only.
- **At the finish:** the number of distinct unit commands, against units
  summed over programs, and that first audit's time are measured and
  reported.

Unit records are `units` entries, which the size trim removes least
recently used first, as it does objects.

## Components

### Audit's mutation check (`scripts/audit`)

- **Job:** as before; it now plans the builds, passes each program's plan
  to its step, and reports reuse (R12, R13).
- **Depends on:** Instance (`instance::step`, `instance::image_id`,
  `instance::empty`), `python -m tools.store`, the Makefile goals below.
- **Interface:**
  - `MULL_KEY`: a shell function, as text, that both step scripts begin
    with. `mull_key <source> <work> <tools text>` writes
    `<work>/mull.yml` and prints `TEST_CC_KEY` from the same bytes as
    today (R5). `<tools text>` is `mull-runner --version` and the plugin's
    `sha256sum`, computed once by the caller.
  - `PLAN_BUILDS`, a step script of kind `mutation`, takes the image id,
    `MULL_CC` and `MULL_CXX`, and then program and source pairs. It writes
    each program's key to a keys file. For each compiler group (`MULL_CC` for programs whose
    source isn't `.cc`, `MULL_CXX` for the rest, with `TEST_CC` and
    `TEST_CXX` both set to it, as the step sets them), it runs
    `make -s _print-test-builds`. It then runs `store plan` and prints its
    lines, `<program> <program key>` or `<program> -`. Its keys and builds
    files go in a `mktemp -d` folder in the step's own `/tmp`, which the
    sandbox gives each step and drops with it. Nothing is written to the
    work volume or under `build/obj/tests/` (two-instances R26,
    shared-store R25).
  - `plan_builds`, called by `mutate_c_programs` after `limit_programs`
    and timed as `planning builds`, fills the associative array `planned`.
    When its step fails, it prints `could not plan the builds; building
    every program` on stderr, and every program is built (R9).
  - `run_programs`, which the `udev tests as display`, `device folder
    tests` and `process helper tests` checks use, first runs `make -s
    _c-test-programs PRUNE_BEFORE_BUILD= TEST_PROGRAMS=<its programs>` in
    a make step, and returns its failure before any program runs (R16).
  - `MULL_PROGRAM` gains two last arguments: the image id and the planned
    program key, or `-`. With a key, it runs `store take`. On success it
    prints `reused` first on stdout and R12's line on stderr. On failure,
    or with `-`, it prints `built` first and runs today's make call with
    `UNIT_RECORDS_IMAGE=<image id>` and `-j` set to Mull's worker count:
    the step's processors, capped at 4. Units are independent, and the
    store's per-object lock already guards two compiles of the same
    object. The rest of the script is unchanged.
  - `mutate_program` strips the first line, counts `built` in the
    caller's `built`, failed steps included, and passes `planned[program]`.
    `mutate_c_programs` appends R13's line before the `inputs unknown:`
    lines.
- **Entry points:** `scripts/audit` itself. Its tests drive these
  functions with stubbed `instance::step`, as `audit.bats` does today.

### Test program rules (`Makefile`)

- **Job:** to give the plan the same commands the build runs, and to turn
  on record mode for the audit's units.
- **Depends on:** `STORE_TOOL`.
- **Interface:**
  - `test_unit_command` (kind, source, key file) and `test_program_link`
    (program): the functions that the unit rule and the program link
    rule now call, and that `_print-test-builds` prints. Each is defined
    once.
  - In the unit rule, when `UNIT_RECORDS_IMAGE` is set, store `compile`
    also gets `--image '$(UNIT_RECORDS_IMAGE)' --root $(CURDIR)`. Only the
    mutation step sets it, so the gate is unchanged.
  - `_print-test-builds` first makes what the units and runs of
    `TEST_PROGRAMS` need: `_references`, the protogen headers and the
    `test_deps` of their kinds (R7). It marks the native builds' stamps
    used with `$(mark_stamps_used)`, as `_c-test-programs` does (R10).
    It then prints, for each program, the words `program <name>`, `unit
    <key file> <n> <n words>` for each unit, and `link <n> <n words>`,
    each in a `printf '%s\0'` in a recipe line of its own (a program's
    units have more words than one shell command holds). The shell splits
    and unquotes them as the rules' recipes do.
- **Entry points:** the goals `_c-test-programs` and `_print-test-builds`.

### Unit records (`tools/store/unit_records.py`)

- **Job:** to find, make and record unit records and unit object records.
- **Depends on:** `key`, `entries`, and the recorder's library entry
  point, `tools.inputtrace.library`, alone.
- **Interface:**
  - `find(store, unit: UnitCommand, root, image, env, key_text, values:
    library.Values) ->
    Found`. It follows the chain from the root key. `Found` holds the
    matching record's key or `None`, the key where the chain ended, and
    the object key when a unit object record names one whose entry
    exists. It marks used each entry it reads (R10). A record it can't
    read, or a path whose value can't be read, ends the chain as a miss
    (R9).
  - `traced_preprocess(compiler, args, root, env) -> Traced`. It runs
    `-E -o <file>` through `library.trace_inputs`, with a 300 s limit, the
    file in a `tempfile` folder in the step's `/tmp`, removed after. It
    returns the preprocessed bytes and the inputs, and raises
    `library.UnknownInputs`.
  - `record(store, at_key, inputs, values)` and `record_object(store,
    record_key, key_text, object_key)`. Each stages one entry and
    publishes it. When the key is already taken, the existing entry stays.
  - Record files: `inputs` (gzip of the lines `<access>\t<path>`, the
    paths as the compiler named them, so a link in a folder is resolved
    at each walk) and `digest`; a unit object record's file is `object`.
- **Entry points:** none outside the store. It is an internal module of
  `tools/store`, whose entry point stays `python -m tools.store`
  (`store-entry`). Its tests import it, as the store's tests import its
  other modules.

### Store compile (`tools/store/units.py`)

- **Job:** as before; with an image and a root, it runs in record mode.
- **Interface:** `compile_unit(..., image: str | None, root: Path | None)`.
  In record mode it calls `find` first:
  - An object found: write the key file and `.entry.d`, and run no
    compiler. No `.d` is written; the mutation work folder starts empty
    anyway.
  - A record matched with no object: preprocess and compile as today, then
    `record_object`.
  - No record: `traced_preprocess`, compile as today, then `record` at the
    chain's end and, only when that record is new, `record_object`. When
    the trace fails, it prints
    `store: no unit record for <unit>: <reason>` on stderr, preprocesses
    untraced and records nothing.

### Plan and take (`tools/store/plans.py`)

- **Job:** to decide which programs are reused, and to put a reused one in
  place.
- **Depends on:** `unit_records`, `programs`, `entries`.
- **Interface:**
  - `plan(store, root, image, keys: Mapping[str, str], builds: Iterable[
    ProgramBuild]) -> list[tuple[str, str | None]]`. A program gets its
    key only when every unit has an object and the key from
    `programs.link_key` names an entry.
  - `take(store, program_key, exe) -> bool`. It links `exe` to the
    program entry's `program`, makes its parent folders, and marks the
    entry and its objects used (`programs.mark_used`, moved from
    `records`). It returns `False` when the entry is gone. For each
    program it reuses, `plan` marks the library entries that `link_key`
    resolved, so a reused build marks everything a build would (R10).
- **Entry points:** the CLI commands `plan --image <id> --root <dir>
  --keys <file> --builds <file>` and `take --program-key <key> --exe
  <file>`, which exits 1 with `store: no program <key>` when the entry is
  gone. `compile` gains `[--image <id> --root <dir>]`; both must be given,
  or neither.

### Store programs, keys and trim

- `programs.link_key(store, command, object_keys: Mapping[Path, str], *,
  archive=False, key_text=()) -> LinkKey`: the key `link_program` computes,
  with the libraries resolved by the same rules, and the keys of the
  program entries that key files in the command name (`LinkKey.libraries`),
  which `plan` marks used. Both link and plan call it, so the plan finds
  exactly the entry a link would. `programs.mark_used(store, program_key)`
  moves there from `records`.
- `key.py` gains `unit_record_key(args, cwd, root, image, env)`, where
  `env` is the `PREPROCESSOR_ENV` names with their values or absence,
  taken from the compile's own environment by `units` and from the plan
  step's by `plans`,
  `unit_record_child_key(key, digest)` and `unit_object_key(record_key,
  texts)`, each under a kind tag of its own, so none can equal any other
  key.
- `units` joins `trim.KINDS` and `entries.entry_path`'s kinds. The size
  trim treats it as it treats objects. The records policy (gate-speed-3
  R33, R34) is unchanged.

### Inputs recorder (`tools/inputtrace`)

- **Job:** as before; it now also offers its tracing as a library.
- **Interface:** a new module, `tools/inputtrace/library.py`, the
  recorder's second entry point beside `python -m tools.inputtrace`:
  - `trace_inputs(argv, root, env, limit_seconds) -> list[Input]`. It runs
    the command under the recorder and returns its inputs inside the root,
    by the same rules as the command line. It raises `UnknownInputs(reason)`
    when the run exits other than 0, times out or can't be traced.
  - `Values`: a cache of each input's value, by access and path.
  - `input_lines(inputs, values) -> list[str]`: the digest's lines, as
    `digest.lines` makes them, with each value read once per cache.
  - `Input` and `Access`, re-exported, and `CannotReadError`, which
    `input_lines` raises when a value can't be read.
- **Entry points:** `python -m tools.inputtrace` and
  `tools.inputtrace.library`. `trace`, `inputs`, `digest`, `syscalls` and
  `cli` stay unchanged and private to the package.

## Boundary types

- **Build description,** from the Makefile to `store plan`: the
  NUL-separated words above, parsed once in `plans` into `ProgramBuild`
  (`name`, a list of `UnitCommand(key_file, argv)`, and `link_argv`).
  Each argv is exactly what store `compile` and `link` receive in the
  build.
- **Keys file:** lines `<program> <TEST_CC_KEY>`.
- **Plan output,** from the store to the audit: lines `<program> <key>` or
  `<program> -`.
- **Inputs,** from the recorder to the store: `library.Input`, turned into
  text only by `library.input_lines`, inside `unit_records`.

## Flows

- **Unchanged tree (R1, R5, R10, Q1, Q2):** `plan_builds`, then each
  `PLAN_BUILDS` make run (prerequisites, descriptions), then `store plan`,
  which finds every unit and program entry. Each program's step runs
  `store take` and prints `reused`, then the recorder and the pass lookup
  run as today.
- **Changed tree (R2, R3, R4, R6, R8):** `store plan` misses the programs
  whose units' digests or commands changed. Their steps print `built` and
  run make. Store `compile` finds the unchanged units and traces the
  changed ones, writing their records. A failed compile or link writes no
  unit object record and no program entry, so the next plan misses again.
- **Entry gone (R9):** `take` returns 1, and the step builds.
- **Concurrent audits (R11):** entries are published by rename, so a
  reader sees a whole entry or none. The second writer's entry is left
  unpublished.

## State and concurrency

The store owns every record. Records are immutable, and none is changed
after publishing. The `Values` cache lives in one process. The plan
assumes the checkout doesn't change during the audit, as the recorder's
pass key already does. The compile's existing per-object lock is the only
lock.

## Errors

The store's command line prints `store: <message>` and exits 2 for usage,
and `take` exits 1. Anything else that goes wrong in a lookup becomes a
miss, which means a build, never a failed check (R9). `scripts/audit`
turns a failed plan step into R9's stderr line. A failed build fails the
program as today.

## Dependencies

None new. The image's Python, Clang 18 and Mull, and the existing
`tools/inputtrace`.

## Testing

- **`tools/inputtrace/tests/test_library.py`:**
  - `trace_inputs` returns the same inputs, and `input_lines` the same
    lines, as the command line's digest for the same run;
  - `UnknownInputs` on a failing exit, a timeout and an untraceable run;
  - `Values` reads each value once.
- **`tools/store/tests/test_unit_records.py`,** through `unit_records` only, with
  a real `cc -E` on a temporary tree, as `tools/inputtrace/tests` traces real
  processes:
  - a miss when one `PREPROCESSOR_ENV` variable is set;
  - a match after an unchanged tree;
  - a miss after a content change, including with the file's time set
    back (R3);
  - a miss after a header is added earlier on `-I` (R4), and after a file
    that `__has_include` probed appears (R4);
  - the chain's child keys;
  - an unreadable path is a miss.
- **`tools/store/tests/test_plans.py`:**
  - the plan reuses only when every unit and the program entry are found;
  - `link_key` equals the key `link_program` writes;
  - `take` links and marks, and `plan` marks the libraries of what it
    reuses;
  - `take` reports a trimmed entry.
- **`tools/store/tests/test_units.py`:** record mode's three cases, a trace
  failure, and the gate's mode unchanged.
- **`tests/scripts/make_test_builds.bats`:** for a C and a C++ program,
  the argv `_print-test-builds` prints equals what a stub `STORE_TOOL`
  receives from `_c-test-programs`, `UNIT_RECORDS_IMAGE` adds the two
  options, and `_print-test-builds` marks the stamps.
- **`tests/scripts/check_lines.bats`:**
  - `inputs-entry` finds `from tools.inputtrace import trace` in any file,
    `unit_records.py` included;
  - it lets through `from tools.inputtrace import library` in
    `unit_records.py` only, and finds that line in any other file; `inputs-leaf` finds a store
  import in the recorder.
- **`tests/scripts/audit.bats`:**
  - R12's and R13's lines and their place;
  - counting failed builds and R9's fallbacks;
  - a failed plan;
  - the step's arguments.
- **Measurements at the finish:** two audits of one tree after this task
  for Q1 and Q2, and the Risk's counts and first-audit time. R1's and R2's acceptance runs on real audits, as the
  spec's acceptance states.

## Traceability

| Id | Components |
| --- | --- |
| R1 | Audit (`plan_builds`, `MULL_PROGRAM`), Plan and take, Unit records, Test program rules (`_print-test-builds`) |
| R2 | Unit records (digest, root key), Plan and take (`link_key`), Test program rules (descriptions) |
| R3 | Unit records (content digests) |
| R4 | Unit records (traced failed lookups) |
| R5 | Store compile (object key unchanged), Store programs (`link_key`), Audit (`MULL_KEY`) |
| R6 | Store keys (`unit_object_key`), Audit (`MULL_KEY`) |
| R7 | Test program rules (`_print-test-builds` prerequisites), Audit |
| R8 | Store compile (record after success), Unit records (staged publish) |
| R9 | Plan and take (`take`), Unit records (miss on error), Audit (fallbacks) |
| R10 | Unit records (`find` marks), Plan and take (`take` marks; `plan` marks libraries), Test program rules (`_print-test-builds` marks stamps) |
| R11 | Unit records and Plan and take (publish by rename) |
| R12 | Audit (`MULL_PROGRAM`) |
| R13 | Audit (`mutate_program`, `mutate_c_programs`) |
| R14 | README, `GLOSSARY.md` (Unit record and Store, both already updated) |
| R15 | `docs/README.md` (Specs list; Decisions gains ADR 0012), gate-speed-3 spec (`Now:` lines, change log row), gate-speed-3 design (the recorder's entry points and `inputs-entry` rule name `tools.inputtrace.library`, with a change log row `Now: mutation-build-reuse (design, Inputs recorder, Boundary rules)`) |
| R16 | Audit (`run_programs`) |
| Q1 | Audit, Plan and take; measurements |
| Q2 | Audit, Plan and take; measurements |

## Boundary rules

- Only `scripts/audit` (by `python -m tools.inputtrace`), the recorder's
  own tests, and one line of `tools/store/unit_records.py` use the
  recorder. `check-lines.sh inputs-entry` keeps its file list and
  exclusions. Its pattern also finds the package form,
  `(from|import)[[:space:]]+tools[.]inputtrace([[:space:]]|$)`, which it
  missed before. That tightens the rule for every file. Its
  `rule_allowed` gains one allowance, for
  `tools/store/unit_records.py` only, matching only the line
  `from tools.inputtrace import library`. Any other import of the
  recorder, in that file or any other, `tools/store/tests/` included, is still
  found. A breach patch, `scripts/breaches/inputs-library.patch`, adds
  `from tools.inputtrace import trace` to `unit_records.py`, and the rule
  must find it. Now: mutation-scope (design, Boundary rules): the
  recorder's text is in `scripts/mutation-steps.sh`, sourced only by
  `scripts/audit`, and `scripts/mutation` reaches it through
  `scripts/audit`; the rule leaves out `scripts/mutation-steps.sh` in
  place of `scripts/audit`, which is checked again.
- The recorder never imports the store. A new rule, `inputs-leaf`, finds
  `tools[./]store` in `tools/inputtrace/`, with a breach patch
  `scripts/breaches/inputs-leaf.patch`.
- `tools/store/key.py` stays pure (`store-key-pure`, unchanged). Outside
  `tools/store/`, only `python -m tools.store` is used (`store-entry`,
  unchanged).
- The unit rule, the link rule and `_print-test-builds` build their
  commands only from `test_unit_command` and `test_program_link`.
  `make_test_builds.bats` fails when they disagree.
- Outside each component, code and its tests use only its entry points.

## Change log

| Date | Components | Change | Why |
| --- | --- | --- | --- |
| 2026-12-12 | Inputs recorder | The library also exports `CannotReadError`, which `input_lines` raises when a value can't be read | Batch 2 found the list of library names omitted it |
| 2026-12-12 | Store programs | `link_key` returns a `LinkKey` (the key and the library entries' keys) and takes the link's `archive` and `key_text` | Batch 3: `plan` must mark the libraries `link_key` resolved (R10), and `link_program` passes both |
| 2026-12-12 | Unit records, Store compile | A record's `inputs` keep the paths as the compiler named them, and `record_object` follows only a `record` that was new | bug-reviewer 1, 2 (rebuild-1): resolved paths hid a moved link; a record another writer published first may hold another tree's digest |
| 2026-12-12 | Audit | `PLAN_BUILDS` takes `MULL_CC` and `MULL_CXX` after the image id; `MULL_PROGRAM`'s reuse branch relies on the plan step's make having made the reference images | architecture-reviewer 1, 4 and spec-reviewer 4 (rebuild-1): the step needs both compilers for the keys and the makes, and the design gave its interface wrong |
| 2026-12-12 | Test program rules | `_print-test-builds` prints each program's name, each unit and its link in a recipe line of its own, not the program in one | The first audit: a program's one line was over 131072 bytes, which a shell cannot take, so the plan step failed and every program was built |
| 2026-12-12 | Audit | `run_programs` makes its programs again in a make step first (R16) | The first audit: the gate's program links named entries a trim had removed; spec-reviewer 1 (rebuild-3) |
| 2026-12-12 | Boundary rules | Now: mutation-scope (design, Boundary rules): the `inputs-entry` rule leaves out `scripts/mutation-steps.sh`, which holds the recorder's text, in place of `scripts/audit` | mutation-scope R23 |
| 2026-12-13 | Testing, Boundary rules | Paths moved by source-layout. | source-layout R14. |
