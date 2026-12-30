# 42. clang-tidy 23 lints the C++, with the checks 18 lacked turned off

The C++ lint is the gate's and the audit's longest check: the handoff
gate's lint of every source took 1,530 s on 2026-12-29. Profiling it showed
where the time goes. clang-tidy 18 runs every check over the system headers
each source includes, libc++'s among them, then throws away what those
checks find there. clang-tidy 22 and later skip system headers before the
checks run (LLVM change 151035, August 2025). On 19 sample sources,
clang-tidy 23.1.8 took 55 s and clang-tidy 18 took 130 s, 58% less, with
the same checks on.

So clang-tidy 23 lints the C++, while Clang 18 still compiles it. Ubuntu
24.04 has no clang-tidy past 18, so the dev image installs 23's .debs from
apt.llvm.org's noble packages (`docker/clang-tidy/install-clang-tidy`),
each checked against the checksum the repository's package lists give for
that build. apt takes the other packages they need from Ubuntu.

clang-tidy 23 has 89 checks that our `.clang-tidy` turns on and 18 lacked.
The code was written to 18's checks, so 23's new checks are off until each
is taken up, with these exceptions:

- `clang-analyzer-security.VAList` stays on: it replaces 18's four
  `clang-analyzer-valist` checks.
- `performance-prefer-single-char-overloads` stays on: it is the new name of
  `performance-faster-string-find`. 23 deprecates the old name, and reports
  that at every lint, which `WarningsAsErrors` turns into a failure, so the
  old name is off.
- `clang-analyzer-apiModeling.OpaqueSTLFunctionsModeling` and
  `clang-analyzer-core.builtin.AssumeModeling` stay on: they model code for
  the analyzer's other checks and report nothing themselves.

The analyzer runs its whole `core` package if any of its checks is on, and
lists them all, so `--list-checks` shows `clang-analyzer-core.NullPointerArithm`
as on. It runs, but its findings are dropped.

23 also added two options to `misc-const-correctness`, and both are on by
default. `AnalyzeParameters` makes it ask the same of parameters, and
`AnalyzePointers` of what a pointer points to. 18 checked neither, so
`.clang-tidy` turns both off, which spared 59 findings on the whole tree.
They're to be taken up like the checks below.

Five checks 18 ran are gone from 23, with nothing to replace them: the
analyzer's `core.CallAndMessageModeling`, `core.StackAddrEscapeBase`,
`cplusplus.VirtualCallModeling`, `nullability.NullabilityBase` and
`osx.NSOrCFErrorDerefChecker`. The first four modeled code for other checks;
the last is for Objective-C.

## The checks turned off

They are the last part of `.clang-tidy`'s `Checks` list, from
`-bugprone-assignment-in-selection-statement` on. These are the 85 checks
that list turned off on 2026-12-30, with what each found on the 19 sample
sources. None was tried on the rest of the tree.

| Group | Checks | Found on the sample |
| --- | --- | --- |
| bugprone | `assignment-in-selection-statement`, `bitwise-pointer-cast`, `capturing-this-in-member-variable`, `command-processor`, `copy-constructor-mutates-argument`, `crtp-constructor-accessibility`, `default-operator-new-on-overaligned-type`, `derived-method-shadowing-base-method`, `exception-copy-constructor-throws`, `float-loop-counter`, `incorrect-enable-shared-from-this`, `invalid-enum-default-initialization`, `misleading-setter-of-reference`, `missing-end-comparison`, `nondeterministic-pointer-iteration-order`, `pointer-arithmetic-on-polymorphic-object`, `random-generator-seed`, `raw-memory-call-on-non-trivial-type`, `return-const-ref-from-parameter`, `signed-bitwise`, `std-exception-baseclass`, `std-namespace-modification`, `suspicious-stringview-data-usage`, `tagged-union-member-count`, `throwing-static-initialization`, `unchecked-string-to-number-conversion`, `unhandled-code-paths`, `unintended-char-ostream-output`, `unsafe-to-allow-exceptions` | `signed-bitwise` 2 |
| clang-analyzer | `core.NullPointerArithm`, `cplusplus.ArrayDelete`, `optin.core.FixedAddressDereference`, `optin.core.UnconditionalVAArg`, `optin.taint.GenericTaint`, `optin.taint.TaintPropagation`, `optin.taint.TaintedAlloc`, `optin.taint.TaintedDiv`, `security.ArrayBound`, `security.MmapWriteExec`, `security.PointerSub`, `security.PutenvStackArray`, `security.SetgidSetuidOrder`, `unix.BlockInCriticalSection`, `unix.Chroot`, `unix.Stream`, `unix.cstring.NotNullTerminated`, `unix.cstring.UninitializedRead` | none |
| cppcoreguidelines | `explicit-constructor`, `pro-bounds-avoid-unchecked-container-access`, `use-enum-class` | `pro-bounds-avoid-unchecked-container-access` 41 |
| google | `runtime-float` | none |
| misc | `anonymous-namespace-in-header`, `explicit-constructor`, `multiple-inheritance`, `override-with-different-visibility`, `predictable-rand`, `static-initialization-cycle`, `use-internal-linkage` | `multiple-inheritance` 1, `override-with-different-visibility` 1 |
| modernize | `avoid-c-style-cast`, `avoid-setjmp-longjmp`, `avoid-variadic-functions`, `min-max-use-initializer-list`, `use-designated-initializers`, `use-integer-sign-comparison`, `use-ranges`, `use-scoped-lock`, `use-std-bit`, `use-std-format`, `use-string-view`, `use-structured-binding` | `use-designated-initializers` 178, `use-ranges` 3 |
| performance | `string-view-conversions`, `use-std-move` | none |
| readability | `ambiguous-smartptr-reset-call`, `enum-initial-value`, `inconsistent-ifelse-braces`, `math-missing-parentheses`, `redundant-lambda-parameter-list`, `redundant-nested-if`, `redundant-parentheses`, `redundant-qualified-alias`, `redundant-typename`, `trailing-comma`, `trivial-switch`, `use-concise-preprocessor-directives`, `use-std-min-max` | `trailing-comma` 77, `math-missing-parentheses` 6, `redundant-qualified-alias` 2 |

Some may be aliases, of each other or of checks already on. `.clang-tidy`
keeps an alias off where its target is on, so check clang-tidy 23's alias
list before taking one up: an alias's line stays.

To take a check up, drop its line from `.clang-tidy` and run
`scripts/on-commit/gate.bash --only 'c++ lint'`, which lints every source
when `.clang-tidy` changes. Then fix what it finds, or turn the check off
for good with a reason in `.clang-tidy`'s header, as with the checks that
cannot fire here.

## Considered options

- **Keep clang-tidy 18:** no change to the lint's results, and no package
  from outside Ubuntu, at about twice the lint time of every gate and audit.
- **clang-tidy 23 with every new check on:** the lint would fail on the
  findings above and on every source the sample left out. Fixing those is
  a task of its own, best done one check at a time.
- **Skip the system headers in clang-tidy 18:** 18 has no option for it.
  Its header filter only drops findings after the checks have run.

## Consequences

- The C++ lint takes about half as long, with the same checks on.
- The dev image grows by about 550 MB, to 3.79 GB: LLVM 23's libraries and
  the Clang 23 packages that clang-tidy-23 depends on.
- apt.llvm.org keeps only the newest build of each version, so a rebuild of
  the image fails once this build is gone. The fix is to take the newest 23
  build's version and checksums from the Packages files of
  `llvm-toolchain-noble-23` for amd64 and arm64.
- Checks that 18 already ran find more in 23: 460 findings in 147 files,
  which the switch fixes. 415 were fixed by clang-tidy's own fix-its, which
  the user allowed for this once. The biggest groups were
  `misc-const-correctness` (176), `readability-container-contains` on
  strings (170), `performance-prefer-single-char-overloads` (35) and
  `misc-include-cleaner` (29), most of them a missing `<expected>`. The other 45 were fixed by
  hand, or marked where the code is right. The pointer arithmetic of a
  `from_chars` end gets the same NOLINT as before, and a test's own
  `operator new` names its parameters unlike libc++'s reserved names.
- The audit's lint of the edges, the sources of gui-check and the display
  core that need the target's libraries, found 6 more missing `<expected>`
  includes and a cast to the type it already had, fixed by hand.
- A full lint of every source took 1,063 s on this checkout's 3 CPUs.
- The lint's cache key holds clang-tidy's packages, so the switch lints
  every source once.
