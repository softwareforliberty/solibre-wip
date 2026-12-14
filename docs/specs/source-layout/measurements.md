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
- **Q3:** after sharing one read of the Makefile between the three bundle
  checks (`MAKE_READER_STATE`, set once a gate run by `scripts/check`) and
  scanning every file for `service naming` with one awk, not one a file:
  `bundle kinds` 4.6 s (it reads the Makefile), `tests not in image` 3.2 s and
  `library visibility` 0.6 s (both restore it), `service naming` 2 s, about
  10 s together, taken while the full audit ran in another worktree and slowed
  every command; they were 16 s before (22 s in the review's run). Standalone
  runs, with no shared state, read the Makefile each.

## Acceptance at the finish (round 1 of the rebuild review)

The base is a worktree at 3e4f6f73, `.vibes/source-layout/base`. The Docker
steps are `scripts/instance step obj`, run in each tree.

- **Q2, the staged edition:** `make -n -o <EDITION_INPUTS> _noop
  build/obj/editions/probe.img EDITION_IMG=build/obj/editions/probe.img`
  prints the recipe that stages the edition without running it (in each tree,
  after `make -f Makefile -f p.mk _print` gave EDITION_INPUTS). The recipe's
  `install` commands, each with its mode and destination, `ln -s` and `rsync`
  lines, sorted: 193 lines at the base and 193 on the branch. The differences
  are `config-server` against `config-service` (0755), and the base's `install
  -m 0644 ... org.solibre.init/` against the branch's explicit
  `org.solibre.init/manifest.kdl`: the same file. libinput's 54 quirks files
  are in both lists.
- **R10, object lists:** `make -n -B _compile` in each tree; the `-o` outputs
  and the `src/` and `tests/` sources named, paths mapped to the base's form:
  726 lines each, the only differences the config service's renames
  (`build/obj/config/server` to `service`, `sys/server.cc` to `service.cc`).
- **Q1, the checks' file lists:** the gate's `main --all` run with `check`,
  `host_check` and `background` replaced by a tracer, in each tree: 122 checks
  at the base, 130 on the branch. 87 lists are identical once base paths are
  mapped. The rest differ only by the new files (the three layout scripts,
  `config/kind-map.txt`, this task's spec, design and breaches, the config
  service's docs and its three renamed checks), by `app manifests` no longer
  reading the 12 library manifests (R30), and by `c complexity`'s extra
  `-x 'src/*/*/tests/*'` (the same files, as the tests were under `tests/`).
  The review's findings (gui-check's tests, the four `tests/*` lists, the
  inputs recorder's leaf rule) are fixed in this run's commit and show as
  equal here.
- **Q1, test programs and Python tests:** `make -s _print-test-programs`:
  558 programs each, identical once mapped. `pytest --collect-only -q`: 809
  tests at the base, 815 on the branch; the base's
  `test_the_bundles_are_the_folders_of_src` is `..._the_kind_maps_folders` and
  six tests of the kind map reader are new (R38).
- **Q1, gcovr:** gcovr itself needs the full test run, which the audit makes.
  Its inputs were compared instead: `gcovr.cfg`'s 43 filters map to the
  branch's, which adds the R11 `exclude = .*/tests/.*`; the 696 C and C++
  files under `src/` outside `tests/` are the same files, 87,815 lines at the
  base and 87,816 on the branch, the one line `service/sys/service.h`'s new
  header (R22).
- **R6, history:** for every path the move commit d90e185b changed, 1592
  in all (`git show -M --name-status d90e185b`): 1569 show as renames and 23
  as an add with a delete. `git log --follow` on the new path lists every
  commit the old path had before the move for all but these 43, which the
  revised R6 excepts, so R6 is met: 16 manifests and 4 fuzz corpus inputs,
  small files git pairs with another copy, and 23 that git sees only as
  added: 22 `.clang-format` links and `equivalent-mutants.txt`.
  - `src/applications/org.solibre.demo/.clang-format`
  - `src/applications/org.solibre.demo/tests/.clang-format`
  - `src/applications/org.solibre.files/.clang-format`
  - `src/applications/org.solibre.files/tests/.clang-format`
  - `src/applications/org.solibre.system-settings/.clang-format`
  - `src/applications/org.solibre.system-settings/tests/.clang-format`
  - `src/applications/org.solibre.text-editor/.clang-format`
  - `src/applications/org.solibre.text-editor/tests/.clang-format`
  - `src/commands/org.solibre.gui-check/.clang-format`
  - `src/commands/org.solibre.gui-check/manifest.kdl`
  - `src/commands/org.solibre.gui-check/tests/.clang-format`
  - `src/commands/org.solibre.init/manifest.kdl`
  - `src/commands/org.solibre.init/tests/equivalent-mutants.txt`
  - `src/fonts/com.google.noto-color-emoji/manifest.kdl`
  - `src/fonts/me.rsms.inter/manifest.kdl`
  - `src/internal/org.solibre.kdl/.clang-format`
  - `src/internal/org.solibre.kdl/tests/.clang-format`
  - `src/internal/org.solibre.service-kit/.clang-format`
  - `src/internal/org.solibre.service-kit/tests/.clang-format`
  - `src/libraries/io.github.adah1972.libunibreak/manifest.kdl`
  - `src/libraries/io.github.harfbuzz/manifest.kdl`
  - `src/libraries/io.github.tehreer.sheenbidi/manifest.kdl`
  - `src/libraries/org.freedesktop.libinput/manifest.kdl`
  - `src/libraries/org.freetype/manifest.kdl`
  - `src/libraries/org.libc.musl/manifest.kdl`
  - `src/libraries/org.llvm.libcxx/manifest.kdl`
  - `src/libraries/org.solibre.toolkit/manifest.kdl`
  - `src/libraries/org.solibre.toolkit/tests/.clang-format`
  - `src/libraries/org.solibre.udev/tests/.clang-format`
  - `src/libraries/org.xkbcommon/manifest.kdl`
  - `src/services/org.solibre.config/.clang-format`
  - `src/services/org.solibre.config/manifest.kdl`
  - `src/services/org.solibre.config/tests/.clang-format`
  - `src/services/org.solibre.config/tests/fuzz/corpus/fuzz_client_message/empty`
  - `src/services/org.solibre.desktop/.clang-format`
  - `src/services/org.solibre.desktop/manifest.kdl`
  - `src/services/org.solibre.desktop/tests/.clang-format`
  - `src/services/org.solibre.display/.clang-format`
  - `src/services/org.solibre.display/manifest.kdl`
  - `src/services/org.solibre.display/tests/.clang-format`
  - `src/services/org.solibre.display/tests/fuzz/corpus/fuzz_devices_open_path/id_0`
  - `src/services/org.solibre.display/tests/fuzz/corpus/fuzz_devices_open_path/id_1`
  - `src/services/org.solibre.display/tests/fuzz/corpus/fuzz_devices_open_path/id_2`
- **R12, R36:** `git grep` for the old-form paths, and for `config-server( R\d|/)`,
  outside the records the spec leaves out: nothing.
- **R17, R19:** audit at 4f015abc, result in the finish report; `make stop` and
  `make run` are the finish's.
