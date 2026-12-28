# Spec: fuzz memory

## Summary

The audit's fuzz check runs each of its 16 harnesses for `FUZZ_TIME`
seconds (60 by default, about 11 minutes with building) from a fresh copy of
its seed corpus, with a random seed, and throws away what it found. Runs
never build on each other, and unchanged parsers get as much time as
changed ones. This task gives each harness a fuzz corpus in the store that
every run starts from and merges its new inputs into, and fuzzes only the
harnesses whose pass key changed since they last passed, sharing a time
budget among them; the others replay their corpora. The audit, and whoever
reads its results, use it. It joins the ideas
`.vibes/ideas/fuzz-corpus-persistence.md` and
`.vibes/ideas/fuzz-scope-by-change.md`.

## Scope

**In scope:**

- The Makefile's fuzz rules (`fuzz_program`, `_fuzz-<harness>`, `_fuzz`),
  `scripts/audit`'s fuzz check, `tools/store` (the fuzz corpora), and their
  tests (`tests/scripts/fuzz.bats`, the audit's and the store's).
- The README, `GLOSSARY.md`, change log rows in the specs whose fuzz
  requirements this changes (R20), decision record 0010 and its line in
  `docs/README.md` (R21).

**Out of scope:**

- What any harness checks, its seed corpus, and `make update-fuzz-seeds`.
- Committing fuzz corpus inputs back to a seed corpus, by hand or by a goal.
- Fuzzing in the gate, a public fuzz goal, and running harnesses at once.
- Choosing harnesses from `git diff` paths.
- Removing the fuzz corpus of a harness no checkout defines any more.
- The store's cap, trim and records beyond what R3 and R9 say
  (shared-store).

## Definitions

- **Harness, seed corpus, fuzz corpus, store, entry, key, step, checkout
  instance, child worktree:** see the glossary.
- **Fuzz check:** the audit's check named `fuzz`.
- **Build key:** the key of a harness's program entry in the store, which
  covers its objects (each unit's preprocessed source, so every header it
  includes), its archives and its link (shared-store R46).
- **Pass key:** the key of a harness's fuzz pass record (R2).
- **Explored:** run by libFuzzer to search for new inputs, for a time
  (R5, R6).
- **Replayed:** each non-empty input of its seed corpus and fuzz corpus
  run at least once (a suspected leak runs one again), with no search,
  leaving both folders unchanged (source:
  research/libfuzzer-replay.md).
- **Find:** an input on which a run of a harness ends in failure: a crash,
  a sanitizer report, a leak, a per-input timeout (`-timeout=10`, as today)
  or running out of memory, which libFuzzer saves to a file.
- **Settings error:** the fuzz check prints `fuzz: <message>` and fails
  before any harness is built or run.

## Requirements

### Which harnesses are explored

- **R1:** The fuzz check explores a harness when `FUZZ_ALL` is `1`, or
  when the store has no fuzz pass record under its pass key; it replays
  every other harness.
- **R2:** A harness's pass key covers: its build key; the names and bytes
  of every file of its seed corpus; the libFuzzer options the fuzz check
  passes it other than its time; and the current ISO week in UTC, such as
  `2026-W49`. Acceptance: an edit that changes the preprocessed text of
  `src/services/org.solibre.display/shared/transport.h` explores every harness
  whose units include it, and no other; an edit to
  `src/libraries/org.solibre.toolkit/tests/fuzz/fuzz_icon.cc` explores `fuzz_icon`
  alone; a new seed file explores its harness; the first audit of a new
  ISO week explores every harness.
  Now: fuzz-explore R1, R4.
- **R3:** A fuzz pass record is written, under the harness's pass key,
  when an explored harness ran at least 60 seconds with no find and its
  fuzz corpus was kept (R11, R14). It is a record of the store (written
  once, used and trimmed as shared-store R26 to R35 say for records), and
  holds the commit audited, `git rev-parse --short=12 HEAD`. A record
  trimmed from the store makes its harness explored again. Replays write
  none.
- **R4:** A replayed harness that has a find fails as R15 says; its
  record stays.

### Time

- **R5:** With `FUZZ_TIME` unset or empty, each explored harness runs in
  `f = max(1, p / n)` processes, rounded down, libFuzzer's fork mode when
  `f` is over 1, for `max(60, B / n / f)` seconds, rounded down, where `B`
  is `FUZZ_BUDGET` (default 600), `n` the number of harnesses explored in
  this check and `p` the processors the check may use. Each harness so
  keeps its share of the budget in processor time, and the check runs at
  most `p` processes at once, as when `p` or more harnesses explore.
  Acceptance: with the default budget and 10 processors, 1 explored
  harness runs 60 s in 10 processes, 4 run 75 s in 2 each, 16 run 60 s in
  one each; with 1 processor, 1 runs 600 s and 4 run 150 s each.
- **R6:** With `FUZZ_TIME` set and not empty, each explored harness runs
  that many seconds and `FUZZ_BUDGET`, still checked by R7, is not used
  (two-instances R48, now for explored harnesses only). A run under 60 seconds writes no pass
  record (R3).
- **R7:** `FUZZ_TIME` and `FUZZ_BUDGET` must each be a whole number of at
  least 1, and `FUZZ_ALL` must be `0` or `1`; any other non-empty value is
  a settings error, `fuzz: <name> must be a whole number of seconds, not
  '<value>'` or `fuzz: FUZZ_ALL must be 0 or 1, not '<value>'`.
- **R8:** The three settings are read from the audit's environment, which
  a step doesn't carry, as two-instances R48 says of `FUZZ_TIME`.

### The fuzz corpus

- **R9:** Each harness has one fuzz corpus, the store's folder
  `fuzz-corpus/<harness>/`, one file per input, shared by every checkout
  and kept whatever the harness's build key. Only `tools/store` writes
  it. It is not an entry: the cap, the trim and the store's sizes don't
  count it.
- **R10:** An explored or replayed harness runs over its seed corpus and
  its fuzz corpus; with no fuzz corpus yet, over its seed corpus alone.
  The fuzz check never writes a seed corpus, and no run writes the store's
  fuzz corpus folder: a replay reads it in place and changes nothing in it
  (source: research/libfuzzer-replay.md), and an explored run writes its
  new inputs to a folder of its own, outside the store.
- **R11:** After an explored harness's run, with or without a find, its
  new inputs are merged into its fuzz corpus with libFuzzer's `-merge=1`,
  given the fuzz corpus first and the run's inputs after it, with the
  per-input `-timeout=10`. The merge adds an input only when it gives a
  coverage feature the fuzz corpus and the inputs chosen before it lack,
  under a name that is the SHA-1 of its bytes, and removes, renames and
  rewrites no input already there; an input that crashes, times out or
  runs out of memory during the merge is skipped and never added, and the
  merge still succeeds (source: research/libfuzzer-merge.md). Such an
  input is not a find: it doesn't fail the check, and the merge writes
  nothing to `build/fuzz-finds/`. A find is never added. No input is
  removed but as R12 says.
- **R12:** When a merge leaves a fuzz corpus over 16 MiB, it is
  minimised: replaced by the inputs `-merge=1` keeps when merging it into
  an empty folder. One still over 16 MiB after that is kept as minimised,
  and that harness's result line, explored or with a find, ends `, over
  16 MiB`.
- **R13:** A fuzz corpus is replaced whole: a run reading it sees all of
  the old one or all of the new one. A minimisation is a merge here. When
  two audits merge into the same harness's fuzz corpus at once, each
  merge starts from the result of the one before it, so the inputs each
  adds are in the result, unless a later minimisation (R12) drops them as
  giving no coverage the rest lacks. An audit stopped at any point leaves
  each fuzz corpus as it was or as one whole merge left it, and nothing of
  a partial one in `fuzz-corpus/`.
- **R14:** When the fuzz corpus can't be kept, the fuzz check fails, that
  harness's result line is `<harness>: fuzzed <s> s, could not keep its
  corpus: <the store's message>`, and no pass record is written for it.

### Finds

- **R15:** A find, in an explored or a replayed harness, fails the fuzz
  check. libFuzzer saves the input, through its artifact prefix, to
  `build/fuzz-finds/<harness>/` of the checkout audited (a child
  worktree's own), named `crash-`, `timeout-`, `leak-` or `oom-` and the
  SHA-1 of its bytes (source: research/libfuzzer-replay.md); it is never
  put in a fuzz corpus or a seed corpus. The folder of each harness that
  runs is emptied before it runs, so it holds only this audit's finds; a
  harness that did not build keeps what an earlier audit left there.
- **R16:** Every harness is built and explored or replayed even when an
  earlier one failed, in the order of the Makefile's `_fuzz`; the check
  fails when any did. When make or the store cannot be run, or the store
  answers with an error that is no one harness's corpus (R14), the check
  prints `fuzz: <reason>` to stderr and fails with exit status 1, with no
  result lines; the harnesses not yet run stay unrun.
- **R17:** A failed fuzz check prints the output of each harness that
  failed, libFuzzer's report included, as a failed check does today. The
  output of make's build and of the store's merges goes to stderr as they
  run, so a failed check shows it too.
- **R22:** A run that fails with no input saved, such as a harness that
  doesn't start, and a harness that doesn't build, each fail the fuzz
  check, with the result lines Interfaces gives.

### Results

- **R18:** The fuzz check prints one result line per harness, in the
  order of R16, as Interfaces gives them. The one case that prints no
  result lines is R16's check-level failure.

### Documents

- **R19:** The README says, in a few lines with the audit's other settings
  or after the store's cap: which harnesses the audit explores and which
  it replays, `FUZZ_ALL`, `FUZZ_BUDGET` and `FUZZ_TIME`, the store's
  `fuzz-corpus/`, and `build/fuzz-finds/`; its store's cap bullet names
  `fuzz-corpus/` among what is neither counted nor trimmed; and its
  `make update-fuzz-seeds` row says "the harnesses' seed corpora" for
  "the fuzzers' seed corpora".
- **R20:** A change log row in two-instances (R43, R48), config-service
  (Q2), display-core (Q2), scene-workers (Q2), seat-helper-split (Q2),
  toolkit-demo (Q2) and desktop (Q2) says: each harness explored runs at
  least 60 seconds from its seed corpus and its fuzz corpus, and an
  unchanged harness replays them instead, as fuzz-memory R1 to R6 say;
  `FUZZ_ALL=1` explores every harness.
- **R21:** Decision record `docs/adr/0010-fuzz-corpora-live-in-the-store-replaced-whole.md`
  records the fuzz corpora: in the store, not entries, written only by
  `tools/store`, each replaced whole by one rename, never trimmed, bounded
  by R12's cap, extending 0006 and 0009. `docs/README.md`'s list of
  decisions gains its line after 0009's: `- [0010 Fuzz corpora live in the
  store, replaced whole on each merge](adr/0010-fuzz-corpora-live-in-the-store-replaced-whole.md)`.

## Interfaces

Settings, from the audit's environment:

| Name | Values | Unset or empty |
| --- | --- | --- |
| `FUZZ_ALL` | `1`: explore every harness; `0`: as unset | R1's choice |
| `FUZZ_BUDGET` | whole seconds shared by the explored harnesses | 600 |
| `FUZZ_TIME` | whole seconds each explored harness runs | R5 |

Result lines, exactly one per harness, `<n>` counting the inputs of the
seed corpus and fuzz corpus together, for an explored harness after R11's
merge and R12's minimisation:

- Explored: `<harness>: fuzzed <s> s, <n> inputs, <k> new`, where `<k>`
  is the number of inputs R11 added.
- Replayed: `<harness>: replayed <n> inputs, unchanged since it passed at
  <commit>`, with the commit R3 recorded.
- With a find: `<harness>: found a failing input, kept at
  build/fuzz-finds/<harness>/<file>`.
- Corpus not kept: R14's line.
- Failed with no input saved: `<harness>: failed with no input saved`.
- Not built: `<harness>: did not build`.

When more than one applies, the first in this order is printed: not
built, with a find, failed with no input saved, corpus not kept, then
explored or replayed. Explored and find lines may end with R12's `, over
16 MiB`; no other line does.

Store: `fuzz-corpus/<harness>/<input>` (R9); fuzz pass records among the
store's records (R3).

Checkout: `build/fuzz-finds/<harness>/<file>` (R15), which `/build/` in
`.gitignore` already leaves out of git.

## Quality requirements

- **Q1:** An audit in which every harness is replayed spends at most 120
  seconds in the fuzz check, not counting the time to build the
  harnesses.
- **Q2:** No fuzz corpus is over 16 MiB after a merge, but as R12 allows.

## Constraints

- Docker is reached only through `scripts/instance`; the fuzz check runs
  as steps of the checkout instance, and the store is written only by
  `tools/store` (two-instances, ADRs 0006, 0007, 0009, 0010).
- libFuzzer and the sanitizers as the Makefile builds them today; no new
  dependency.
- Vendor sources are never modified.

## Assumptions

- Unattended decision: one fuzz corpus per harness name, shared by every
  checkout and kept across code changes, since old inputs still exercise
  new code (the idea's lean). Not chosen: a corpus per build key, which
  starts a changed parser from its seeds; one per checkout.
- Unattended decision: a find is a real failure even when the input came
  from another checkout's run, since the harness's own rules judge it.
- Unattended decision: the safety net is the ISO week in the pass key
  (R2), so each harness is explored at least once a week with no counter
  to keep. Not chosen: a full run on `master` only, which audits rarely
  run on; a full run every N audits, which needs a shared counter; a
  record's age.
- Unattended decision: equal shares of the budget with a floor of 60
  seconds (R5), so a full run still gives each harness the 60 seconds
  earlier specs ask for. Not chosen: shares weighted by how much of each
  harness changed; a hard budget that cuts each share below 60 seconds.
- Unattended decision: `FUZZ_TIME` keeps R48's meaning for explored
  harnesses and runs under 60 seconds record no pass, so a quick infra run
  never stands in for a real one. Not chosen: `FUZZ_TIME` as the floor;
  dropping it for the budget.
- Unattended decision: the seed corpus's bytes are in the pass key, so
  `make update-fuzz-seeds` re-explores the harnesses it changed. Not
  chosen: the build key alone.
- Unattended decision: a run's new inputs are merged even when it ended
  in a find (R11), as each ran without failing. Not chosen: discarding the
  whole run.
- Unattended decision: every harness runs after a failure (R16), so one
  find neither hides another nor loses the others' new inputs. Not chosen:
  stopping at the first, as make does today.
- Unattended decision: finds are kept in the checkout's `build/`, where
  the reader of the audit's output is. Not chosen: the store, shared with
  checkouts whose code may differ; the work volume's `reports/`, which
  the next run empties.
- Unattended decision: the cap is 16 MiB per fuzz corpus with
  minimisation when over (R12); with 16 harnesses that bounds
  `fuzz-corpus/` to about 256 MiB. Not chosen: a cap on the number of
  inputs; letting the store's trim remove corpora; no cap.
- Unattended decision: no goal commits fuzz corpus inputs to a seed
  corpus in this task, so a fresh clone starts from the seeds. Not chosen:
  a make goal run by hand that copies them.
- Unattended decision: a merge runs with the same per-input
  `-timeout=10` as the runs, so one hanging input skips in 10 seconds,
  not libFuzzer's default 1,200 (source: research/libfuzzer-merge.md).
  Not chosen: the default.
- Unattended decision: each merge uses libFuzzer's own temporary control
  file, with no `-merge_control_file`: a merge killed part-way is begun
  again by the next audit rather than resumed, and a kept control file
  could make a later merge skip its work (source:
  research/libfuzzer-merge.md). Not chosen: a control file per merge, kept
  to resume.
- Unattended decision: a find's file is saved straight to
  `build/fuzz-finds/<harness>/` by libFuzzer's artifact prefix, and the
  folder is emptied before each harness runs (R15). Not chosen: keeping
  earlier audits' finds beside new ones.

## Open questions

None.

## Change log

| Date | Ids | Change | Why |
| --- | --- | --- | --- |
| 2026-12-05 | Definitions, R10, R11, R15, Q1, Q2 (open) | Replayed reads the fuzz corpus in place and changes nothing; the merge's order, timeout, naming and skipping of failing inputs are stated; finds are saved by the artifact prefix with libFuzzer's names; open questions Q1 and Q2 close | research/libfuzzer-merge.md, research/libfuzzer-replay.md |
| 2026-12-05 | R14, R18, R22, Interfaces | One result line per harness for every outcome: corpus not kept, failed with no input saved, did not build; `<n>` counted after the merge | spec-reviewer 1, 2 |
| 2026-12-05 | R12, Interfaces | The `, over 16 MiB` suffix may end the explored or the find line | spec-reviewer 3 |
| 2026-12-05 | R6 | `FUZZ_BUDGET` is still checked when `FUZZ_TIME` is set, but not used | spec-reviewer 4 |
| 2026-12-05 | R13 | A minimisation is a merge; concurrent merges build on each other, and a minimisation may drop inputs that add no coverage | spec-reviewer 5 |
| 2026-12-05 | R15 | Each harness's `build/fuzz-finds/` folder is emptied before it runs | spec-reviewer 6 |
| 2026-12-05 | Q1 | The 120 s leaves out the time to build the harnesses | spec-reviewer 7 |
| 2026-12-05 | R2 | The acceptance edit changes `transport.h`'s preprocessed text | spec-reviewer 8 |
| 2026-12-05 | Scope, R21, Constraints | Decision record 0010 for the fuzz corpora, and its line in `docs/README.md` | project-docs-reviewer 1 |
| 2026-12-05 | R20 | The two-instances row cites R43 and R48; toolkit-demo and desktop Q2 get rows too | project-docs-reviewer 2, 3 |
| 2026-12-05 | R19 | The README's `make update-fuzz-seeds` row says "the harnesses' seed corpora" | project-docs-reviewer 4 |
| 2026-12-05 | R11 | An input failing during a merge is not a find: it fails nothing and writes nothing to `build/fuzz-finds/` | spec-reviewer 1 (round 2) |
| 2026-12-05 | Interfaces | Which result line wins when several apply; only explored and find lines take the over-16-MiB suffix | spec-reviewer 2 (round 2) |
| 2026-12-05 | R22 | Moved after R17, its id kept | spec-reviewer 3 (round 2) |
| 2026-12-06 | R15, R16, R17, R18 | A harness that did not build keeps its finds folder; a failure to run make or the store prints `fuzz: <reason>`, no result lines, exit 1; make's and the merges' output goes to stderr as it runs | spec-reviewer 1, 3, 4 (rebuild 1) |
| 2026-12-13 | R2 | The pass key now covers the harness's sources and pin files in place of its build key, falling back to the build key; see fuzz-explore R1, R4 | fuzz-explore |
| 2026-12-13 | R2 | Paths moved by source-layout. Renamed by source-layout. | source-layout R14, R36. |
| 2026-12-28 | R5 | Fewer explored harnesses than processors each fuzz in fork mode over their share of them, for as much less time. | A lone explored harness ran 600 s on one processor while the others idled (process audit, 2026-12-28). |
