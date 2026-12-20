# Spec: lint-flags

## Summary

c++ lint gave each program's sources a hand-written list of include
folders in `scripts/on-commit/3-lint/cxx-clang-tidy.bash`, an if-chain per
app. Each product branch that added an app or a layer edited that list, and
the allow-lists in the gate's rules. On the rebase onto the scripts-layout
move, toolkit-parts' 38 added lines gave 4 conflicts that had to be ported
by hand (W51). Each such edit is also a change to the gate tree, so its
commit proves every breach again. The Makefile already knows the flags each
source compiles with.

The lint's cache key also hashed the whole package list, so an apt pin bump
for an unrelated tool re-linted every source a branch had changed: on
2026-12-18, 221 misses and 30+ min for files-app (W50).

## Requirements

- **R1:** `make _print-lint-flags` prints, for each kind of test program,
  each fuzz harness and the speed programs, the include folders and macros
  their sources compile with, and those sources. c++ lint lints each source
  with them, after the native runtime's config and the language and warning
  flags. A source several of them compile takes the one of fewest flags.
  No list of include folders is left in the gate's scripts.
- **R2:** A source that none of them compiles takes the flags of the program
  build that compiles it: `<prefix>_CXXFLAGS` for each `<prefix>_SOURCES`
  in the Makefile, such as an app's `main.cc`. A source that none of those
  name either, such as the config service's `main.cc`, takes the flags of
  the widest group in the nearest folder that holds a source of one, then
  the gate's own include folders and macros (`CXX_INCLUDES`).
- **R3:** The cache key's stand-in for what a source reads outside the
  checkout hashes the names, versions and architectures of the packages with
  files under `/usr/include`, `/usr/lib/llvm-18` or `/usr/lib/gcc`, and of
  the package of clang-tidy-18. Before, it hashed every package in the
  image. The lint computes it once a run.

Acceptance: the 12 sources that no test compiles (the apps', desktop's,
helpers' and config's `main.cc`, `sandbox_rules.cc` and the config link
app) lint clean, as before. A full lint passes on the commit that brings
this in. The key covers 27 packages of the image's 339 (2026-12-20).

## Out of scope

- The rules' allow-lists in `scripts/on-commit/1-rules/`.
- c++ static analysis (cppcheck), which keeps its own flags.

## Change log

| Date | Ids | Change | Why |
| --- | --- | --- | --- |
