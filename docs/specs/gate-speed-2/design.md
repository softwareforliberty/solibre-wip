# Design: gate-speed-2

## Kind of software

Build and test tooling: the gate's Bash (`scripts/check`), one POSIX sh
script (`scripts/tidy-cached.sh`), their bats tests and documents. No
architecture guide but the general page applies: these are scripts, kept as
functions with the I/O at the edges. Nothing under `src/` changes.

## Approach

R12 to R15, R17, R18 and Q3 are deferred to a task of their own (see the
spec's change log), so the Cache (`tidy-cached.sh`) parts below, step 5 of
the Order of work and the Q3 measurement aren't built in this task; they
stay as approved, for that task to start from.

Each change goes in the one place that already owns the decision:

- **R1 to R4, R7:** a new table `STATIC_BATS` in `scripts/check`, beside
  `SLOW_BATS`, lists the static bats files; its comment gives each
  candidate's measured time and whether it joined (R1). `select_bats` reads
  it in a static run, so `main`, `bats_jobs` and `bats_in_parallel` run
  them as a commit run's (R2, R3). `runs_tests` becomes `runs_unit_tests`
  and guards only the `tests` check. A candidate over 30 s gives its
  qualifying tests to `tests/scripts/<stem>_quick.bats` (R7), a static bats
  file like any other.
- **R5:** `shell format` and `shell lint` take their files from
  `shfmt -f` over every file, which lists `.bats` files by extension. A new
  function, `gate_shell_files`, takes that list and the
  `src/commands/org.gnu.bash/profile` that `main` adds to it today out of `main`, so
  a test can pin both; if the spike finds a bats file it leaves out, it adds
  `files 'tests/*.bats'` explicitly.
- **R6:** `docs_pages` keeps its arguments; `main` gives it
  `changed_files` and a new `deleted_files`
  (`git -c core.quotePath=false diff --no-renames --name-only
  --diff-filter=D HEAD`, which shows a deletion staged or not, a header
  moved with `git mv` included, its path unquoted as `changed_files`
  prints them). `staged_files` goes.
- **R8 to R11:** measured first (see Testing). The left-out paths grow by
  what R10's new test names, and by what R9's savings justify, each with a
  guard; `select_bats` itself is unchanged, so R11 holds as gate-speed R3
  built it.
- **R12 to R14, R17, R18:** `tidy-cached.sh` reads the header filter out of
  `--dump-config`, keys the source on its filter selection instead, and
  rejects a filter that doesn't compile. The record of a clean source gains
  what it needs to work out the selection again without preprocessing: each
  file's system flag, whether the selection was exact, and the hash of the
  filter it was found clean with. The script stays POSIX sh, past the SH
  guide's 100 lines, because the spec's Constraints fix it, and because
  the logic the guide means, the YAML decoder and the Plain filter
  grammar, is each one awk program, so the sh stays glue; a heavier
  interpreter would start once per source even on the fast path, which
  otherwise runs only `stat`, `awk` and `sha256sum`.

Alternatives considered:

- **Selection from a `-MD` dependency file** instead of the line markers.
  Not chosen: it lists the second spellings of guard-skipped headers, which
  clang-tidy never matches (research/driver-name.md, pass 3), and carries
  no system flag.
- **Matching with awk's `~`.** Not chosen: `LC_ALL=C grep -E` is the
  matcher research/regex-validity.md compared with clang-tidy, filter by
  filter.
- **Probing every non-empty filter with `clang++-18 -Rpass=`.** Not
  chosen: every plain filter compiles, so only a non-plain one is probed.
- **Checking the filter once in `cxx_lint`** before the groups. Not
  chosen: the filter is per source (`--dump-config <source>`), and
  `tidy-cached.sh` already reads it. Each source prints R18's line, and
  `cxx_lint` keeps only the first copy.
- **Detecting `#line` from the line markers alone.** Not chosen: a GNU line
  marker with flag `1` writes a marker no different from a real include, and
  `#line N` with no name changes no marker.
- **Reporting GNU markers with `clang++-18 -E -Wgnu-line-marker
  -Wsystem-headers`** instead of scanning for them. Not chosen: it never
  reports `#line`, so the scan stays anyway, and its warnings go to stderr,
  which the key's preprocessed text keeps (Errors), where the project's
  warning flags would meet system-header noise.

## Components

### Gate (`scripts/check`)

- **Job:** as before; it now chooses the static bats files and gives the
  API docs check the deleted files too.
- **Depends on:** git, Docker, `container-name.sh`, `tidy-cached.sh`.
- **Interface:** `STATIC_BATS` (array of paths) and `SLOW_BATS`
  (pathspecs per file), read by `select_bats <bats file>...`, which in a
  static run prints the given files that are in `STATIC_BATS` and names
  none it leaves out; in other runs as gate-speed R3. `runs_unit_tests`
  succeeds outside a static run. `gate_shell_files <file>...` prints the
  shell files `shell format` checks: those `shfmt -f` finds among the
  given files, then `src/commands/org.gnu.bash/profile`. `deleted_files` prints the
  paths deleted since `HEAD`, staged or not, a moved file's old path
  included. `cxx_lint` passes its groups' output through a filter that
  drops every copy of the Cache's R18 line after the first.
- **Entry points:** all the script's functions and tables, as gate-speed
  has it, sourced by `scripts/check-file`, `scripts/test-one` and the
  tests; `main` when run. `check-file` and `test-one` use `set_names`,
  `dev`, `dev_obj`, `run_name`, `gate_test_folder`, `risky_functions`,
  `failed`, `CXX_FOLDERS`, `VENV` and `IMAGE`, and `test-one` sets
  `CONTAINER_TOOL`, which `run_name` reads; all keep their names and
  meaning.

### Cache (`scripts/tidy-cached.sh`)

- **Job:** run clang-tidy on one source unless a remembered clean result
  has the same key (gate-speed R2, as R12 to R14 and R17 change it), and
  fail on a filter clang-tidy's engine doesn't compile (R18).
- **Depends on:** `clang-tidy-18`, `clang++-18`, `sha256sum`, `stat`,
  `LC_ALL=C` `awk`, `grep -E` and `sort`, all in the build image.
- **Interface:** unchanged: `tidy-cached.sh <source> [<argument>]...`,
  `TIDY_CACHE`, `TIDY_READ`, `CLANG_TIDY`, `CLANG_CXX`. Status 0 clean,
  clang-tidy's own on a finding, 1 for R18, 2 for usage. R18's line is
  `header filter is not a valid regular expression: <filter>`, printed
  with one `printf` on stdout, where clang-tidy's findings go, so it
  travels with them through `cxx_lint`'s filter into the check's output;
  the usage error, a caller's mistake, stays on stderr. A filter holding a
  line break runs the message on over more lines; only its first line is
  R18's line, so the rest repeat per source, which is accepted.
- **Entry points:** the script, run by `cxx_lint_group` through `xargs`
  and by the tests. Its functions are private.

Its private steps, each a function:

1. **`header_filter`** reads `--dump-config`'s output once: the value from
   the line starting `HeaderFilterRegex:` to the line before the next
   top-level key or the document's `...` or `---` line, so a single-quoted
   value LLVM writes over two lines is read whole. It undoes the quoting
   as the spec's Header filter says: `''` to `'` in a single-quoted value;
   in a double-quoted one, the escapes LLVM's YAML writer emits (`\0 \a \b
   \t \n \v \f \r \e \" \\ \/ \N \_ \L \P \xHH \uHHHH \UHHHHHHHH`), as
   bytes, UTF-8 for `\u` and `\U`. No such line is the empty filter. The
   rest of the output, less those lines, is the **other options**. The
   decoded filter is carried with a sentinel character appended in awk and
   stripped after the command substitution, so a trailing line break
   survives into the probe and R18's line. A NUL, which no shell value or
   argument can carry, is found from its escape in a double-quoted value
   (`\0`, `\x00`, `\u0000`, `\U00000000`) while decoding, never as a byte:
   such a
   filter isn't probed, but is keyed by its printed value (R14) and linted,
   as clang-tidy would take it. Decided 2026-11-30: design open question 1
   taken as recommended, under the user's "go with your recommended
   answers"; the user was told and may override.
2. **`plain_filter`** decides the spec's Plain filter in one byte-wise awk
   pass: a depth count for groups, and what came last (branch start, atom,
   anchor or repetition) for `|`, `)`, the repetitions and the end.
3. **`filter_compiles`**, for a non-empty filter that isn't plain only:
   `"${CLANG_CXX}" -fsyntax-only "-Rpass=<filter>" -x c++ /dev/null`. On
   failure `main` prints `header filter is not a valid regular expression:
   <filter>` on stdout and exits 1 before preprocessing or linting (R18).
4. **`preprocess`** runs `"${CLANG_CXX}" -E -CC -D__clang_analyzer__ "$@"
   "<path>"`, the path being the source's, `./` dropped, joined to `$PWD`
   unless absolute (R17). The define comes before the arguments, as
   clang-tidy's predefine does, so an argument's `-U` still wins.
5. **`markers`** prints each name the line markers give, but `<...>` names,
   with `s` when every marker naming it has flag `3` and `u` otherwise.
6. **`exact`** fails, printing why, when a marker name holds `\`
   (`escape <name>`), or a file a marker names, system headers included,
   has a directive line (`<path>:<line>`). The scan first drops a UTF-8
   byte-order mark at the file's start, then joins each splice as clang
   does: a `\` followed by any spaces, tabs, `\v`, `\f` or `\r`, then the
   line's end. A **directive line** is then a line holding, at its start or
   after a `*/`, any whitespace and one-line `/*...*/` comments, then `#` or
   `%:`, then any whitespace and comments, then one of:
   - `line` not followed by a character that can continue a name;
   - a digit (a GNU line marker);
   - a `/*` the line doesn't close (a comment that carries the directive
     on to the next line).

   So no comment around the `#`, splice or byte-order mark hides a
   directive. Trigraphs aren't scanned for: every file is preprocessed
   under the sources' `-std=c++23` (Makefile:1607), which has none, so
   `??=` and `??/` are plain text to clang. The scan errs toward inexact: a
   match in a comment, a string or an `#if 0` block costs only R12's saving
   for that source, and the record says where it is.
7. **`selection_part`** prints the text that stands for the filter in the
   key: `filter` and the printed value, when the filter is empty, isn't
   plain or the selection isn't exact (R14); otherwise `selection` and the
   sorted names, less the source's own path and, unless the other options
   say `SystemHeaders: true`, the `s` ones, that `LC_ALL=C grep -E -e
   <filter>` selects.

## Boundary types

- **Settings text:** a format line `tidy-cached 2`, the source's path, the
  arguments, each `--config` file's contents, `--version`'s output and the
  other options. Its SHA-256 names the record. The format line keeps a
  record of the old layout from ever being read.
- **Key:** SHA-256 of the preprocessed text, the settings text and the
  selection part. An empty file of that name in `TIDY_CACHE` marks it clean.
- **Record** (`TIDY_CACHE/files/<settings hash>`), written to `.new` then
  moved, as now: line 1 the key; line 2 the SHA-256 of the filter's printed
  value and of the selection part; line 3 `exact`, or `inexact` and what
  `exact` printed (`inexact <path>:<line>` or `inexact escape <name>`), so
  `grep -r inexact` over `TIDY_CACHE/files` explains a slow run; then
  `<s|u> <size> <mtime> <path>` for each marker name.
- **`STATIC_BATS`:** a `readonly` Bash array of `tests/scripts/*.bats`
  paths, each with its measured time in the comment above it, then the
  candidates that didn't join, with theirs.

## Flows

- **Static run (R2, R3):** `main` builds the image, then
  `select_bats` prints the static bats files, and `background 'shell
  tests' bats_in_parallel` runs them, six at once, each in its container,
  while the foreground checks run. `runs_unit_tests` fails, so `tests`
  doesn't run. `finish_background` reports `shell tests` like any check.
  Commit and full runs choose and run as before, the static files among
  the rest.
- **One source through the cache (R12 to R15, R17, R18):**
  1. read the other options and the filter; R18 if it fails to compile;
  2. with `TIDY_READ` not 0, take the fast path when the record's key is
     marked clean, every file's size and time match, and either the
     filter's hash is the record's or the selection part worked out from
     the record's names, flags and exactness hashes to the record's: clean,
     with no preprocessing (R12);
  3. otherwise preprocess (R17), work out the selection part, and form the
     key; a key already marked clean is clean, and its record is rewritten;
  4. otherwise run clang-tidy; a clean result marks the key and writes the
     record. A full run (`TIDY_READ=0`) skips 2 and 3's reading, and
     still marks and records (R15).

  A `.clang-tidy` change that changes another option changes the settings
  hash, so no record is found and every source it is printed for is
  preprocessed and keyed anew (R13). One that changes only the filter
  re-lints a source only when its selection part changes (R12).
  Putting a filter back finds the earlier key still marked clean.

## State and concurrency

- `TIDY_CACHE` belongs to `tidy-cached.sh`; each run writes only its own
  source's record and key, as now. `xargs -P` runs one per processor.
- The static bats files run in their own containers beside the foreground
  checks, as a commit run's do; none writes the checkout.

## Errors

- R18's line goes to stdout with status 1 (the Cache's Interface), so
  `c++ lint` fails and shows it once, through `cxx_lint`'s filter.
- A preprocessing failure is kept in the preprocessed text, as now: its
  key differs, clang-tidy fails on the same source, and nothing is marked.
- `shell tests` in a static run fails as in a commit run: `==> shell tests
  failed:` and the bats output.

## Dependencies

None new.

## Testing

Every test runs in the build image. New tests name `Covers: gate-speed-2
R<n>`; tests already pinning a requirement gain the line.

| File | Tests |
| --- | --- |
| `check_mode.bats` | `runs_unit_tests` per mode (R2) |
| `check_bats_selection.bats` | a static run prints exactly the static files, whatever changed, and no other (R2); commit and full runs include each once (R3); R4's test, naming each file that is missing, outside `BATS_PATHSPEC` or slow; a `docker/` change runs every slow file (R11); each R9 guard for a path never copied, named or read |
| `check_changed_only.bats` | R5's acceptance: `gate_shell_files` lists every `tests/**/*.bats` and `src/commands/org.gnu.bash/profile`; a misformatted changed bats file fails `shfmt -d`, and one with `'$(date)'` is picked by `shell_lint_files` in a static run and fails ShellCheck with SC2016 |
| `check_cxx.bats` | two sources in two groups each print R18's line, through the copied `tidy-cached.sh` and stand-in tools: `c++ lint` fails and shows the line once (R18) |
| `docs.bats` | `deleted_files` and `changed_files` in a scratch repository: a header changed unstaged, a new one, one deleted unstaged, one `git rm`ed, and one `git mv`ed to a path `docs_pages` doesn't match each build the pages (R6) |
| `noop_stand_ins.bats` | R10: below |
| `tidy_cached.bats` | gate-speed R2's tests, with the stand-in compiler's markers; a table test of the Plain filter (below); a table test of `exact`'s directive lines: `#line 1`, `# 1 "x"`, `%:line`, `#/* c */line`, a spliced `#\`+`line`, a CRLF `#\`+`\r`+`line`, `#\ `+`line`, `#/*`+`*/line`, `/* c`+`*/ #line`, `/* c */ #line` and a byte-order mark then `#line 1` each keyed by text with record line 3 naming the file and line, and `#lineno`, `#include`, `# define` and `??=line` not (R14); `grep -n 'scripts/check'` and a `source` or `.` command find nothing in `tidy-cached.sh` (boundary rules) |
| `tidy_header_filter.bats` (new) | the real tools on a scratch tree with a one-check `.clang-tidy`, `CLANG_TIDY` and `CLANG_CXX` wrapped to count analyses and preprocessings: R12's two acceptance cases on the project's own filter; R13 (`Checks`); R14's four filters, an empty one, a `#line` in a header and a header whose name holds `\`, each re-linted on a filter change that keeps its selection; R17 (a header included only under `__clang_analyzer__`, and one beside the source selected by an anchored `^/`); R18's eleven failing and five passing filters, and `'it''s('` reported as `it's(`; a full run re-lints and records (R15) |
| `readme.bats` | R16's sentences in the README and the gate's opening comment, and the Specs list's order; R19's `Now:` lines and change log rows |
| `<stem>_quick.bats` | the moved tests, with their `Covers:` lines (R7) |

**The Plain filter table test:** through the command line with stand-in
tools, as `tidy_cached.bats` runs them. Each row lints a source once under
a plain filter that selects none of the stand-in compiler's headers, then
under the row's filter, which selects none of them either: a plain row
isn't re-linted (keyed by selection), any other is (keyed by text). One
row per clause of the spec's definition: plain are an ordinary character,
a byte from 0x80, each of the twelve escapes, `.`, `^`, `$`, a nested
group, a branch, and `*`, `+` and `?` after an ordinary character, an
escape, `.` and a group; not plain are 0x01 and 0x7F, each of `[`, `]`,
`{` and `}`, `a{,2}`, `\w`, a trailing `\`, `()`, `(`, `a)`, `a|`, `|a`,
`a||b`, `(|a)`, `*a`, `^*`, `$*`, `a**` and `a+?` (R14).

**R10's test:** it copies `src/` twice and runs the stand-ins on one,
`real`, as the existing test does. Each file of `src/` outside the
left-out paths that `real` lost or changed is a candidate. A candidate is
replaced whole when overwriting it in the other copy and running the
stand-ins leaves `diff -r` against `real` empty; the test names each such
file. All candidates are tried at once first, and one by one only when
that differs. `stand_in_shared` removes `src/services/org.solibre.display/protocol/*.kdl`,
so it should name those first.

### Measurements (`measurements.md`)

Every time is a measured time: three warm runs on the M4, the median, with
the date. Timing uses `/usr/bin/time -p`. Each container gets a name from
`container-name.sh` ending in this checkout's suffix.

- **Q1 baseline, first, at `b571c8dd`:** `scripts/check --static` with no
  change, after one run to warm it.
- **R1:** each candidate as
  `docker run --rm --network none -e PYTHONDONTWRITEBYTECODE=1
  -e BATS_SHARD=1/1 -v "$PWD:/os" -w /os <image> bats <file>`, the
  options `bats_file_jobs` gives a non-sharded file. The ones at most 30 s
  join; Q1 is then measured with them, and the slowest leave until it
  holds. R7's new file is timed the same way.
- **R8 `d`:** for each slow file, a change that triggers it and no other
  slow file, chosen to trigger few other checks (such as a comment in
  `scripts/serial-session.sh`, a `src/` file outside the left-out paths,
  and a test of `src/commands/org.solibre.init/tests/`), recorded. A warm-up commit run,
  then three runs as is and three with a scratch copy of the gate whose
  table gives that file no paths; `d` is the difference of the medians.
- **R8 `n`, `n'` and Q2:** a replay script, given in `measurements.md`,
  walks `git rev-list $(git merge-base master vibe/desktop)..075ac4d8`.
  For each commit it skips one of documents only (the spec's rule), makes
  a scratch worktree at it, `git reset --soft HEAD^` so its changes are
  staged, and sources in turn the commit's own `scripts/check` (`n`), this
  task's (`n'`) and `b571c8dd`'s (Q2), recording what `select_bats` prints
  and whether `docs_pages` would build. Q2 holds when this task's set
  holds the base's, but for a narrowed file. A file of a bundle that
  master lacks counts as under `src/` for `n'`. That overstates `n'`, so it
  understates the saving and errs toward keeping a file's paths, which R9
  and Q2 allow; `measurements.md` gives, for each slow file, how many of
  `n'` come only from such bundles, so a saving just short of 30 minutes
  can be read for what it is.
- **Q1 after, Q3:** a warm static run with no change; then `desktop` added
  to the filter's alternatives and three static runs. A stamp file touched
  in `tidy-cache` before them shows, by the key files and records newer
  than it, how many sources were re-linted (R12 wants none) and
  preprocessed.

### To try in the spike

- That `shfmt -f` lists every bats file (R5).
- That no file any source's markers name, the image's system headers
  included, holds a directive line; otherwise R12's acceptance fails. If
  only system headers match, take to the spec, as a spec finding, the
  narrower rule: while `SystemHeaders` is false a `#line` in an `s` file
  keeps its names system, so they can't enter the selection, and `s` files
  need scanning for GNU markers only (a directive line with a digit after
  the `#`). A match in a project header keys its includers by text, as R14
  says.
- How `--dump-config` prints a filter holding a tab, a line break, a
  trailing line break, `\x01` and a NUL, and that the image's awk decodes
  it byte for byte.

## Order of work

Test first throughout, each step through the gate.

1. The baselines above: Q1 before, R1, R8 `d`, and the replay's `n`.
2. `STATIC_BATS`, `select_bats`, `runs_unit_tests`, `main`, R4's test;
   then Q1 after, adjusting the list as R1 says; R7's split, if any
   candidate is over 30 s.
3. `gate_shell_files` and R5's tests; `deleted_files` and R6.
4. R10's test and the paths it names; R9's narrowing where the saving
   reaches 30 minutes, with its guards; the replay's `n'` and Q2.
5. `tidy-cached.sh`: R17, then the record, selection and key (R12 to R15),
   then R18 and `cxx_lint`'s filter; then Q3.
6. R16, R19 and `measurements.md`.

## Traceability

| Id | Components |
| --- | --- |
| R1 | Gate (`STATIC_BATS`), measurements |
| R2 | Gate (`select_bats`, `runs_unit_tests`, `main`), Tests (`check_mode.bats`, `check_bats_selection.bats`) |
| R3 | Gate (`select_bats`), Tests (`check_bats_selection.bats`) |
| R4 | Tests (`check_bats_selection.bats`) |
| R5 | Gate (`gate_shell_files`, `shell_lint_files`), Tests (`check_changed_only.bats`) |
| R6 | Gate (`deleted_files`, `docs_pages`, `main`), Tests (`docs.bats`) |
| R7 | `<stem>_quick.bats`, Gate (`STATIC_BATS`), measurements |
| R8 | measurements (replay, `d`) |
| R9 | Gate (`SLOW_BATS`), Tests (`noop_stand_ins.bats`, `check_bats_selection.bats`), measurements |
| R10 | Gate (`SLOW_BATS`), Tests (`noop_stand_ins.bats`) |
| R11 | Gate (`select_bats`), Tests (`check_bats_selection.bats`) |
| R12 | Cache (`header_filter`, `plain_filter`, `markers`, `selection_part`, record), Tests (`tidy_header_filter.bats`) |
| R13 | Cache (settings text), Tests (`tidy_header_filter.bats`, `tidy_cached.bats`) |
| R14 | Cache (`header_filter`, `plain_filter`, `exact`, `selection_part`, record), Tests (`tidy_header_filter.bats`, `tidy_cached.bats`) |
| R15 | Cache (`main`), Tests (`tidy_header_filter.bats`, `tidy_cached.bats`) |
| R16 | README, Gate (opening comment), `docs/README.md`, Tests (`readme.bats`) |
| R17 | Cache (`preprocess`), Tests (`tidy_header_filter.bats`) |
| R18 | Cache (`header_filter`, `filter_compiles`), Gate (`cxx_lint`), Tests (`tidy_header_filter.bats`, `check_cxx.bats`) |
| R19 | `docs/specs/` of gate-speed, test-scaffolding, parallel-checkouts, config-service, Tests (`readme.bats`) |
| Q1 | measurements (static run before and after) |
| Q2 | measurements (replay) |
| Q3 | measurements (filter change) |

## Boundary rules

- `tidy-cached.sh` sources nothing and reads none of the gate's tables or
  functions; only `cxx_lint_group` runs it, through `xargs`, and its tests.
  A `tidy_cached.bats` test fails when the script names `scripts/check` or
  runs `source` or `.`.
- Only `select_bats`, `bats_jobs`, `bats_file_jobs` and the tests read
  `STATIC_BATS`, `SLOW_BATS`, `BATS_SHARDS` and `BATS_DOCKER_OPTIONS`.
- The gate's entry points are all its functions and tables. The names
  `check-file` and `test-one` use (the Gate's Entry points) keep their
  names and meaning; `check_file.bats` and `test_one.bats`, which run
  those scripts on the real gate, fail when one goes.
- Outside the Cache, code uses `tidy-cached.sh` only through its command
  line.

## Change log

| Date | Components | Change | Why |
| --- | --- | --- | --- |
| 2026-11-30 | Cache, Order of work 5, Q3 | Deferred to a task of their own. | The user chose speed-ups 1 and 2 now, the clang-tidy cache after. |
| 2026-11-30 | All | Design approved in review round design-2. | Review. |
| 2026-11-30 | Cache (`header_filter`) | A filter holding a NUL, found from its escape while decoding, isn't probed, but is keyed by its printed value and linted. | Design open question 1, taken as recommended under the user's "go with your recommended answers"; the user may override. |
| 2026-11-30 | Cache (`exact`), Tests (`tidy_cached.bats`) | The directive-line scan drops a leading byte-order mark, joins a `\` followed by spaces, tabs, `\v`, `\f` or `\r` before the line's end, no longer matches `??=`, and lists its three alternatives plainly; the table test gains the `/* c`+`*/ #line`, CRLF splice, `#\ ` splice and byte-order mark rows, and `??=line` moves to the rows not matched. | architecture-reviewer design-2 1: clang reads those forms as directives, and trigraphs don't exist under `-std=c++23`. |
| 2026-12-13 | R5, Gate (`scripts/check`), Testing, R1 | Paths moved by source-layout. Renamed by source-layout. | source-layout R14, R36. |
