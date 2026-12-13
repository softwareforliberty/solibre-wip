# Spec: fuzz-explore

## Summary

The audit's fuzz check explores a harness when the store has no fuzz pass
record under its pass key, which covers the harness's build key
(fuzz-memory R1, R2). The build key covers each unit's preprocessed text,
which holds the system headers, and the compiler, so a change to the dev
image or the toolchain makes every harness explore again: the joint 7 and
11 audit spent 1,283 s in the fuzz check, against the usual 1 to 3
minutes of replay. This task keys the explore decision on the harness's
own sources and the files they include from the checkout, with its seed
corpus, its options and the ISO week as before, and never on its build. A
toolchain or image change then only replays, and replay still runs each
harness as built now, so a known input that fails under the new toolchain
is still found. A deep pass after such a change is `FUZZ_ALL=1`, by hand.
The user decided this (`.vibes/ideas/fuzz-explore-on-source.md`). The
audit, and whoever reads its fuzz results, use it.

## Scope

**In scope:**

- The fuzz check's pass key: `tools/fuzzcheck` and its tests, and the
  Makefile's `_print-fuzz-harnesses` listing.
- The README's fuzz check bullet, `docs/README.md`'s Specs list, and
  fuzz-memory's spec (R5).

**Out of scope:**

- Every other rule of fuzz-memory: `FUZZ_ALL`, `FUZZ_BUDGET`, `FUZZ_TIME`,
  the time split, the fuzz corpora, merges, finds, result lines, pass
  records' contents and trimming, and how the harnesses are built.
- `scripts/audit`, which runs the fuzz check as before.
- The store's unit records and their keys (ADRs 0012, 0013).
- What any harness checks, its seed corpus, and `make update-fuzz-seeds`.

## Definitions

Harness, seed corpus, fuzz corpus, store and key are the glossary's;
fuzz check, build key, pass key, explored and replayed are fuzz-memory's
(its Definitions).

- **Unit:** one source file the Makefile compiles into a harness (its
  `fuzz_program` source list, less the archives it links).
- **Header list:** the file of dependencies the compiler writes beside a
  unit's key file when it compiles the unit, `<unit>.d` under
  `build/obj/fuzz/<harness>.objs/`, naming the unit's source and every
  header it included that is not a system header.
- **Checkout file:** a path that lies inside the checkout audited: a
  relative path that stays inside it once `.` and `..` parts are resolved,
  or an absolute path under the checkout's folder. Generated files under
  `build/` are checkout files; the compiler's and the system's headers
  aren't.
- **Harness's sources:** every checkout file that the header lists of the
  harness's units name, each by its path relative to the checkout and its
  bytes.
- **Pin file:** the checkout file that pins a vendor library a harness
  links as an archive, `vendor/<pkg>/get.sh` (the Makefile's `pin_of`),
  today libunibreak's and SheenBidi's for `fuzz_text_layout` and
  `fuzz_text_area`.

## Requirements

### The pass key

- **R1:** A harness's pass key covers: the harness's sources; the path
  and bytes of each pin file of the archives it links; the names
  and bytes of every file of its seed corpus; the libFuzzer options the
  fuzz check passes it other than its time; and the current ISO week in
  UTC. It no longer covers the build key. Acceptance, each against a
  harness with a pass record this ISO week:
  - an image or toolchain change that changes no checkout file replays
    every harness (Q1);
  - an edit to `src/services/org.solibre.display/shared/transport.h`, a comment
    included, explores every harness whose header lists name it, and no
    other;
  - an edit to `src/libraries/org.solibre.toolkit/tests/fuzz/fuzz_icon.cc` explores
    `fuzz_icon` alone;
  - adding a unit to a harness's source list in the `Makefile` explores
    that harness;
  - moving libunibreak's pin explores `fuzz_text_layout` and
    `fuzz_text_area`, and no other;
  - a new seed file explores its harness; the first audit of a new ISO
    week explores every harness, as before.
- **R2:** What the pass key leaves out changes no explore decision: a
  change only to the compiler, its flags, the system's or the compiler's
  headers, the bytes of the archives a harness links (their pin files
  aside), or the dev image replays. So does a change to a checkout file
  no header list names and that is no pin file, such as the `Makefile`
  alone.
- **R3:** Two checkouts with the same harness's sources, seed corpus,
  options and week give the same pass key, wherever each checkout's folder
  is, so a pass recorded by one replays the harness in the other.
- **R4:** When a harness that built has a unit whose header list is
  missing, can't be read or isn't in the compiler's dependency format, or
  whose header list names a checkout file that can't be read, or whose
  pin file can't be read, its pass
  key covers its build key in place of its sources, as fuzz-memory R2
  said. The check goes on as for any other harness, and prints no line
  for this.

### Documents

- **R5:** fuzz-memory's spec R2 gains a last line `Now: fuzz-explore R1,
  R4.`, and that spec one change log row naming this task.
- **R6:** The README's "The audit's fuzz check" bullet says the pass key
  covers the harness's sources and the files they include from the
  checkout, the pins of the vendor libraries it links, its seed corpus, its options and the ISO week, not its build;
  that a toolchain or image change only replays; and that `FUZZ_ALL=1`
  gives a deep pass after one. `docs/README.md`'s Specs list gains
  `fuzz-explore`, in its order.

## Interfaces

- `_print-fuzz-harnesses` prints one line a harness, as before, with the
  harness's header lists added after its seed corpus folder, in its source
  list's order, then a `--` field and its pin files when it has any:
  `<harness> <program> <key file> <seed corpus folder> <header list>...
  [-- <pin file>...]`. Nothing but the fuzz check reads it.
- Every option, setting, result line and exit status of the fuzz check
  and `scripts/audit` is unchanged.
- The store's fuzz pass records keep their form; only their keys change.

## Quality requirements

- **Q1:** A toolchain or image change alone leaves every pass key as it
  was, so the check replays (baseline: 1,283 s, every harness explored).
  Shown without an image change, by pytest and once by hand in the
  instance: a harness's pass key, computed as the fuzz check computes it,
  is the same when only its build key differs (the key file's content,
  which stands for the toolchain and image), and differs when one of its
  sources' bytes does. No timed measurement (the user's decision).

## Constraints

- Python for the runner, tested by pytest naming `Covers: fuzz-explore
  R<n>`. No bats test is added (mutation-scope R36), so the Makefile's
  listing is checked by hand and by the runner's use of it. No timed
  measurement is taken (the user's decision).
- The store is reached only through its command line; nothing new is
  added to it (ADRs 0006, 0010). Steps stay in the checkout's instance
  (ADR 0007). Vendor sources stay unmodified; the vibes plugin isn't
  changed.

## Assumptions

- Unattended decision: the harness's sources are found from the header
  lists every compile of a fuzz unit already writes. Not chosen: the
  store's unit records (ADRs 0012, 0013), which are keyed on the image's
  id, so every one misses after an image change, and whose inputs keys
  cover that id; fuzz units don't compile in record mode, and tracing
  each would cost several times an untraced preprocessing.
- Unattended decision: header lists name only the headers a unit found,
  not the paths it looked for and didn't find, so a header added earlier
  on an include path, shadowing one already included, changes no pass
  key. As before this task, such a header may not rebuild the harness
  either, since make follows only the headers a unit's list names and the
  folders its rule lists. The weekly explore and `FUZZ_ALL=1` cover it.
  Not chosen: tracing the preprocessing for the paths looked for.
- Unattended decision: the key covers each source's bytes, not its
  preprocessed text, since the preprocessed text holds the system headers
  an image change changes. So a comment-only edit explores, where before
  it didn't. Not chosen: preprocessed text with system headers stripped.
- Unattended decision: compile flags and the bytes of linked archives
  aren't in the key (R2): flags spell the checkout's folder and the
  toolchain, and an archive's bytes change with the compiler. The pin
  file of each linked vendor library is (R1), since a pin change is a
  change to the code those harnesses fuzz, and their `-isystem` headers
  are in no header list. A deep pass after a flag change is `FUZZ_ALL=1`.
  Not chosen: the flags with paths stripped; the archives' bytes; leaving
  the pins out.
- Unattended decision: a harness with no usable header lists falls back
  to the build key (R4), as before this task, rather than failing the
  check or always exploring. Not chosen: failing the check; exploring
  without a record.
- Every fuzz pass record written before this task is under a key no
  harness now gives, so the first fuzz check after the task explores
  every harness once.
- After a toolchain change a harness may behave differently on new
  inputs that only exploring would find; the user accepts that until the
  next ISO week or a `FUZZ_ALL=1` run (the idea's decision).

## Open questions

None.

## Change log

| Date | Ids | Change | Why |
| --- | --- | --- | --- |
| 2026-12-13 | R1 | Paths moved by source-layout. | source-layout R14. |
