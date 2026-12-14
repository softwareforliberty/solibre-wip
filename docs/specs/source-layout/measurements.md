# Measurements: source-layout

Taken on the branch at the commit that adds this file, in the checkout
`.claude/worktrees/src-layouts`, with the base at 3e4f6f73.

## Done

- **R35, rules-bite over every breach:** `rules-bite --changed
  worktree-src-layouts` reports `BITES` for all 90 patches in
  `scripts/breaches/`, none missed. The new ones are `service-path`,
  `service-line`, `make-reader-entry`, `library-node`, `library-link`,
  `make-reader-form`, `bundle-kinds-installs-as`, `bundle-kinds-internal`,
  `tests-in-image-list` and `tests-in-image-rule`.
- **R12:** `git grep -nE` for the old-form paths, outside `vendor/`, `docs/adr/`,
  the `measurements.md` files, `docs/specs/*/research/` and this task's own spec
  and design, finds only `docs/specs/desktop/research/command-key.md` and
  `docs/specs/gate-speed-3/research/mutation-inputs.md`, dated records.
- **R36:** `git grep -nE 'config-server( R[0-9]|/)'` finds only this task's own
  spec and design.
- **R6:** `git log --follow --oneline` shows commits from before the move for
  `src/services/org.solibre.display/device-helper/core/connection.cc` (5),
  `src/libraries/org.freetype/build.mk` (2), `tools/store/tests/conftest.py`
  (5) and `src/services/org.solibre.config/service/core/access.cc` (3).
- **Q3:** `scripts/check --only <name>` on a warm tree: `bundle kinds` 3 s,
  `tests not in image` 4 s, `library visibility` 3 s, `service naming` 6 s,
  16 s together, each with 1 to 2 s of the gate's own start-up. This is over
  the 10 s target, and is the open item: the Makefile reader (about 2.5 s of
  each of the three checks that use it) reads the Makefile once per check.

## Left to the finish

Not run in the build batch, which doesn't rebuild: the object lists (R10, Q1),
the staged edition's paths and modes (Q2), the per-check file lists, test
programs and gcovr line counts (Q1), the full audit (R17), `make stop` and
`make run`.
