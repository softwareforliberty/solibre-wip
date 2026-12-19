# Spec: mutation-speed

## Summary

The audit's `c mutation tests` check took about six hours on 2026-12-19
(files-app's audit of `0cb42b4a`, 326 programs), for two reasons that
parallelism doesn't touch:

- Each program's build compiled every unit it links with the Mull plugin
  under the program's own key, which names the program's source, so the
  store never handed one program's unit to another. Sampled for four
  minutes by process name, 47 of 48 samples of the check were this build.
- Every pass record is keyed on the scorer, which was hashed as a file: a
  comment changed in `score-mull-report.py` (656f3420) let no record match,
  so every program was mutated again.

This task keys each unit the program doesn't mutate by a key that names no
program, and the scorer by its code alone. A third requirement mutates
two programs at once, as the memory budget allows.

Evidence that a unit not mutated builds the same for every program:
`lexer.cc` compiled with the plugin to the same output path under configs
naming `parser.cc` (twice) and a udev source gave the same bytes, and under
one naming `lexer.cc` other bytes (2026-12-19).

## Requirements

- **R1:** In the mutation step's build and in the audit's plan of builds, a
  unit whose source is one of the program's mutated sources is keyed by the
  program's Mull key (`TEST_CC_KEY`), as before; every other unit is keyed
  by the shared key (`TEST_CC_KEY_SHARED`): the hash of `mull.yml` without
  the program's sources and of the tools' text. The build passes the
  program's sources as `TEST_MUTATED_SOURCES`; the plan gives `tools.store
  plan` a `--shared` file of lines `<program> <sources joined by commas>
  <shared key>`, and keys each unit as the build does. With no shared key
  set, every unit is keyed as before.
- **R2:** The scorer's part of each pass record's key is `tools.store
  python-key` of `score-mull-report.py`: the hash of its syntax tree less
  the docstrings of the module, its classes and its functions. A comment,
  a blank line, a change of layout or of a docstring leaves the key as it
  was; any change of its code changes it.
- **R3:** The check mutates up to two programs at once (`MUTATION_LANES`,
  or `jobs-by-memory.sh mutation`, kept to 1–2), each in a mutation step
  of its own with two-instances R23's limits: the second lane's step kind,
  `mutation-2`, is a `mutation` step to the sandbox, with the vendor
  folders, whose work folder is `mutants-2/` in place of `mutants/`;
  the builds of the two lanes take turns (`flock` on
  `build/obj/.mutation-build.lock`), as every make rewrites the settings
  files of the obj folder, and only their mutants run at once;
  the result lines are written in the programs' order, byte for byte as
  when they run one at a time. Replaces two-instances R27's one program at
  a time.

Each of R1 and R2 changes the keys once: the first audit after it builds
and mutates every program again.

Measured 2026-12-19 against files-app's audit of `0cb42b4a` (old code):
four `udev-api` programs gave the same result lines; four `toolkit-core`
programs took 118 s with two lanes against about 191 s; a `text-editor-render`
program took 91–118 s once the shared units were in the store, against
227–270 s. Within one run, a program after the first compiles no unit
another program already built.
