# Spec: files-whole-filesystem's deferred review minors

## Summary

Rebuild review 1 of files-whole-filesystem deferred eight minor findings:
`.vibes/ideas/files-whole-filesystem-minors-vibe.md` is the brief, and the
findings are in that run's `review/rebuild-1/`. This task makes those eight
changes to the file chooser, file-operations and Files, and their tests.
None of them changes what a user of Files, or of the Save and Open windows,
sees or can do. The readers who benefit are the people who work on the
code and tests.

## Scope

**In scope:**

- Moving `Reaches` into a source file of its own.
- Naming the tests' reach constants for what they reach.
- Splitting the path bar's first button out of `Crumbs()`.
- Sharing `GoToPath`, the Files tests' helper.
- Making the Writable test check something when it runs as root.
- Dropping the R11 claim from the tests of the test doubles.
- Pinning Enclosing Folder's selection in the chooser's core tests.
- Splitting Files' read-only folder test.

**Out of scope:**

- Any change in behavior, in any app or library.
- Other review minors, and any change to the worker protocol or an ABI.

## Definitions

- **Reach**, **extent**, **`Reaches`:** as in
  `include/solibre/file-chooser/reach.h` (files-whole-filesystem R1, R2).
- **The tests' reach constants:** the `Reach` values that
  `file-chooser/tests/support/fakes.h` defines for the tests.
- **Unchanged behavior:** no product source changes what it does, and
  every test that passes on the base still passes, except those R5, R7
  and R9 deliberately change or replace.

## Requirements

### Code layout

- **R1:** `Reaches` is defined in a new
  `src/libraries/org.solibre.file-chooser/core/reach.cc`, which is built
  into the library. `core/browser.cc` no longer defines it. Its declaration
  in `reach.h` and its behavior are unchanged, and the file chooser's
  boundary rules and their breaches still hold.
- **R2:** `Crumbs()` in `core/browser_views.cc` leaves choosing the first
  path bar button (Computer, Home or Trash) and the path below it to a
  function of its own, which `Crumbs()` calls. `Crumbs()` has no offset
  that depends on whether the first button is the root. Every path bar
  test, core and render, passes unchanged.

### Test names and helpers

- **R3:** `fakes.h` names each of the tests' reach constants for what it
  reaches:
  - `kHomeWithTrash` is `{kHome, with Trash}` and replaces `kFiles`.
  - `kHomeOnly` is `{kHome, no Trash}` and replaces `kChooser`.
  - `kWholeWithTrash` is `{kWhole, with Trash}`.

  No test in the file chooser uses `kFiles` or `kChooser`, writes a
  `Reach` with `kWhole` and with the Trash inline, or defines its own
  constant for one. `test_go_to.cc`'s local `kWhole` goes too. The
  constants' comments say what each reaches, not which window used it.
- **R4:** The number of backspaces the Files render tests' `GoToPath`
  types to clear the Go to Folder field is one named constant in
  `src/applications/org.solibre.files/tests/render/fakes.h`, which both
  `test_files_main.cc` and `test_files_window.cc` include. A comment says
  why it is enough. The helper itself is written once there too, if one
  helper can drive both rigs without a template over them. Otherwise,
  each file keeps its own `GoToPath`, and both use the constant.

### Tests that prove what they claim

- **R5:** When `TestAFolderWithNoWritePermissionIsNotWritable`
  (`file-operations/tests/sys/test_folders.cc`) runs as root, it checks
  `SysFolders::Writable` as `nobody` (files-whole-filesystem R11):
  - It forks a child. Before dropping, the child gives the scratch tree's
    folders to uid and gid 65534 and changes into the tree, as
    `org.solibre.init`'s `tests/sys/test_files.c` does (`give_away`).
  - The child then drops with `setgroups(0, NULL)`, `setgid(65534)` and
    `setuid(65534)`.
  - As `nobody`, the child names both folders relative to the tree, as
    init's `exits_0_with_a_locked_file` does with `TREE_NAME`. It sees
    `Writable` say yes for a folder `nobody` owns with mode 0755, and no
    for the 0555 `ro` folder, so the no comes from `ro`'s permission and
    not from a folder above it.
  - The test fails when the fork, the drop or either check fails.

  When it doesn't run as root, it checks the same two folders as the
  tests' own identity. Its Covers line names files-whole-filesystem R11.
  (User, Q1, 2027-01-01: drop to `nobody`, rather than print a skip line
  and check nothing.)
- **R6:** The tests of the test doubles' `unwritable` set,
  `file-operations/tests/core/test_fake_folders.cc` and
  `file-chooser/tests/core/test_fakes.cc`, remain, but their Covers lines
  no longer name files-whole-filesystem R11. R11 is still named by the
  tests of the real behavior.
- **R7:** The chooser's core test of showing the enclosing folder
  (`TestShowingTheEnclosingFolderSelectsWhereItCameFromAndAddsToTheHistory`
  in `test_browser.cc`) has at least one sibling sorted before the folder
  it came from. The test then fails for code that always selects the first
  row.
- **R8:** A new core test covers the rest of files-whole-filesystem R7.
  The browser shows a folder's hidden `.x` folder with hidden entries off,
  and the test shows `.x`'s enclosing folder. The browser selects no row,
  and the history gains the enclosing folder.
- **R9:** `TestAReadOnlyFolderTakesNoKeyOrClickThatChangesIt` in Files'
  `test_files_main.cc` becomes three tests, one each for the key routes
  (F2, Enter and Super+Backspace), the menu picks (Duplicate and New
  Folder) and the slow click. Each asserts its own outcome: `a.txt`
  unchanged, nothing in the Trash, no `untitled folder` and no
  `a copy.txt`, as far as its route could cause them. The three share the
  rig setup in one helper. Each one's Covers line names
  files-whole-filesystem R11, as the test it replaces did.

## Interfaces

None. No public header, command, message or screen changes. R1 adds a
source file to a library without changing its headers.

## Quality requirements

- **Q2:** Unchanged behavior. The file chooser, file-operations and Files
  test suites pass, and the smoke test passes unchanged.

## Constraints

- **Language and gate:** C++23 and Make, under the project's gate.
  Constants and enumerators take `k` + PascalCase (the C++ guide,
  `.clang-tidy`). No `"/"` literal (`solibre-no-absolute-path-literal`):
  use `fileoperations::IsRoot`.
- **Code touched:**
  - `src/libraries/org.solibre.file-chooser`: `core/browser.cc`,
    `core/browser_views.cc`, the new `core/reach.cc`,
    `tests/support/fakes.h`, `tests/core/test_fakes.cc` and the core and
    render tests using the reach constants.
  - The root `Makefile`, if needed. It builds the library from a wildcard
    over `core/*.cc`, so `reach.cc` may need no change there.
  - `src/libraries/org.solibre.file-operations/tests`: `sys/test_folders.cc`
    and `core/test_fake_folders.cc`.
  - `src/applications/org.solibre.files/tests/render`: `test_files_main.cc`,
    `test_files_window.cc` and `fakes.h`.
- **Earlier specs:** `docs/specs/files-whole-filesystem/design.md` gains
  `Now: files-whole-filesystem-minors` lines, each with a change log row,
  as earlier tasks did:
  - one for R1, where the design says `Reaches` lives;
  - one for R5, in its Testing section, whose `file-operations-sys`
    line checks the 0555 folder only when the identity isn't root.

  No ADR changes.

## Assumptions

- The constant names in R3 are the brief's: `kHomeOnly` rather than
  `kHomeNoTrash`, since the Save and Open windows never show the Trash.
- R6 keeps the doubles' tests, since a wrong fake misleads every test
  that uses it. It drops only their claim.
- The gate's container runs the native tests as root
  (`docs/specs/test-scaffolding/design.md`, R25's test). So today the
  Writable test returns early there and checks nothing, and after R5 the
  gate runs its root branch. The builder runs the non-root branch once by
  hand, as another user, if the container allows it.
- Files keeps its inline `{kWhole, with Trash}` reach in
  `files_window.cc`. A named constant for it would go in the public
  `reach.h`, which this task leaves unchanged.

## Open questions

None.

## Change log

| Date | Ids | Change | Why |
| --- | --- | --- | --- |
