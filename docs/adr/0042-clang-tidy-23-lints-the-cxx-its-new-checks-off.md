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
The code was written to 18's checks, so at the switch 23's new checks were
off until each was taken up, with these exceptions:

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
`.clang-tidy` turned both off at the switch, which spared 59 findings on the
whole tree. Both were taken up with the checks below.

Five checks 18 ran are gone from 23, with nothing to replace them: the
analyzer's `core.CallAndMessageModeling`, `core.StackAddrEscapeBase`,
`cplusplus.VirtualCallModeling`, `nullability.NullabilityBase` and
`osx.NSOrCFErrorDerefChecker`. The first four modeled code for other checks;
the last is for Objective-C.

## The checks turned off

These are the 85 checks `.clang-tidy` turned off at the switch, with what
each found on the 19 sample sources.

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

## The checks taken up

On 2026-12-30, with all 85 checks and both options on, the whole tree,
the audit's edge sources included, had 10,959 findings. The full lint took
1,086 s, against 1,063 s with them off, so they cost about 2% of its time.
60 checks found nothing, every analyzer check among them. On that
measurement 71 checks and both options were taken up. They found 319
problems, and those were fixed: 171 by clang-tidy's fix-its, which the user
allowed once more, and the rest by hand. The biggest groups were
`misc-use-internal-linkage` (142), the two `misc-const-correctness` options
(46), `modernize-use-integer-sign-comparison` (38) and `modernize-use-ranges`
(27).

- **`misc-use-internal-linkage`:** almost all of these were tests written
  after a test file's unnamed namespace closed, so the namespace now ends at
  `main`. Its `FixMode` is `None`: its fix makes a function `static`, where
  the C++ guide puts it in an unnamed namespace.
- **`misc-const-correctness`:** the libudev functions keep the non-const
  handles of libudev's own signatures, and `drm.cc`'s `Ioctl` keeps the
  pointer the kernel writes through. `RowAt` in `render/pixels.h` keeps its
  target non-const too: const there would be shallow, as the target only
  holds a span of the pixels its callers write, and every drawing function
  would follow it. All three are marked.
- **`readability-redundant-qualified-alias`:** its fix makes an alias a
  using-declaration, which `misc-include-cleaner` does not take as the
  header providing the name. So the two headers that name another's types
  for their includers, `shared/transport.h` and the toolkit's
  `core/node_state.h`, keep their aliases, marked.
- **`modernize-use-string-view`:** each of the four functions it found
  returns a name every caller makes a `std::string` of, so the callers now
  make it themselves.
- **`bugprone-crtp-constructor-accessibility`:** the config builder's
  constructor is private, with its derived builder a friend.
- **`modernize-use-ranges`:** a fix-it left an empty argument where it
  dropped `end()`, and the ranges algorithms refuse a comparator that takes
  its two arguments in one order only. So the searches by a member now pass
  the member as a projection, as in `&CaretStop::byte`.
- **The rest:** a test's grid sweep with a `double` counter now counts in
  `int`, an `atoi` became `from_chars`, a test's unscoped enum became an
  `enum class`, and an unmatched `NOLINTEND` in `router.h` went. The
  audit's edge lint found one more sign comparison, in gui-check.
  `DisplayModel::Snapshot` stays public through its private base, for the
  tests, and is marked.

Of the 85, three turned out to be aliases of checks already on. They stay
off, as `.clang-tidy` keeps every alias whose target is on:
`cppcoreguidelines-explicit-constructor` and `misc-explicit-constructor` of
`google-explicit-constructor`, and `modernize-avoid-c-style-cast` of
`google-readability-casting`. The four exception checks stay off as checks
that cannot fire here.

## Designated initializers taken up

`modernize-use-designated-initializers`, which the C++ guide asks for, was
taken up on its own, while no other work was open: it found 6,632
aggregate initializations in 506 files, and its fix-it named the members
of every one, as `{.x = 0, .y = 0}`, which the user allowed for this task,
with clang-format run over each file after. Its defaults hold: it skips
macros' arguments and aggregates of one member.

What followed from the longer initializations:

- **Class template deduction:** Clang deduces no template argument from a
  designated initializer, so the config schemas' `Range{0.5, 8.0}` became
  `Range<double>{.min = 0.5, .max = 8.0}`, with the type deduction gave.
- **Tables:** a table whose rows are one initialization each reads worse with
  every member named on its own line. The seccomp allow lists of the device
  helper and the display worker, the runtime folder layout and the DRM
  properties stay positional, marked, each with a comment naming its
  columns.
- **The helpers' size:** the named members took the device helper from 1,972
  to 2,012 lines of code and the process helper from 1,996 to 2,016, past
  seat-helper-split Q3's 2,000, with no logic added. The user raised the
  limit to 2,050.
- **Function length:** `WindowScene::Frame` and `GridView::Shown` passed 60
  lines; a scroll's state and a header each moved into a function of its own.
- **Cppcheck 2.13** misparses designated initializers in two ways: a
  designator that shares a local's name (`.path = std::move(path)`) reads to
  it as a use of that local, and a designated list written inside `==` or
  among a call's arguments can break its parse of the expression, and of the
  rest of the file. So those locals were renamed, and those lists named as
  values first.
- **Duplication:** the designators' tokens took 145 repeated passages, most of
  them test set-up, past jscpd's 50 tokens. They were shared as helpers.

These stay off for good, each with what it found on the whole tree:

- `readability-trailing-comma` (1,886): it fights clang-format's packing
  of lists.
- `cppcoreguidelines-pro-bounds-avoid-unchecked-container-access` (1,339):
  it asks for `.at()`, which without exceptions only aborts.
- `readability-math-missing-parentheses` (537) and `misc-multiple-inheritance`
  (1): both are a matter of taste.
- `bugprone-signed-bitwise` (211): almost all were POSIX's flags, which are
  `int` by API.
- `bugprone-suspicious-stringview-data-usage` (9): all were `from_chars`
  calls, which take an end pointer and need no terminator.

To take one up, drop its line from `.clang-tidy` and run
`scripts/on-commit/gate.bash --only 'c++ lint'`, which lints every source
when `.clang-tidy` changes. Then fix what it finds.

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
