# Spec: gate-speed-2

## Summary

In vibe 6 (`desktop`) about a third of commits failed their first gate run
on a check that `scripts/check --static` doesn't run, each failure costing
a whole extra commit run of 25 to 60 minutes; `make_noop_build.bats` ran on
nearly every commit; and a `.clang-tidy` change, such as adding a bundle to
`HeaderFilterRegex`, emptied clang-tidy's cache, so a static run took 25 to
68 minutes instead of 2 to 6. This task moves the fast, failure-prone bats
files into the static run, narrows a slow bats file's trigger where a
measurement shows it pays, and keys clang-tidy's cache on the part of the
header filter each source meets. No check is loosened: what a change could
affect is still checked, and every check still runs in the commit and full
runs where it ran before. Builders and developers use the result, through
the vibes commit hook and by running the gate by hand.

## Scope

**In scope:**

- `scripts/check`, `scripts/tidy-cached.sh`, the bats files under
  `tests/scripts/` that test them or move into the static run, the
  README's gate section, `docs/README.md`'s Specs list, and
  `docs/specs/gate-speed-2/measurements.md`.
- The `Now:` lines and change log rows R19 gives the specs
  `gate-speed`, `test-scaffolding`, `parallel-checkouts` and
  `config-service`, under `docs/specs/`.

**Out of scope:**

- The rules-bite container leak, and rules-bite's trigger, which the vibes
  hook owns.
- The vibes plugin's commit hook
  (`hooks/lib/commit_gate.sh`): it keeps running `scripts/check --static`
  for a commit of documents only and `scripts/check` otherwise.
- The smoke test's speed under emulation, Docker Desktop's memory, and
  items 4 to 6 of `.vibes/ideas/gate-speed-2.md`.
- A header's own change re-linting every source that includes it, such as
  `roles.h`: its text is in each includer's key, rightly.
- `scripts/audit`, which keeps running `scripts/check --all` and every bats
  file under kcov (test-scaffolding R14).

## Definitions

- **Gate, commit run, full run, static run, changed file, gate
  container:** as gate-speed defines them.
- **Slow bats file:** a file in the gate's `SLOW_BATS` table (gate-speed
  R3). Its **paths** are the pathspecs the table gives it; its
  **left-out paths** are those marked `:(exclude)`.
- **Candidate:** each of `tests/scripts/fuzz.bats`, `readme.bats`,
  `docs.bats`, `manifests.bats` and `check_lines.bats`, the bats files that
  failed vibe 6's first gate runs.
- **Static bats file:** a bats file the static run runs (R2).
- **Warm:** the build image built, the gate container running, the caches
  filled by an earlier run on the same tree, and no other gate, build or
  QEMU running on the host.
- **Measured time:** the median wall time of three warm runs on the host
  the vibes run on (the M4), recorded with its date.
- **Vibe 6's commits:** the commits of `vibe/desktop` after its merge base
  with `master`, up to `075ac4d8`.
- **Header filter:** the value of the `HeaderFilterRegex` line that
  `clang-tidy --dump-config <source>` prints, with YAML's quoting undone:
  in a single-quoted value `''` reads as `'`, and a double-quoted value's
  escapes, such as `\n`, are decoded. So `'it''s'` is the filter `it's`.
- **Filter selection** of a source: the files the line markers of its
  preprocessed text (R17) name, taken as written, other than the source
  itself and, while `SystemHeaders` is false, the system headers (marker
  flag `3`), whose names the header filter matches as clang-tidy 18's
  engine, `llvm::Regex` with POSIX extended syntax, matches them: a
  case-sensitive, unanchored search, byte by byte whatever the locale, so
  `a.b/` doesn't select `aéb/h.h`, whose `é` is two bytes in UTF-8. These
  are the headers whose findings clang-tidy 18 shows (source:
  research/header-filter.md, research/regex-validity.md).
- **Plain filter:** a non-empty header filter built only from ordinary
  characters (any byte but a control character, 0x00 to 0x1F or 0x7F, and
  `^.[]$()|*+?{}\`), `\` followed by one of
  `^.[$()|*+?{\`, `.`, `^`, `$`, groups `( )` that hold a plain filter, and
  `*`, `+` or `?` straight after an ordinary character, an escape, `.` or a
  group, where each branch `|` separates is non-empty. Today's filter is
  plain. Any other form, such as a bracket expression, a bound `{m,n}`, an
  empty branch, an empty group `()` or a repetition with nothing before it,
  isn't. Every plain filter compiles in clang-tidy 18's engine, which
  matches it as a POSIX extended regular expression search does byte by
  byte, as `LC_ALL=C grep -E` does (source: research/regex-validity.md).
- **Re-lint:** `tidy-cached.sh` runs clang-tidy on a source instead of
  taking a remembered clean result.

## Requirements

Ids are stable, so they run out of order where a requirement was added to
an earlier section.

### Failure-prone checks in the static run

- **R1:** Each candidate's measured time is taken as `bats <file>` in a
  container of its own from the build image, with the docker options the
  gate's `shell tests` jobs use. A candidate whose measured time is at most
  30 s is a static bats file, unless together they would break Q1, when the
  slowest are left out until they don't; one over 30 s isn't, but for R7.
  Each candidate's measured time,
  and whether it joined, is in `measurements.md` and in the comment beside
  the gate's list of static bats files.
  Now: mutation-scope R36.
- **R2:** A static run runs every static bats file, whatever changed, as
  its `shell tests` check, in the background from the start of the run,
  each job in a container as a commit run's are (gate-speed R7, R11, R15).
  The check fails when any test fails, and the run then fails as for any
  check. A static run runs no other bats file and no unit test program.
  This replaces the part of gate-speed R1 that says a static run runs no
  bats file, and, for a static run, gate-speed R3's "Every other bats file
  runs in every run that runs the tests".
  Now: mutation-scope R36.
- **R3:** A commit run and a full run run each static bats file once, in
  their `shell tests` check, as before.
  Now: mutation-scope R36.
- **R4:** A test fails, naming the file, when the list of static bats files
  names a file that doesn't exist, doesn't match the gate's
  `BATS_PATHSPEC`, or is a slow bats file.
  Now: gate-speed-3 R1; mutation-scope R36.
- **R5:** In every run, `shell format` checks every `.bats` file under
  `tests/` with shfmt, and `shell lint` checks each changed one, with the
  shell files joined to it (gate-speed R6), as for the other shell files.
  Acceptance: a static run fails `shell format` when a changed bats file
  holds a line shfmt would reformat, and fails `shell lint` when one holds
  `'$(date)'` with no ShellCheck directive (SC2016).
  Now: mutation-scope R36.
- **R6:** In every run, the `api docs` check builds the API pages when a
  changed file, or a file deleted since `HEAD`, staged or not, is a `.h`
  file at any depth under a folder of `src/` (as `docs_pages` takes today)
  or a bundle's `docs/Doxyfile`.
- **R7:** A candidate over R1's 30 s has the tests that read only the
  checkout's own files, copying no tree and running no `make`, moved into a
  static bats file of their own, which must take at most 30 s too, count
  toward Q1, and carry their `Covers:` lines. When those tests together
  take longer, the slowest of them stay in the candidate until the new file
  takes at most 30 s. Every test still runs once in
  a commit run and a full run.
  Now: mutation-scope R36.

### Slow bats files' triggers

- **R8:** For each slow bats file, `measurements.md` records:
  - `d`, the measured time by which a commit run is longer when the file
    runs than when it is skipped, on one change that triggers it and no
    other slow bats file;
  - `n`, how many of vibe 6's commits triggered it under the paths their
    own `scripts/check` gave it, where a commit of documents only triggers
    none. A commit is of documents only, by vibes plugin 0.8.0's
    `gate::docs_only` (`hooks/lib/commit_gate.sh`), when it changes at
    least one path, every path ends in `.md`, `.markdown`, `.mdx`, `.rst`,
    `.adoc`, `.asciidoc` or `.org`, and none is under a `test/`, `tests/`,
    `testdata/`, `fixtures/` or `__tests__/` folder. This rule is applied
    to every one of vibe 6's commits, whichever plugin version gated it;
  - `n'`, how many would under the narrowed paths proposed; and
  - the saving, `(n - n') × d`.
  Now: mutation-scope R36.
- **R9:** But for R10, a slow bats file's paths are narrowed only when its
  saving is at least 30 minutes, about one failed gate run, and then only
  by leaving out a path the file reads
  nothing under from the checkout: one its stand-ins replace whole, or one
  it never copies, names or reads. Each left-out path has a test that fails
  when the file would read a file under it from the checkout, as
  `noop_stand_ins.bats` does for `make_noop_build.bats`. A slow bats file
  whose saving falls short keeps its paths, but for R10.
  Now: gate-speed-3 R1; mutation-scope R36.
- **R10:** A test fails, naming each, when a file of `src/` that
  `make_noop_build.bats`'s stand-ins replace whole isn't under one of its
  left-out paths. A file is replaced whole when the copy after the
  stand-ins is the same whatever the file held in the checkout. The
  left-out paths grow to cover each such file, whatever its saving under
  R9.
  Now: gate-speed-3 R1; mutation-scope R36.
- **R11:** A slow bats file still runs, outside a full run, on any change
  to itself, to `Dockerfile` or `docker/`, or to a file under its paths but
  outside its left-out paths; a full run runs every bats file, as
  gate-speed R3 says.
  Now: gate-speed-3 R1; mutation-scope R36.

### clang-tidy's cache across `.clang-tidy` changes (deferred)

Deferred on 2026-11-30, by the user's choice, to a task of its own: R12 to
R15, R17, R18 and Q3, the clang-tidy sentence of R16 and R19's
`Now: gate-speed-2 R12 to R14, R17.` line aren't built in this task, which
builds R1 to R11, the rest of R16 and R19, Q1 and Q2. The text stays here,
as approved, for that task to start from.

- **R12:** In gate-speed R2's key, the configuration clang-tidy uses for a
  source is everything `--dump-config` prints for it but the header filter,
  with the source's filter selection in its place. A clean source isn't
  preprocessed again while every file its preprocessed text came from is
  unchanged (gate-speed R2) and its other printed options and its selection
  under the current filter are those it was found clean with. A
  `.clang-tidy` change therefore re-lints a source only when it changes
  another option printed for it, or its filter selection; a change
  `--dump-config` doesn't show, such as a comment, re-lints nothing.
  Acceptance: adding `desktop` to the filter's bundle alternatives, where
  no source includes a file under `src/services/org.solibre.desktop/`, re-lints no
  source; removing `toolkit` from them re-lints every source whose
  selection held a file whose name holds `/org.solibre.toolkit/`, and no
  other.
  Now: lint-test-caches R2, R3.
- **R13:** A change to any option other than the header filter, such as
  `Checks`, `CheckOptions`, `WarningsAsErrors` or `SystemHeaders`,
  re-lints every source it is printed for: today every source, under the
  one `.clang-tidy`. Acceptance: changing `Checks` re-lints every source.
- **R14:** A source's key holds the header filter's text in place of its
  selection, as before this task, when the filter is empty or isn't a plain
  filter, or when the selection can't be worked out exactly: a file the
  source's preprocessed text came from holds a `#line` or GNU line-marker
  directive, or a line marker's name holds an escape (`\`). Changing the
  filter then re-lints each such source. No source or filter in the
  project is such today (source: research/header-filter.md). A filter R18
  fails is never keyed. Acceptance: under each of the filters `()`,
  `[a-z]+`, `a{,2}` and `\w`, which compile but aren't plain, every
  source's key holds the filter's text.
- **R15:** A full run analyses every source and remembers each clean one
  under the key R12 gives it, as before.
  Now: gate-speed-3 R16.
  Now: lint-test-caches R1.
- **R17:** The preprocessed text that R12's key and selection come from is
  the source's as clang-tidy compiles it: preprocessed by its path joined
  to the current folder, as clang-tidy does (the gate's is `/os`), a
  leading `./` dropped, with the same arguments, and
  with `__clang_analyzer__` defined, so its line markers name each header
  as clang-tidy does (source: research/header-filter.md). Run as
  `clang++-18 -E`, it opens every header that isn't a system header under
  the name clang-tidy's `clang-tool` driver does, and marks the same files
  as system headers, for all 414 linted sources (source:
  research/driver-name.md).
  Now: lint-test-caches R3, R7.
- **R18:** A non-empty header filter that clang-tidy 18's engine,
  `llvm::Regex` with POSIX extended syntax, doesn't compile fails
  `c++ lint` with
  `header filter is not a valid regular expression: <filter>`, where
  `<filter>` is the header filter with its quoting undone, linting
  nothing. clang-tidy itself takes such a filter as selecting no header,
  with no message and exit status 0, and `--verify-config` doesn't report
  it (source: research/regex-validity.md). An empty filter, clang-tidy's
  default, falls under R14 instead. Acceptance: each of `(`, `a)`, `[`,
  `inc/|`, `(inc|)/`, `*inc`, `^*`, `a**`, `a+?`, `a{1` and `a{256}` fails
  it, and each of `()`, `a{255}`, `[a-z]+`, `\w` and today's filter
  doesn't.

### Documents

- **R16:** The README's gate section and `scripts/check`'s opening comment
  say that a static run runs the static bats files, naming the list, and no
  unit test, and that clang-tidy's key holds the sources' filter selection
  rather than the header filter's text. `docs/README.md`'s Specs list gains
  `gate-speed` and `gate-speed-2`, in alphabetical order.
  Now: mutation-scope R36.
- **R19:** gate-speed R1 and R3 each gain a last line
  `Now: gate-speed-2 R2.`, and gate-speed R2 one
  `Now: gate-speed-2 R12 to R14, R17.`. When R7 moves tests out of a
  candidate, every requirement of another spec that names that candidate
  gains `Now: gate-speed-2 R7.`: today test-scaffolding R12 and
  parallel-checkouts R6 name `check_lines.bats`, and none names the other
  candidates. config-service R77, which says the gate builds the API pages
  "when a commit changes" a header or `Doxyfile`, gains
  `Now: gate-speed-2 R6.`. Each of those specs gains a change log row
  naming this spec's requirement; gate-speed's, which has no change log,
  gains one for it.
  Now: mutation-scope R36.

## Interfaces

- `scripts/check [--all | --static]`: usage, statuses and the `ok: <check>`
  and `==> <check> failed:` lines unchanged. A static run now prints a
  `shell tests` line.
- `scripts/tidy-cached.sh`: arguments, `TIDY_CACHE`, `TIDY_READ`,
  `CLANG_TIDY` and `CLANG_CXX` unchanged.
- `docs/specs/gate-speed-2/measurements.md`: the method and date of each
  measurement, a table of the candidates (file, measured time, joined or
  not), and a table of the slow bats files (file, `d`, `n`, `n'`, saving,
  narrowed or not).

## Quality requirements

- **Q1:** A warm static run with no change takes no more than 60 s longer
  than it did before this task, by measured time.
- **Q2:** Replayed over vibe 6's commits, every check a commit run ran on
  a commit before this task still runs on it, but for a slow bats file
  left out under R9 or R10.
  Now: mutation-scope R36.
- **Q3 (deferred, with R12):** After adding `desktop` to the filter's bundle alternatives
  (R12's first acceptance case), a warm static run takes no more
  than 3 minutes longer than a warm static run with no change, by measured
  time.

## Constraints

- Bash for `scripts/check` and POSIX sh for `tidy-cached.sh`, to the
  guides `scripts/check` names; tests in `tests/scripts/`, each naming
  `Covers: gate-speed-2 R<n>`.
- gate-speed R2 to R11 and R15, and parallel-checkouts' names, hold, but
  as R2 changes R3 and R12 to R14 and R17 change R2's key.
- Vendor sources stay unmodified; nothing under `src/` changes.
- clang-tidy 18, bats 1.10 and shfmt 3.14.1, as the build image has them.

## Assumptions

- The static bats files are listed in a table beside `SLOW_BATS` in
  `scripts/check`, and run in the check named `shell tests`, so a static
  run's output reads like a commit run's.
- The first gate run after this task re-lints every source once, as every
  key changes.
- Vibe 6's builder reports show a static run catching SC2016 in a bats file
  (build 5a), so R5 likely holds already; its test pins it, and the builder
  closes any gap it finds.
- R17's match holds while every lint run gets `-nostdinc++` (today from
  `--config=build/obj/settings/native-cxx.cfg`, which the gate passes to
  every lint run), and the build image has no `/usr/<triple>/include`
  folder and no default `clang*.cfg` or `<triple>*.cfg` file. The two
  driver names spell the GCC install path differently, and that path
  reaches only that folder and the libstdc++ folders `-nostdinc++` turns
  off. The
  amd64 image shares the spelling and lacks the folder, but wasn't compared
  source by source (source: research/driver-name.md). This task changes
  neither the image nor that config file.
- `clang++-18` compiles an `-Rpass=` pattern with the same `llvm::Regex`
  defaults, from the same `libLLVM.so.18.1` clang-tidy loads, so whether
  `clang++-18 -fsyntax-only "-Rpass=<filter>" -x c++ /dev/null` exits 0
  tells whether a non-empty filter compiles, in about 10 ms; it rejects
  the empty filter too (source: research/regex-validity.md).

## Open questions

None.

## Change log

| Date | Ids | Change | Why |
| --- | --- | --- | --- |
| 2026-11-30 | R12 to R15, R17, R18, Q3, parts of R16 and R19 | Deferred to a task of their own. | The user chose speed-ups 1 and 2 now, the clang-tidy cache after, since its measurements need cold clang-tidy runs of 25 to 68 minutes. |
| 2026-11-30 | Filter selection | Matched byte by byte whatever the locale, with an example. | Q11: `llvm::Regex` ignores the locale (research/regex-validity.md). |
| 2026-11-30 | Plain filter | Names `()` as not plain; says every plain filter compiles and matches as POSIX ERE byte by byte. | Q11 answered (research/regex-validity.md). |
| 2026-11-30 | R14 | Empty or non-plain filter listed apart from the cases that can't be worked out; acceptance added for compiling non-plain filters. | Q11: such filters compile, and some, such as `a{,2}` and `\w`, mean something else to GNU `grep -E` (research/regex-validity.md). |
| 2026-11-30 | R18 | clang-tidy's silence and exit 0 cited; acceptance lists the forms the engine rejects and some it compiles. | Q11 answered (research/regex-validity.md). |
| 2026-11-30 | Assumptions | `clang++-18`'s `-Rpass=` pattern compiles a filter with clang-tidy's engine. | Q11 answered (research/regex-validity.md). |
| 2026-11-30 | Q11 | Removed. | Answered by research/regex-validity.md. |
| 2026-11-30 | Header filter, Plain filter, R18 | The header filter is the printed value with YAML's quoting undone; control characters aren't ordinary characters, so a filter holding one falls under R14; R18 prints the unquoted filter. | spec-2 spec-reviewer 1: `--dump-config` prints `it's` as `'it''s'`, and grep splits patterns on a newline. |
| 2026-11-30 | Q3 | Names R12's first acceptance case, adding `desktop`. | spec-2 spec-reviewer 2: R12 has two acceptance changes. |
| 2026-11-30 | R19, Scope | `Now: gate-speed-2 R7.` goes on every requirement naming a candidate R7 moves tests out of, parallel-checkouts R6 included; config-service R77 gains `Now: gate-speed-2 R6.`. | spec-2 spec-reviewer 3. |
| 2026-12-05 | R2 | R2's container for each static bats job is, by two-instances R5 and R19, a step as a commit run's are. | two-instances R43. |
| 2026-12-10 | R4, R9, R10, R11, R15 | R4, R9, R10 and R11 gain `Now: gate-speed-3 R1.` (heavy bats files run only in a full run); the deferred R15 gains `Now: gate-speed-3 R16.` | gate-speed-3 R26. |
| 2026-12-13 | R1, R2, R3, R4, R5, R7, R8, R9, R10, R11, R16, R19, Q2 | Each gains `Now: mutation-scope R36.` (every bats test, and the checks that ran them, were removed) | mutation-scope R40 |
| 2026-12-13 | R12, R15, R17 | Each gains a `Now:` line naming lint-test-caches. | lint-test-caches R24. |
| 2026-12-13 | R12 | Paths moved by source-layout. Renamed by source-layout. | source-layout R14, R36. |
